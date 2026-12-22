#include "scratchwidget.h"

#include <cmath>

#include <QPainter>
#include <QMouseEvent>

#include "audioformat.h"

ScratchWidget::ScratchWidget(QWidget *parent) :
    QWidget{parent},
    m_framesPerBeat{frameRate / 4}
{
    connect(&m_timer, &QTimer::timeout, this, &ScratchWidget::timeout);
    m_timer.setSingleShot(true);
    m_timer.setInterval(100);
}

void ScratchWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter{this};
    const QRect area = rect();
    painter.fillRect(area, palette().color(QPalette::Base));
    if (area.isEmpty())
        return;

    const double framesPerPixel = double(m_framesPerBeat) / m_beatWidth;
    const double firstFrame = double(m_position) - (area.width() / 2.) * framesPerPixel;

    // The grid spans the entire widget, including space before or after a track.
    const qint64 firstBeat = qint64(std::floor(firstFrame / m_framesPerBeat));
    const qint64 lastBeat = qint64(std::ceil((firstFrame + area.width() * framesPerPixel) / m_framesPerBeat));
    for (qint64 beat = firstBeat; beat <= lastBeat; ++beat)
    {
        const int x = int(std::round((beat * double(m_framesPerBeat) - firstFrame) / framesPerPixel));
        const bool bar = (beat % 4) == 0;
        painter.setPen(QColor(215, 225, 235, bar ? 45 : 20));
        painter.drawLine(x, area.top(), x, area.bottom());
    }

    if (m_waveform)
        GraphRenderer::render(painter, area, *m_waveform, firstFrame, framesPerPixel,
                              QColor(245, 245, 245, 205), true);

    painter.setPen(QPen(QColor(255, 104, 96, 235), 2));
    painter.drawLine(area.center().x(), area.top(), area.center().x(), area.bottom());
}

void ScratchWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        m_scratching = true;
        m_mouseX = event->x();
        m_timestamp = QDateTime::currentDateTime();
        setMouseTracking(true);
        emit scratchBegin();
        emit scratchSpeed(0.f);
    }
}

void ScratchWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        m_timer.stop();
        emit scratchSpeed(1.f);
        m_scratching = false;
        setMouseTracking(false);
        emit scratchEnd();
    }
}

void ScratchWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_scratching)
    {
        const auto now = QDateTime::currentDateTime();
        const int dx = m_mouseX - event->x();
        const int dt = m_timestamp.msecsTo(now);
        if (dt > 0)
            emit scratchSpeed(float(dx) / dt * m_framesPerBeat / m_beatWidth / 50);

        m_mouseX = event->x();
        m_timestamp = now;
        m_timer.start();
    }
}

void ScratchWidget::timeout()
{
    emit scratchSpeed(0.f);
}
