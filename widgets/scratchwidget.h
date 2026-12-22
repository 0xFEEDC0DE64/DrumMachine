#pragma once

#include <QWidget>
#include <QDateTime>
#include <QTimer>

#include "graphrenderer.h"

class ScratchWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ScratchWidget(QWidget *parent = nullptr);

    void setWaveform(GraphRenderer::WaveformPtr waveform)
    {
        m_waveform = std::move(waveform);
        update();
    }

    std::ptrdiff_t position() const
    {
        return m_position;
    }

    void setPosition(std::ptrdiff_t position)
    {
        if (m_position != position)
        {
            m_position = position;
            update();
        }
    }

    int beatWidth() const
    {
        return m_beatWidth;
    }

    void setBeatWidth(int beatWidth)
    {
        if (beatWidth > 0 && m_beatWidth != beatWidth)
        {
            m_beatWidth = beatWidth;
            update();
        }
    }

    int framesPerBeat() const
    {
        return m_framesPerBeat;
    }

    void setFramesPerBeat(int framesPerBeat)
    {
        if (framesPerBeat > 0 && m_framesPerBeat != framesPerBeat)
        {
            m_framesPerBeat = framesPerBeat;
            update();
        }
    }

signals:
    void scratchBegin();
    void scratchSpeed(float speed);
    void scratchEnd();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private slots:
    void timeout();

private:
    GraphRenderer::WaveformPtr m_waveform;
    std::ptrdiff_t m_position{};
    int m_beatWidth{100};
    int m_framesPerBeat;
    bool m_scratching{};
    int m_mouseX{};
    QDateTime m_timestamp;
    QTimer m_timer;
};
