#include "graphrenderer.h"

#include <algorithm>
#include <cmath>

#include <QAudioBuffer>
#include <QColor>
#include <QPainter>
#include <QRect>

#include "audioformat.h"

namespace
{
constexpr double pi = 3.14159265358979323846;

GraphRenderer::Peak combine(const GraphRenderer::Peak &a, const GraphRenderer::Peak &b)
{
    return {
        std::max(a.amplitude, b.amplitude),
        (a.power + b.power) * 0.5f,
        (a.bass + b.bass) * 0.5f,
        (a.mid + b.mid) * 0.5f,
        (a.treble + b.treble) * 0.5f};
}

QColor spectralColor(const GraphRenderer::Peak &peak, int alpha)
{
    const float bass = std::sqrt(peak.bass);
    const float mid = std::sqrt(peak.mid);
    const float treble = std::sqrt(peak.treble);
    const float sum = bass + mid + treble;
    if (sum < 0.00001f)
        return QColor(125, 165, 190, alpha);

    // Warm bass, green mids, cool treble make a kick visually distinct from a hat.
    return QColor(
        int((245.f * bass + 96.f * mid + 106.f * treble) / sum),
        int((111.f * bass + 213.f * mid + 157.f * treble) / sum),
        int((85.f * bass + 157.f * mid + 238.f * treble) / sum),
        alpha);
}
} // namespace

GraphRenderer::Waveform::Waveform(const QAudioBuffer &buffer)
{
    if (!buffer.isValid() || buffer.frameCount() <= 0)
        return;

    m_frameCount = buffer.frameCount();
    // Keep short one-shots detailed without spending long-track memory on tiny bins.
    m_baseBinFrames = m_frameCount <= frameRate * 10 ? 8 : 64;
    const auto *frames = buffer.constData<frame_t>();
    auto &base = m_levels.emplace_back();
    base.reserve((m_frameCount + m_baseBinFrames - 1) / m_baseBinFrames);

    // Two cheap low-pass states provide rough frequency content for DJ colors.
    const float lowAlpha = float(1. - std::exp(-2. * pi * 220. / frameRate));
    const float highAlpha = float(1. - std::exp(-2. * pi * 2400. / frameRate));
    float lowState = 0.f;
    float highState = 0.f;

    for (qint64 first = 0; first < m_frameCount; first += m_baseBinFrames)
    {
        Peak peak;
        const qint64 last = std::min(first + m_baseBinFrames, m_frameCount);
        for (qint64 i = first; i < last; ++i)
        {
            const float left = frames[i][0];
            const float right = frames[i][1];
            const float mono = (left + right) * 0.5f;
            lowState += lowAlpha * (mono - lowState);
            highState += highAlpha * (mono - highState);
            const float mid = highState - lowState;
            const float treble = mono - highState;
            peak.amplitude = std::max(peak.amplitude, std::max(std::abs(left), std::abs(right)));
            peak.power += (left * left + right * right) * 0.5f;
            peak.bass += lowState * lowState;
            peak.mid += mid * mid;
            peak.treble += treble * treble;
        }
        const float scale = 1.f / float(last - first);
        peak.power *= scale;
        peak.bass *= scale;
        peak.mid *= scale;
        peak.treble *= scale;
        base.push_back(peak);
    }

    while (m_levels.back().size() > 1)
    {
        const auto &previous = m_levels.back();
        std::vector<Peak> next;
        next.reserve((previous.size() + 1) / 2);
        for (size_t i = 0; i < previous.size(); i += 2)
            next.push_back(i + 1 < previous.size() ? combine(previous[i], previous[i + 1]) : previous[i]);
        m_levels.push_back(std::move(next));
    }
}

GraphRenderer::Peak GraphRenderer::Waveform::sample(double firstFrame, double lastFrame) const
{
    if (m_levels.empty() || lastFrame <= 0. || firstFrame >= m_frameCount || lastFrame <= firstFrame)
        return {};

    firstFrame = std::max(0., firstFrame);
    lastFrame = std::min(double(m_frameCount), lastFrame);

    size_t level = 0;
    qint64 binFrames = m_baseBinFrames;
    while (level + 1 < m_levels.size() && binFrames * 2 <= (lastFrame - firstFrame) / 2.)
    {
        ++level;
        binFrames *= 2;
    }

    const auto &bins = m_levels[level];
    const auto firstBin = std::clamp(qint64(firstFrame / binFrames), qint64(0), qint64(bins.size() - 1));
    const auto lastBin = std::clamp(qint64(std::ceil(lastFrame / binFrames)), firstBin + 1, qint64(bins.size()));
    Peak result;
    for (qint64 i = firstBin; i < lastBin; ++i)
    {
        const auto &bin = bins[size_t(i)];
        result.amplitude = std::max(result.amplitude, bin.amplitude);
        result.power += bin.power;
        result.bass += bin.bass;
        result.mid += bin.mid;
        result.treble += bin.treble;
    }
    const float scale = 1.f / float(lastBin - firstBin);
    result.power *= scale;
    result.bass *= scale;
    result.mid *= scale;
    result.treble *= scale;
    return result;
}

void GraphRenderer::render(QPainter &painter, const QRect &rect, const Waveform &waveform,
                           double firstFrame, double framesPerPixel, const QColor &tint,
                           bool frequencyColors)
{
    if (rect.isEmpty() || waveform.frameCount() == 0 || framesPerPixel <= 0.)
        return;

    const int center = rect.center().y();
    const float halfHeight = rect.height() * 0.47f;
    for (int x = 0; x < rect.width(); ++x)
    {
        const auto peak = waveform.sample(firstFrame + x * framesPerPixel,
                                          firstFrame + (x + 1) * framesPerPixel);
        if (peak.amplitude <= 0.f)
            continue;

        const float outer = std::clamp(peak.amplitude, 0.f, 1.f) * halfHeight;
        const float inner = std::clamp(std::sqrt(peak.power) * 1.6f, 0.f, 1.f) * halfHeight;
        QColor color = frequencyColors ? spectralColor(peak, tint.alpha()) : tint;
        color.setAlpha(std::max(1, color.alpha() / 3));
        painter.setPen(color);
        painter.drawLine(rect.x() + x, int(center - outer), rect.x() + x, int(center + outer));
        color.setAlpha(tint.alpha());
        painter.setPen(color);
        painter.drawLine(rect.x() + x, int(center - inner), rect.x() + x, int(center + inner));
    }
}

void GraphRenderer::renderProgressBackground(QPainter &painter, const QRect &rect,
                                             const Waveform &waveform, double progress,
                                             const QColor &foreground)
{
    if (rect.isEmpty() || waveform.frameCount() == 0)
        return;

    painter.fillRect(rect, QColor(0, 0, 0, 48));
    QColor quiet = foreground;
    quiet.setAlpha(50);
    const double framesPerPixel = double(waveform.frameCount()) / rect.width();
    render(painter, rect, waveform, 0., framesPerPixel, quiet);

    const int playedWidth = std::clamp(int(progress * rect.width()), 0, rect.width());
    if (playedWidth > 0)
    {
        const QRect played{rect.x(), rect.y(), playedWidth, rect.height()};
        painter.save();
        painter.setClipRect(played);
        painter.fillRect(played, QColor(255, 255, 255, 18));
        QColor bright = foreground;
        bright.setAlpha(115);
        render(painter, rect, waveform, 0., framesPerPixel, bright);
        painter.restore();
    }
}
