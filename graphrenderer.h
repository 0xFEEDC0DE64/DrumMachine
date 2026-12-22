#pragma once

#include <memory>
#include <vector>

#include <QtGlobal>
#include <QMetaType>

class QAudioBuffer;
class QColor;
class QPainter;
class QRect;

namespace GraphRenderer
{
struct Peak
{
    float amplitude{};
    float power{};
    float bass{};
    float mid{};
    float treble{};
};

// A pyramid of waveform summaries. Building it scans the decoded audio once;
// drawing a resized view only touches a few summaries per screen pixel.
class Waveform
{
public:
    explicit Waveform(const QAudioBuffer &buffer);

    qint64 frameCount() const
    {
        return m_frameCount;
    }

    Peak sample(double firstFrame, double lastFrame) const;

private:
    qint64 m_frameCount{};
    qint64 m_baseBinFrames{64};
    std::vector<std::vector<Peak>> m_levels;
};

using WaveformPtr = std::shared_ptr<const Waveform>;

void render(QPainter &painter, const QRect &rect, const Waveform &waveform,
            double firstFrame, double framesPerPixel, const QColor &tint,
            bool frequencyColors = false);

void renderProgressBackground(QPainter &painter, const QRect &rect, const Waveform &waveform,
                              double progress, const QColor &foreground);
}

Q_DECLARE_METATYPE(GraphRenderer::WaveformPtr)
