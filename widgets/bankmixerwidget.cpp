#include "bankmixerwidget.h"

#include <QDial>
#include <QLabel>
#include <QSlider>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include "audioeffects.h"
#include "peakmeter.h"

BankMixerWidget::BankMixerWidget(const QString &title, AudioEffects &effects,
                                 PeakLevels &levels, QWidget *parent, Qt::Orientation orientation) :
    QGroupBox{title, parent}
{
    const bool vertical = orientation == Qt::Vertical;
    auto *layout = new QHBoxLayout{this};
    layout->setContentsMargins(5, 5, 5, 5);
    layout->setSpacing(4);
    auto *knobs = new QBoxLayout{vertical ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight};
    knobs->setSpacing(2);
    layout->addLayout(knobs);
    if (vertical)
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    const char *names[] = {"Low", "Mid", "High", "Filter"};
    for (int i = 0; i < 4; ++i)
    {
        auto *column = new QBoxLayout{vertical ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom};
        auto *dial = new QDial{this};
        dial->setObjectName(QString::fromLatin1(names[i]));
        dial->setAccessibleName(QString::fromLatin1(names[i]));
        dial->setRange(-100, 100);
        dial->setValue(0);
        dial->setFixedSize(36, 36);
        dial->setToolTip(i == 3 ? tr("Left: low-pass • Center: bypass • Right: high-pass") : tr("EQ: −24 to +12 dB"));
        column->addWidget(new QLabel{QString::fromLatin1(names[i]), this}, 0, Qt::AlignHCenter);
        column->addWidget(dial, 0, Qt::AlignHCenter);
        knobs->addLayout(column);
        connect(dial, &QDial::valueChanged, this, [&effects, i](int value)
                {
                    effects.set(static_cast<AudioEffects::Parameter>(i), value / 100.f);
                });
    }
    auto *volumeColumn = new QVBoxLayout;
    auto *volume = new QSlider{orientation, this};
    volume->setObjectName("volume");
    volume->setAccessibleName(tr("Bank volume"));
    volume->setRange(0, 100);
    volume->setValue(100);
    if (!vertical)
        volume->setMinimumWidth(90);
    else
        volume->setMinimumHeight(100);
    volume->setToolTip(tr("Bank volume after EQ/filter: 0% mute, 100% unity"));
    volumeColumn->addWidget(new QLabel{tr("Volume"), this});
    auto *meter = new PeakMeter{levels, this, vertical ? PeakMeter::Style::Vertical : PeakMeter::Style::Full};
    if (vertical)
    {
        auto *faderRow = new QHBoxLayout;
        faderRow->setSpacing(3);
        faderRow->addWidget(volume);
        faderRow->addWidget(meter);
        volumeColumn->addLayout(faderRow, 1);
    }
    else
    {
        volumeColumn->addWidget(volume);
        volumeColumn->addWidget(meter);
    }
    meter->setToolTip(tr("Bank output peaks after EQ/filter and bank volume, before master.\nRed CLIP indicates peaks above ±1.0; clears after 2 seconds without clipping, or on click."));
    layout->addLayout(volumeColumn, 1);
    connect(volume, &QSlider::valueChanged, this, [&effects](int value)
            {
                effects.set(AudioEffects::Gain, value / 100.f);
            });
}
