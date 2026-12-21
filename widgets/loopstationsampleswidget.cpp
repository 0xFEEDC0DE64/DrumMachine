#include "loopstationsampleswidget.h"
#include "ui_loopstationsampleswidget.h"

#include <algorithm>
#include <vector>
#include <QDial>
#include <QLabel>
#include <QCheckBox>
#include <QGroupBox>
#include <QSlider>
#include "peakmeter.h"

#include "loopstationpresets.h"
#include "drummachinesettings.h"
#include "loopstationsettingsdialog.h"

LoopStationSamplesWidget::LoopStationSamplesWidget(QWidget *parent) :
    QWidget{parent},
    m_ui{std::make_unique<Ui::LoopStationSamplesWidget>()},
    m_timer{this}
{
    m_ui->setupUi(this);
    m_ui->horizontalSlider->setEnabled(false); // Beat display, not an input control.
    auto *exclusive = new QCheckBox(tr("Exclusive per side"), this);
    exclusive->setObjectName("exclusivePerSide");
    exclusive->setToolTip(tr("Allow one loop per category on each side, instead of one across both sides"));
    m_ui->horizontalLayout->addWidget(exclusive);
    connect(exclusive, &QCheckBox::toggled, this, [this](bool enabled) {
        m_exclusivePerSide = enabled;
        if (m_settings) m_settings->setValue("loopstation/exclusivePerSide", enabled);
        // Reconcile active selections when returning to cross-bank exclusivity.
        if (!enabled) {
            bool selected[6]{};
            for (LoopStationSampleWidget &pad : getWidgets()) {
                if (!pad.loopEnabled()) continue;
                if (selected[pad.category()]) pad.setLoopEnabled(false);
                else selected[pad.category()] = true;
            }
        }
    });
    for (int bank=0; bank<2; ++bank) {
        auto *group = new QGroupBox(bank==0 ? tr("Left bank") : tr("Right bank"), this);
        group->setObjectName(bank==0 ? "leftMixer" : "rightMixer");
        auto *layout = new QHBoxLayout(group);
        const char *names[] = {"Low", "Mid", "High", "Filter"};
        for (int i=0; i<4; ++i) {
            auto *column = new QVBoxLayout;
            auto *dial = new QDial(group);
            dial->setObjectName(QString::fromLatin1(names[i]));
            dial->setAccessibleName(QString::fromLatin1(names[i]));
            dial->setRange(-100,100);
            dial->setValue(0);
            dial->setFixedSize(36,36);
            dial->setToolTip(i==3 ? tr("Left: low-pass • Center: bypass • Right: high-pass") : tr("EQ: −24 to +12 dB"));
            column->addWidget(new QLabel(QString::fromLatin1(names[i]), group), 0, Qt::AlignHCenter);
            column->addWidget(dial, 0, Qt::AlignHCenter);
            layout->addLayout(column);
            connect(dial, &QDial::valueChanged, this, [this,bank,i](int value) {
                m_bankEffects[bank].set(static_cast<AudioEffects::Parameter>(i), value/100.f);
            });
        }
        auto *volumeColumn = new QVBoxLayout;
        auto *volume = new QSlider(Qt::Horizontal, group);
        volume->setObjectName("volume");
        volume->setAccessibleName(tr("Bank volume"));
        volume->setRange(0,100);
        volume->setValue(100);
        volume->setMinimumWidth(90);
        volume->setToolTip(tr("Bank volume after EQ/filter: 0% mute, 100% unity"));
        volumeColumn->addWidget(new QLabel(tr("Volume"), group));
        volumeColumn->addWidget(volume);
        auto *meter = new PeakMeter(m_bankLevels[bank], group);
        meter->setToolTip(tr("Bank output peaks after EQ/filter and bank volume, before master.\nRed CLIP indicates peaks above ±1.0; clears after 2 seconds without clipping, or on click."));
        volumeColumn->addWidget(meter);
        layout->addLayout(volumeColumn, 1);
        connect(volume, &QSlider::valueChanged, this, [this,bank](int value) {
            m_bankEffects[bank].set(AudioEffects::Gain, value/100.f);
        });
        m_ui->gridLayout->addWidget(group, 1, bank==0 ? 1 : 6, 1, 4);
    }
    // Use actual screen positions; preset numbering runs in two-row groups.
    std::vector<std::pair<int, QWidget*>> order;
    for (LoopStationSampleWidget &pad : getWidgets()) {
        int row, column, rowSpan, columnSpan;
        m_ui->gridLayout->getItemPosition(m_ui->gridLayout->indexOf(&pad), &row, &column, &rowSpan, &columnSpan);
        order.emplace_back(row*100+column, pad.findChild<QWidget*>("pushButtonPlay"));
    }
    std::sort(order.begin(), order.end());
    for (size_t i=1; i<order.size(); ++i) QWidget::setTabOrder(order[i-1].second, order[i].second);

    connect(m_ui->pushButtonSettings, &QAbstractButton::pressed, this, &LoopStationSamplesWidget::showSettings);

    connect(m_ui->spinBoxBpm, qOverload<int>(&QSpinBox::valueChanged), this, &LoopStationSamplesWidget::tempoChanged);

    connect(m_ui->pushButtonPlayPause, &QAbstractButton::pressed, this, &LoopStationSamplesWidget::playPausePressed);
    connect(m_ui->pushButtonStop, &QAbstractButton::pressed, this, &LoopStationSamplesWidget::stopPressed);

    connect(&m_timer, &QTimer::timeout, this, &LoopStationSamplesWidget::timeout);

    m_timer.setTimerType(Qt::PreciseTimer);

    quint8 padNr{};
    for (LoopStationSampleWidget &widget : getWidgets())
    {
        widget.setPadNr(padNr++);
        connect(&widget, &LoopStationSampleWidget::sendMidi, this, &LoopStationSamplesWidget::sendMidi);
        connect(&widget, &LoopStationSampleWidget::loopEnabledChanged, this, &LoopStationSamplesWidget::loopEnabledChanged);
        connect(&widget, &LoopStationSampleWidget::playingChanged, this, &LoopStationSamplesWidget::playingChanged);
    }

    constexpr const auto setCategories = [](auto category, auto *widget0, auto *widget1, auto *widget2, auto *widget3, auto *widget4, auto *widget5, auto *widget6, auto *widget7){
        widget0->setCategory(category);
        widget1->setCategory(category);
        widget2->setCategory(category);
        widget3->setCategory(category);
        widget4->setCategory(category);
        widget5->setCategory(category);
        widget6->setCategory(category);
        widget7->setCategory(category);
    };
    setCategories(0, m_ui->sampleWidget0,  m_ui->sampleWidget1,  m_ui->sampleWidget2,  m_ui->sampleWidget3,
                     m_ui->sampleWidget24, m_ui->sampleWidget25, m_ui->sampleWidget26, m_ui->sampleWidget27);
    setCategories(1, m_ui->sampleWidget4,  m_ui->sampleWidget5,  m_ui->sampleWidget6,  m_ui->sampleWidget7,
                     m_ui->sampleWidget28, m_ui->sampleWidget29, m_ui->sampleWidget30, m_ui->sampleWidget31);
    setCategories(2, m_ui->sampleWidget8,  m_ui->sampleWidget9,  m_ui->sampleWidget10, m_ui->sampleWidget11,
                     m_ui->sampleWidget32, m_ui->sampleWidget33, m_ui->sampleWidget34, m_ui->sampleWidget35);
    setCategories(3, m_ui->sampleWidget12, m_ui->sampleWidget13, m_ui->sampleWidget14, m_ui->sampleWidget15,
                     m_ui->sampleWidget36, m_ui->sampleWidget37, m_ui->sampleWidget38, m_ui->sampleWidget39);
    setCategories(4, m_ui->sampleWidget16, m_ui->sampleWidget17, m_ui->sampleWidget18, m_ui->sampleWidget19,
                     m_ui->sampleWidget40, m_ui->sampleWidget41, m_ui->sampleWidget42, m_ui->sampleWidget43);
    setCategories(5, m_ui->sampleWidget20, m_ui->sampleWidget21, m_ui->sampleWidget22, m_ui->sampleWidget23,
                     m_ui->sampleWidget44, m_ui->sampleWidget45, m_ui->sampleWidget46, m_ui->sampleWidget47);
}

LoopStationSamplesWidget::~LoopStationSamplesWidget() = default;

void LoopStationSamplesWidget::loadSettings(DrumMachineSettings &settings)
{
    m_settings = &settings;
    findChild<QCheckBox*>("exclusivePerSide")->setChecked(settings.value("loopstation/exclusivePerSide", false).toBool());

    m_ui->pushButtonPlayPause->setLearnSetting(settings.loopstationPlayPause());
    m_ui->pushButtonStop->setLearnSetting(settings.loopstationStop());

    connect(m_ui->pushButtonPlayPause, &MidiButton::learnSettingChanged, &settings, &DrumMachineSettings::setLoopstationPlayPause);
    connect(m_ui->pushButtonStop, &MidiButton::learnSettingChanged, &settings, &DrumMachineSettings::setLoopstationStop);

    for (LoopStationSampleWidget &widget : getWidgets())
        widget.loadSettings(settings);
}

void LoopStationSamplesWidget::setPreset(const loopstation_presets::Preset &preset)
{
    assert(preset.id);
    assert(preset.pads);
    assert(preset.bpm);

    const auto &presetId = *preset.id;
    const auto &widgets = getWidgets();
    const auto &pads = *preset.pads;

    stopPressed();
    m_ui->spinBoxBpm->setValue(*preset.bpm);

    auto iter = std::begin(widgets);
    auto iter2 = std::begin(pads);
    int i{};
    for (; iter != std::end(widgets) && iter2 != std::end(pads); iter++, iter2++)
    {
        auto &widget = ((*iter)).get();
        widget.setSample(presetId, QString{"%0_%1.wav"}.arg(presetId).arg(++i, 2, 10, QLatin1Char('0')), *iter2);
    }
}

void LoopStationSamplesWidget::midiReceived(const midi::MidiMessage &message)
{
    m_ui->pushButtonPlayPause->midiReceived(message);
    m_ui->pushButtonStop->midiReceived(message);

    for (LoopStationSampleWidget &widget : getWidgets())
        widget.midiReceived(message);
}

void LoopStationSamplesWidget::writeSamples(frame_t *begin, frame_t *end)
{
    const auto widgets = getWidgets();
    while (begin != end) {
        const auto count = std::min<std::ptrdiff_t>(256, end-begin);
        for (int bank=0; bank<2; ++bank) {
            std::array<frame_t,256> buffer{};
            for (int i=bank*24; i<(bank+1)*24; ++i)
                widgets[i].get().writeSamples(buffer.data(), buffer.data()+count);
            m_bankEffects[bank].process(buffer.data(), buffer.data()+count);
            m_bankLevels[bank].measure(buffer.data(), buffer.data()+count);
            for (int i=0; i<count; ++i)
                for (int c=0; c<2; ++c) begin[i][c] += buffer[i][c];
        }
        begin += count;
    }
}

void LoopStationSamplesWidget::injectNetworkAccessManager(QNetworkAccessManager &networkAccessManager)
{
    for (LoopStationSampleWidget &widget : getWidgets())
        widget.injectNetworkAccessManager(networkAccessManager);
}

void LoopStationSamplesWidget::injectDecodingThread(QThread &thread)
{
    for (LoopStationSampleWidget &widget : getWidgets())
        widget.injectDecodingThread(thread);
}

void LoopStationSamplesWidget::unsendColors()
{    
    const quint8 color = m_settings ? m_settings->colorOff() : quint8{0};

    emit sendMidi(midi::MidiMessage {
        .channel = m_ui->pushButtonPlayPause->learnSetting().channel,
        .cmd = m_ui->pushButtonPlayPause->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonPlayPause->learnSetting().note,
        .velocity = color
    });
    emit sendMidi(midi::MidiMessage {
        .channel = m_ui->pushButtonStop->learnSetting().channel,
        .cmd = m_ui->pushButtonStop->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonStop->learnSetting().note,
        .velocity = color
    });

    for (LoopStationSampleWidget &widget : getWidgets())
        widget.unsendColor();
}

void LoopStationSamplesWidget::sendColors()
{
    emit sendMidi(midi::MidiMessage {
        .channel = m_ui->pushButtonPlayPause->learnSetting().channel,
        .cmd = m_ui->pushButtonPlayPause->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonPlayPause->learnSetting().note,
        .velocity = m_settings ? m_settings->loopstationColorPlayPause() : quint8{3}
    });
    emit sendMidi(midi::MidiMessage {
        .channel = m_ui->pushButtonStop->learnSetting().channel,
        .cmd = m_ui->pushButtonStop->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonStop->learnSetting().note,
        .velocity = m_settings ? m_settings->loopstationColorStop() : quint8{60}
    });

    for (LoopStationSampleWidget &widget : getWidgets())
        widget.sendColor(true);
}

void LoopStationSamplesWidget::showSettings()
{
    if (!m_settings)
    {
        qWarning() << "settings are missing";
        return;
    }

    LoopStationSettingsDialog dialog{*m_settings, this};
    dialog.exec();
}

void LoopStationSamplesWidget::timeout()
{
    for (LoopStationSampleWidget &widget : getWidgets())
        widget.blink();

    if (m_pos >= 7)
    {
        for (LoopStationSampleWidget &widget : getWidgets())
            widget.timeout();
        m_pos = 0;
    }
    else
    {
        if (m_pos == 3)
        {
            for (LoopStationSampleWidget &widget : getWidgets())
                widget.timeout();
        }

        m_pos++;
    }
    m_ui->horizontalSlider->setValue(m_pos);
}

void LoopStationSamplesWidget::tempoChanged(int tempo)
{
    m_timer.setInterval(1000. * 60. / tempo);
}

void LoopStationSamplesWidget::loopEnabledChanged(bool loopEnabled, quint8 category)
{
    if (loopEnabled)
    {
        for (LoopStationSampleWidget &widget : getWidgets())
        {
            if (widget.category() != category)
                continue;
            const auto *source = qobject_cast<LoopStationSampleWidget*>(sender());
            if (m_exclusivePerSide && source && widget.padNr()/24 != source->padNr()/24)
                continue;
            if (&widget == sender())
                continue;
            widget.setLoopEnabled(false);
        }

        if (!m_timer.isActive())
        {
            m_pos = 0;
            m_ui->horizontalSlider->setValue(m_pos);
            m_timer.start();
            m_ui->pushButtonPlayPause->setText(tr("▮▮"));
            for (LoopStationSampleWidget &widget : getWidgets())
                widget.timeout();
        }
    }
    else
    {
    }
}

void LoopStationSamplesWidget::playPausePressed()
{
    if (m_timer.isActive())
    {
        m_timer.stop();
        m_ui->pushButtonPlayPause->setText(tr("▶"));
    }
    else
    {
        m_timer.start();
        m_ui->pushButtonPlayPause->setText(tr("▮▮"));
        if (m_pos == 0)
            for (LoopStationSampleWidget &widget : getWidgets())
                widget.timeout();
    }
}

void LoopStationSamplesWidget::stopPressed()
{
    m_timer.stop();
    m_ui->pushButtonPlayPause->setText(tr("▶"));
    for (LoopStationSampleWidget &widget : getWidgets())
    {
        widget.setLoopEnabled(false);
        widget.stop();
    }
    m_pos = 0;
    m_ui->horizontalSlider->setValue(m_pos);
}

void LoopStationSamplesWidget::playingChanged(bool playing)
{
    if (playing)
    {

    }
    else
    {
        const auto widgets = getWidgets();
        if (m_timer.isActive() && std::none_of(std::begin(widgets), std::end(widgets), [](const LoopStationSampleWidget &widget){
                                      return widget.playing() || widget.loopEnabled();
                                  }))
        {
            m_timer.stop();
            m_ui->pushButtonPlayPause->setText(tr("▶"));
            m_pos = 0;
            m_ui->horizontalSlider->setValue(m_pos);
        }
    }
}

std::array<std::reference_wrapper<LoopStationSampleWidget>, 48> LoopStationSamplesWidget::getWidgets()
{
    return {
        std::ref(*m_ui->sampleWidget0),
        std::ref(*m_ui->sampleWidget1),
        std::ref(*m_ui->sampleWidget2),
        std::ref(*m_ui->sampleWidget3),
        std::ref(*m_ui->sampleWidget4),
        std::ref(*m_ui->sampleWidget5),
        std::ref(*m_ui->sampleWidget6),
        std::ref(*m_ui->sampleWidget7),
        std::ref(*m_ui->sampleWidget8),
        std::ref(*m_ui->sampleWidget9),
        std::ref(*m_ui->sampleWidget10),
        std::ref(*m_ui->sampleWidget11),
        std::ref(*m_ui->sampleWidget12),
        std::ref(*m_ui->sampleWidget13),
        std::ref(*m_ui->sampleWidget14),
        std::ref(*m_ui->sampleWidget15),
        std::ref(*m_ui->sampleWidget16),
        std::ref(*m_ui->sampleWidget17),
        std::ref(*m_ui->sampleWidget18),
        std::ref(*m_ui->sampleWidget19),
        std::ref(*m_ui->sampleWidget20),
        std::ref(*m_ui->sampleWidget21),
        std::ref(*m_ui->sampleWidget22),
        std::ref(*m_ui->sampleWidget23),
        std::ref(*m_ui->sampleWidget24),
        std::ref(*m_ui->sampleWidget25),
        std::ref(*m_ui->sampleWidget26),
        std::ref(*m_ui->sampleWidget27),
        std::ref(*m_ui->sampleWidget28),
        std::ref(*m_ui->sampleWidget29),
        std::ref(*m_ui->sampleWidget30),
        std::ref(*m_ui->sampleWidget31),
        std::ref(*m_ui->sampleWidget32),
        std::ref(*m_ui->sampleWidget33),
        std::ref(*m_ui->sampleWidget34),
        std::ref(*m_ui->sampleWidget35),
        std::ref(*m_ui->sampleWidget36),
        std::ref(*m_ui->sampleWidget37),
        std::ref(*m_ui->sampleWidget38),
        std::ref(*m_ui->sampleWidget39),
        std::ref(*m_ui->sampleWidget40),
        std::ref(*m_ui->sampleWidget41),
        std::ref(*m_ui->sampleWidget42),
        std::ref(*m_ui->sampleWidget43),
        std::ref(*m_ui->sampleWidget44),
        std::ref(*m_ui->sampleWidget45),
        std::ref(*m_ui->sampleWidget46),
        std::ref(*m_ui->sampleWidget47),
    };
}
