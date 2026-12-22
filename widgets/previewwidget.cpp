#include "previewwidget.h"

#include <algorithm>

#include <QEvent>
#include <QPainter>
#include <QMouseEvent>

PreviewWidget::PreviewWidget(QWidget *parent) :
    QWidget{parent}
{
}

void PreviewWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    if (width() <= 0 || height() <= 0)
        return;

    if (m_graphCache.isNull() || m_graphCache.size() != size())
    {
        m_graphCache = QPixmap{size()};
        QPainter cachePainter{&m_graphCache};
        cachePainter.fillRect(m_graphCache.rect(), palette().color(QPalette::Base));
        if (m_waveform && m_waveform->frameCount() > 0)
            GraphRenderer::render(cachePainter, m_graphCache.rect(), *m_waveform, 0.,
                                  double(m_waveform->frameCount()) / std::max(1, width()),
                                  QColor(245, 245, 245, 200), true);
    }

    QPainter painter{this};
    painter.drawPixmap(0, 0, m_graphCache);

    if (m_waveform && m_waveform->frameCount() > 0)
    {
        const int x = std::clamp(int(m_position / m_waveform->frameCount() * width()), 0, width());
        painter.fillRect(QRect(0, 0, x, height()), QColor(255, 255, 255, 18));
        painter.setPen(QPen(QColor(255, 104, 96, 235), 2));
        painter.drawLine(x, 0, x, height());
    }
}

void PreviewWidget::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::PaletteChange)
    {
        m_graphCache = {};
        update();
    }
    QWidget::changeEvent(event);
}

void PreviewWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        setMouseTracking(true);
        clicked(event->x());
    }
    QWidget::mousePressEvent(event);
}

void PreviewWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        setMouseTracking(false);
    QWidget::mouseReleaseEvent(event);
}

void PreviewWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons().testFlag(Qt::LeftButton))
        clicked(event->x());
    QWidget::mouseMoveEvent(event);
}

void PreviewWidget::clicked(int x)
{
    if (!m_waveform || width() <= 0)
        return;
    emit positionSelected(double(std::clamp(x, 0, width())) / width() * m_waveform->frameCount());
}
