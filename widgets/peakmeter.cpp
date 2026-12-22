#include "peakmeter.h"
#include <QApplication>
#include <QPainter>
#include <QTimer>
#include <QMouseEvent>
#include <algorithm>
#include <cmath>

namespace
{
QTimer *refreshTimer()
{
    // All meters share one GUI wakeup. QObject connections are removed on deletion.
    static QTimer *timer = []
    {
        auto *result = new QTimer{qApp};
        result->start(33);
        return result;
    }();
    return timer;
}
}

PeakMeter::PeakMeter(PeakLevels &levels, QWidget *parent, Style style) :
    QWidget{parent},
    m_levels{levels},
    m_style{style}
{
    setObjectName("peakMeter");
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_OpaquePaintEvent); // Meter updates must not repaint the waveform behind it.
    if (style == Style::Vertical)
    {
        setFixedWidth(18);
        setMinimumHeight(60);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }
    else
    {
        setMinimumWidth(style == Style::Full ? 120 : style == Style::Bars ? 80
                                                                          : 24);
        setFixedHeight(style == Style::Full ? 32 : style == Style::Bars ? 18
                                                                        : 10);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    setToolTip(tr("Stereo sample peaks, −60 to 0 dBFS.\nRed indicates peaks above ±1.0; clears after 2 seconds without clipping, or on click."));
    connect(refreshTimer(), &QTimer::timeout, this, &PeakMeter::refresh);
}

void PeakMeter::refresh()
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        float value = std::max(m_peak[c] * .89f, m_levels.peak[c].exchange(0, std::memory_order_relaxed));
        if (value < .001f)
            value = 0; // Stop repainting once below the displayed floor.
        changed |= value != m_peak[c];
        m_peak[c] = value;
    }
    const bool clipped = m_levels.clipped.exchange(false, std::memory_order_relaxed);
    if (clipped)
        m_clipTime.start();
    const bool showingClip = m_clipTime.isValid() && m_clipTime.elapsed() < 2000;
    changed |= showingClip != m_clipped;
    m_clipped = showingClip;
    // Consume hidden meters too, so reopening a tab cannot show stale peaks.
    if (changed && isVisible())
        update();
}

void PeakMeter::reset()
{
    m_peak[0] = m_peak[1] = 0;
    m_levels.peak[0].exchange(0, std::memory_order_relaxed);
    m_levels.peak[1].exchange(0, std::memory_order_relaxed);
    m_levels.clipped.exchange(false, std::memory_order_relaxed);
    m_clipped = false;
    m_clipTime.invalidate();
    update();
}

void PeakMeter::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
    {
        m_clipped = false;
        m_clipTime.invalidate();
        m_levels.clipped.exchange(false, std::memory_order_relaxed);
        update();
    }
}

void PeakMeter::paintEvent(QPaintEvent *)
{
    QPainter p{this};
    p.fillRect(rect(), palette().color(QPalette::Window));
    if (m_style == Style::Vertical)
    {
        const int barHeight = height() - 7;
        p.fillRect(QRect(0, 0, width(), 4), m_clipped ? QColor(240, 55, 45) : QColor(45, 48, 50));
        for (int c = 0; c < 2; ++c)
        {
            const QRect bar{c * 10, 7, 8, barHeight};
            p.fillRect(bar, QColor(25, 27, 29));
            const float db = 20 * std::log10(std::max(m_peak[c], .001f));
            const int length = qRound(std::clamp((db + 60) / 60, 0.f, 1.f) * barHeight);
            for (int y = 0; y < length; y += 3)
                p.fillRect(bar.x(), height() - y - std::min(2, length - y), bar.width(), std::min(2, length - y),
                           y > barHeight * .95 ? QColor(240, 70, 60) : y > barHeight * .8 ? QColor(235, 185, 65)
                                                                                          : QColor(80, 190, 130));
        }
        return;
    }
    const bool compact = m_style == Style::Compact;
    const bool bars = m_style == Style::Bars;
    const int barWidth = width() - (bars ? 0 : compact ? 8
                                                       : 50);
    const int barHeight = compact ? 4 : 8;
    for (int c = 0; c < 2; ++c)
    {
        const QRect bar{0, ((compact || bars) ? 0 : 2) + c * (barHeight + 2), barWidth, barHeight};
        p.fillRect(bar, QColor(25, 27, 29));
        const float db = 20 * std::log10(std::max(m_peak[c], .001f));
        const int length = qRound(std::clamp((db + 60) / 60, 0.f, 1.f) * barWidth);
        for (int x = 0; x < length; x += 3)
            p.fillRect(x, bar.y(), std::min(2, length - x), bar.height(), (bars && m_clipped) || x > barWidth * .95 ? QColor(240, 70, 60) : x > barWidth * .8 ? QColor(235, 185, 65)
                                                                                                                                                              : QColor(80, 190, 130));
    }
    if (bars)
        return;
    if (compact)
    {
        p.fillRect(QRect(width() - 5, 0, 5, height()), m_clipped ? QColor(240, 55, 45) : QColor(45, 48, 50));
        return;
    }
    p.setPen(palette().color(QPalette::Text));
    QFont font = p.font();
    font.setPixelSize(9);
    p.setFont(font);
    const int values[]{-60, -30, -12, 0};
    for (int value : values)
    {
        const int x = qRound((value + 60) / 60. * barWidth);
        p.drawText(QRect(std::clamp(x - 9, 0, barWidth - 20), 22, 20, 10), Qt::AlignCenter, QString::number(value));
    }
    const QRect clip{width() - 44, 2, 43, 19};
    p.fillRect(clip, m_clipped ? QColor(210, 40, 40) : QColor(45, 48, 50));
    p.setPen(m_clipped ? Qt::white : QColor(150, 150, 150));
    p.drawText(clip, Qt::AlignCenter, "CLIP");
}
