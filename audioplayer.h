#pragma once

#include <atomic>
#include <mutex>
#include <optional>

#include <QObject>
#include <QAudioBuffer>
#include <QtGlobal>
#include <QTimer>

struct frame_t;
struct PeakLevels;

class AudioPlayer : public QObject
{
    Q_OBJECT

public:
    explicit AudioPlayer(QObject *parent = nullptr);
    explicit AudioPlayer(const QAudioBuffer &buffer, QObject *parent = nullptr);

    void writeSamples(frame_t *begin, frame_t *end, PeakLevels *levels = nullptr);

    bool playing() const
    {
        return m_playing.load();
    }

    void setPlaying(bool playing);

    double position() const
    {
        return m_position.load();
    }

    void setPosition(double position);

    float speed() const
    {
        return m_speed.load();
    }

    void setSpeed(float speed);

    float volume() const
    {
        return m_volume.load();
    }

    void setVolume(float volume);

    float pan() const
    {
        return m_pan.load();
    }

    void setPan(float pan);

    bool stopOnEnd() const
    {
        return m_stopOnEnd.load();
    }

    void setStopOnEnd(bool stopOnEnd)
    {
        m_stopOnEnd = stopOnEnd;
        emit stopOnEndChanged(stopOnEnd);
    }

    const QAudioBuffer &buffer() const
    {
        return m_buffer;
    }

    void setBuffer(const QAudioBuffer &buffer);

    std::optional<std::pair<double, double>> loop() const;
    void setLoop(const std::optional<std::pair<double, double>> &loop);

    void togglePlaying();
    void restart();
    // Audio-thread commands: atomics only, no Qt signals or timers.
    void restartFromAudioThread();

    void stopFromAudioThread()
    {
        m_playing.store(false);
    }

    void stop();

signals:
    void playingChanged(bool playing);
    void positionChanged(double position);
    void speedChanged(float speed);
    void volumeChanged(float volume);
    void panChanged(float pan);
    void stopOnEndChanged(bool stopOnEnd);
    void bufferChanged(const QAudioBuffer &buffer);

private:
    std::atomic_bool m_playing{false};
    std::atomic<double> m_position{0.};
    std::atomic<double> m_seekPosition{0.};
    std::atomic<float> m_speed{1.f};
    std::atomic<float> m_volume{1.f};
    std::atomic<float> m_pan{0.f};
    std::atomic_bool m_stopOnEnd{true};
    mutable std::mutex m_bufferMutex;
    QAudioBuffer m_buffer;
    std::optional<std::pair<double, double>> m_loop;
    // Only the audio callback updates these values.
    double m_renderPosition{0.};
    float m_renderSpeed{1.f};
    std::atomic_uint m_seekGeneration{0};
    unsigned int m_renderSeekGeneration{0};
    bool m_lastNotifiedPlaying{false};
};
