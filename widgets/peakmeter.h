#pragma once
#include <QWidget>
#include <QElapsedTimer>
#include "audiopeaklevels.h"

class PeakMeter : public QWidget
{
public:
    enum class Style
    {
        Full,
        Compact,
        Bars,
        Vertical
    };
    explicit PeakMeter(PeakLevels &levels, QWidget *parent = nullptr, Style style = Style::Full);
    void reset();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;

private:
    void refresh();
    PeakLevels &m_levels;
    Style m_style;
    float m_peak[2]{};
    bool m_clipped{};
    QElapsedTimer m_clipTime;
};
