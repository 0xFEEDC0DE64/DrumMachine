#include "audioplayer.h"
#include "audiopeaklevels.h"
#include <QCoreApplication>

#include <algorithm>
#include <array>
#include <cmath>

#include "audioformat.h"

namespace
{
constexpr int phases = 256;
constexpr int cutoffs = 64;
constexpr int normalTaps = 16;
constexpr int scratchTaps = 32;
constexpr double pi = 3.14159265358979323846;

// Built before the stream starts. The callback only reads this table.
struct ResamplerTable
{
    std::array<float, phases * cutoffs * normalTaps> normal{};
    std::array<float, phases * cutoffs * scratchTaps> scratch{};

    ResamplerTable()
    {
        for (int c = 0; c < cutoffs; ++c)
        {
            const double cutoff = 0.125 + 0.875 * c / (cutoffs - 1);
            fill(normal.data(), normalTaps, c, cutoff);
            fill(scratch.data(), scratchTaps, c, cutoff);
        }
    }

    static void fill(float *table, int tapCount, int c, double cutoff)
    {
        for (int p = 0; p < phases; ++p)
        {
            const double fraction = double(p) / phases;
            double sum = 0.;
            auto *weights = table + (c * phases + p) * tapCount;
            for (int t = 0; t < tapCount; ++t)
            {
                const double distance = double(t - tapCount / 2 + 1) - fraction;
                const double x = pi * cutoff * distance;
                const double sinc = std::abs(x) < 1.e-12 ? 1. : std::sin(x) / x;
                const double window = 0.5 + 0.5 * std::cos(pi * distance / (tapCount / 2));
                weights[t] = float(cutoff * sinc * window);
                sum += weights[t];
            }
            for (int t = 0; t < tapCount; ++t)
                weights[t] = float(weights[t] / sum);
        }
    }

    const float *weights(double position, float speed, int tapCount) const
    {
        const double cutoff = std::clamp(1. / std::abs(double(speed)), 0.125, 1.);
        const int c = std::clamp(int(std::lround((cutoff - 0.125) * (cutoffs - 1) / 0.875)), 0, cutoffs - 1);
        const double fraction = position - std::floor(position);
        const int p = std::clamp(int(fraction * phases), 0, phases - 1);
        const auto offset = (c * phases + p) * tapCount;
        return tapCount == normalTaps ? normal.data() + offset : scratch.data() + offset;
    }
};

const ResamplerTable &resamplerTable()
{
    static const ResamplerTable table;
    return table;
}
} // namespace

AudioPlayer::AudioPlayer(QObject *parent) :
    QObject{parent}
{
    (void)resamplerTable();
    // One GUI timer for every player, including players triggered by audio.
    static auto *notifications = []
    {
        auto *timer = new QTimer{QCoreApplication::instance()};
        timer->setInterval(33);
        timer->start();
        return timer;
    }();
    connect(notifications, &QTimer::timeout, this, [this]
            {
                const bool playing = m_playing.load();
                if (playing || m_lastNotifiedPlaying)
                    emit positionChanged(m_position.load());
                if (playing != m_lastNotifiedPlaying)
                {
                    m_lastNotifiedPlaying = playing;
                    emit playingChanged(playing);
                }
            });
}

AudioPlayer::AudioPlayer(const QAudioBuffer &buffer, QObject *parent) :
    AudioPlayer{parent}
{
    m_buffer = buffer;
}

void AudioPlayer::writeSamples(frame_t *begin, frame_t *end, PeakLevels *levels)
{
    if (!m_playing.load(std::memory_order_relaxed))
        return;

    // A buffer replacement is rare. Never wait for the UI thread in the audio callback.
    std::unique_lock<std::mutex> lock{m_bufferMutex, std::try_to_lock};
    if (!lock.owns_lock())
        return;
    const QAudioBuffer &buffer = m_buffer;
    const auto loop = m_loop;

    const auto count = buffer.frameCount();
    if (!buffer.isValid() || count <= 0)
    {
        m_playing.store(false, std::memory_order_relaxed);
        return;
    }

    const auto *data = buffer.constData<frame_t>();
    const float volume = m_volume.load(std::memory_order_relaxed);
    // Stereo balance: center is unity, extremes mute the opposite channel.
    const float pan = m_pan.load(std::memory_order_relaxed);
    const float leftGain = volume * (1.f - std::max(pan, 0.f));
    const float rightGain = volume * (1.f + std::min(pan, 0.f));
    const bool stopOnEnd = m_stopOnEnd.load(std::memory_order_relaxed);
    const unsigned int seekGeneration = m_seekGeneration.load(std::memory_order_acquire);
    if (m_renderSeekGeneration != seekGeneration)
    {
        m_renderPosition = m_seekPosition.load(std::memory_order_relaxed);
        m_renderSeekGeneration = seekGeneration;
    }

    double position = m_renderPosition;
    float speed = m_renderSpeed;
    const float targetSpeed = m_speed.load(std::memory_order_relaxed);
    const bool validLoop = loop && std::isfinite(loop->first) && std::isfinite(loop->second) && loop->first >= 0. && loop->second <= count && loop->second - loop->first >= 1.;
    const auto loopStart = validLoop ? static_cast<qint64>(std::floor(loop->first)) : 0;
    const auto loopEnd = validLoop ? static_cast<qint64>(std::ceil(loop->second)) : 0;
    bool ended = false;
    float peakLeft = 0, peakRight = 0;

    // Normal one-shot samples need only gain, additive mixing and peak collection.
    // Keep loops, fractional seeks and changing speeds on the general playback path.
    if (!validLoop && speed == 1.f && targetSpeed == 1.f && std::isfinite(position) && position >= 0. && position < count && position == std::floor(position))
    {
        const auto frames = std::min<std::ptrdiff_t>(end - begin, count - static_cast<qint64>(position));
        const auto *source = data + static_cast<qint64>(position);
        for (std::ptrdiff_t i = 0; i < frames; ++i)
        {
            const float left = source[i][0] * leftGain;
            const float right = source[i][1] * rightGain;
            begin[i][0] += left;
            begin[i][1] += right;
            if (levels)
            {
                peakLeft = std::max(peakLeft, std::abs(left));
                peakRight = std::max(peakRight, std::abs(right));
            }
        }
        position += frames;
        ended = frames < end - begin;
    }
    else
        for (auto *out = begin; out != end; ++out)
        {
            // A short ramp avoids sudden changes in read position when scratching or moving a speed control.
            speed += (targetSpeed - speed) * (1.f / 88.f);
            if (std::abs(speed - targetSpeed) < 0.00001f)
                speed = targetSpeed;

            if (!std::isfinite(position) || position < 0. || position >= count)
            {
                if (validLoop && std::isfinite(position))
                {
                    const double length = loop->second - loop->first;
                    position = loop->first + std::fmod(std::fmod(position - loop->first, length) + length, length);
                }
                else
                {
                    ended = true;
                    break;
                }
            }

            // A stationary playhead would otherwise output a constant sample (DC).
            const float motionGain = std::clamp(std::abs(speed) * 10.f, 0.f, 1.f);
            if (motionGain == 0.f)
                continue;

            frame_t sample{};
            const auto base = static_cast<qint64>(std::floor(position));
            if (speed == 1.f && position == base)
            {
                sample = data[base];
            }
            else
            {
                const int tapCount = std::abs(speed) <= 1.5f ? normalTaps : scratchTaps;
                const auto *weights = resamplerTable().weights(position, std::max(std::abs(speed), 0.0001f), tapCount);
                for (int t = 0; t < tapCount; ++t)
                {
                    qint64 index = base + t - tapCount / 2 + 1;
                    if (validLoop && (index < loopStart || index >= loopEnd) && index >= loopStart - tapCount && index < loopEnd + tapCount)
                    {
                        const qint64 length = loopEnd - loopStart;
                        index = loopStart + ((index - loopStart) % length + length) % length;
                    }
                    if (index >= 0 && index < count)
                    {
                        sample[0] += data[index][0] * weights[t];
                        sample[1] += data[index][1] * weights[t];
                    }
                }
            }
            const float left = sample[0] * leftGain * motionGain;
            const float right = sample[1] * rightGain * motionGain;
            (*out)[0] += left;
            (*out)[1] += right;
            if (levels)
            {
                peakLeft = std::max(peakLeft, std::abs(left));
                peakRight = std::max(peakRight, std::abs(right));
            }
            position += speed;
            if (validLoop && (position >= loop->second || position < loop->first))
            {
                const double length = loop->second - loop->first;
                position = loop->first + std::fmod(std::fmod(position - loop->first, length) + length, length);
            }
        }

    if (levels)
        levels->publish(peakLeft, peakRight);

    m_renderPosition = position;
    m_renderSpeed = speed;
    // A seek made during this block takes precedence over the rendered position.
    if (m_seekGeneration.load(std::memory_order_acquire) == seekGeneration)
        m_position.store(position, std::memory_order_relaxed);

    if (ended && stopOnEnd)
        m_playing.store(false, std::memory_order_relaxed);
}

void AudioPlayer::setPlaying(bool playing)
{
    m_playing = playing;
    m_lastNotifiedPlaying = playing;
    emit playingChanged(playing);
}

void AudioPlayer::setPosition(double position)
{
    if (!std::isfinite(position))
        return;
    m_seekPosition.store(position, std::memory_order_relaxed);
    m_position = position;
    m_seekGeneration.fetch_add(1, std::memory_order_release);
    emit positionChanged(position);
}

void AudioPlayer::setSpeed(float speed)
{
    if (!std::isfinite(speed))
        return;
    m_speed = speed;
    emit speedChanged(speed);
}

void AudioPlayer::setVolume(float volume)
{
    if (!std::isfinite(volume))
        return;
    m_volume = volume;
    emit volumeChanged(volume);
}

void AudioPlayer::setPan(float pan)
{
    if (!std::isfinite(pan))
        return;
    pan = std::clamp(pan, -1.f, 1.f);
    m_pan.store(pan, std::memory_order_relaxed);
    emit panChanged(pan);
}

void AudioPlayer::setBuffer(const QAudioBuffer &buffer)
{
    stop();
    {
        std::lock_guard<std::mutex> lock{m_bufferMutex};
        m_buffer = buffer;
        m_loop.reset();
    }
    emit bufferChanged(m_buffer);
}

std::optional<std::pair<double, double>> AudioPlayer::loop() const
{
    std::lock_guard<std::mutex> lock{m_bufferMutex};
    return m_loop;
}

void AudioPlayer::setLoop(const std::optional<std::pair<double, double>> &loop)
{
    std::lock_guard<std::mutex> lock{m_bufferMutex};
    m_loop = loop;
}

void AudioPlayer::togglePlaying()
{
    const bool playing = !m_playing.load();
    setPlaying(playing);
}

void AudioPlayer::restart()
{
    setPosition(0.);
    setPlaying(true);
}

void AudioPlayer::stop()
{
    setPosition(0.);
    setPlaying(false);
}

void AudioPlayer::restartFromAudioThread()
{
    m_seekPosition.store(0., std::memory_order_relaxed);
    m_position.store(0.);
    m_seekGeneration.fetch_add(1, std::memory_order_release);
    m_playing.store(true);
}
