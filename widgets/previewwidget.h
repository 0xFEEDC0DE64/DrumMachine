#pragma once

#include <QWidget>
#include <QPixmap>

#include "graphrenderer.h"

class PreviewWidget : public QWidget
{
    Q_OBJECT

public:
    explicit PreviewWidget(QWidget *parent = nullptr);

    void setWaveform(GraphRenderer::WaveformPtr waveform)
    {
        m_waveform = std::move(waveform);
        m_graphCache = {};
        update();
    }

    double position() const
    {
        return m_position;
    }

    void setPosition(double position)
    {
        if (m_position != position)
        {
            m_position = position;
            update();
        }
    }

signals:
    void positionSelected(double sample);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void clicked(int x);

    GraphRenderer::WaveformPtr m_waveform;
    double m_position{};
    QPixmap m_graphCache;
};
