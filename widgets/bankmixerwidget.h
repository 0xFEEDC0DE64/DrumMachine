#pragma once

#include <QGroupBox>

class AudioEffects;
struct PeakLevels;

// The owning page keeps effects and levels alive for this control strip.
class BankMixerWidget : public QGroupBox
{
public:
    BankMixerWidget(const QString &title, AudioEffects &effects, PeakLevels &levels,
                    QWidget *parent = nullptr, Qt::Orientation orientation = Qt::Horizontal);
};
