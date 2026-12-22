#include "drumpadsequencerwidget.h"
#include "drumpadsampleswidget.h"
#include "ui_drumpadsequencerwidget.h"
#include "drumpadpresets.h"
#include "drummachinesettings.h"
#include "midicontainers.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QUrl>
#include <QScrollBar>
#include <algorithm>

DrumPadSequencerWidget::DrumPadSequencerWidget(QWidget *parent) :
    QWidget{parent},
    m_ui{std::make_unique<Ui::DrumPadSequencerWidget>()}
{
    m_ui->setupUi(this);
    m_ui->spinBoxTempo->setFixedWidth(100);
    m_ui->spinBoxLength->setFixedWidth(85);
    m_ui->comboBoxSequence->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_ui->comboBoxSequence->setEditable(true);
    m_ui->comboBoxSequence->setInsertPolicy(QComboBox::NoInsert);
    m_ui->comboBoxSequence->setMinimumContentsLength(12);
    m_ui->comboBoxSequence->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_ui->comboBoxSequence->setToolTip(tr("Choose a sequence or edit its name"));
    m_ui->spinBoxLength->setToolTip(tr("Sixteenth-note steps: 16 = one bar in 4/4. Shortening keeps hidden steps for later extension."));
    connect(m_ui->spinBoxTempo, qOverload<int>(&QSpinBox::valueChanged), this, &DrumPadSequencerWidget::tempoChanged);
    connect(m_ui->comboBoxSequence, qOverload<int>(&QComboBox::currentIndexChanged), this, &DrumPadSequencerWidget::sequenceSelected);
    connect(m_ui->comboBoxSequence->lineEdit(), &QLineEdit::editingFinished, this, [this]
            {
                if (m_selected < 0)
                    return;
                const auto name = m_ui->comboBoxSequence->currentText().trimmed();
                if (name.isEmpty() || name == m_sequences[m_selected].name)
                    return;
                m_sequences[m_selected].name = name;
                m_ui->comboBoxSequence->setItemText(m_selected, name);
                m_dirty = true;
                m_saveTimer.start();
            });
    connect(m_ui->pushButtonUp, &QAbstractButton::pressed, this, &DrumPadSequencerWidget::selectPrevSequence);
    connect(m_ui->pushButtonDown, &QAbstractButton::pressed, this, &DrumPadSequencerWidget::selectNextSequence);
    connect(m_ui->pushButtonPlayPause, &QAbstractButton::pressed, this, &DrumPadSequencerWidget::playPause);
    connect(m_ui->pushButtonStop, &QAbstractButton::pressed, this, &DrumPadSequencerWidget::stop);
    connect(m_ui->pushButtonNew, &QPushButton::clicked, this, &DrumPadSequencerWidget::newSequence);
    connect(m_ui->pushButtonDuplicate, &QPushButton::clicked, this, &DrumPadSequencerWidget::duplicateSequence);
    connect(m_ui->spinBoxLength, qOverload<int>(&QSpinBox::valueChanged), &m_ui->stepGrid->gridModel(), &StepGridModel::setLength);
    connect(&m_ui->stepGrid->gridModel(), &StepGridModel::edited, this, &DrumPadSequencerWidget::patternEdited);
    connect(m_ui->stepGrid, &StepGridWidget::audition, this, &DrumPadSequencerWidget::triggerSample);
    connect(m_ui->stepGrid, &StepGridWidget::seekRequested, this, [this](int step)
            {
                m_playback.seek(step);
            });
    m_timer.setInterval(33);
    connect(&m_timer, &QTimer::timeout, this, &DrumPadSequencerWidget::pollPlayhead);
    m_timer.start(); // Display only; timing and sample triggers belong to audio.
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(400);
    connect(&m_saveTimer, &QTimer::timeout, this, &DrumPadSequencerWidget::saveSequences);
    m_ui->pushButtonNew->setEnabled(false);
    sequenceSelected();
}

void DrumPadSequencerWidget::bindSamples(DrumPadSamplesWidget &samples)
{
    const auto bind = [this, &samples]
    {
        m_ui->stepGrid->setChannelControls(samples.sequenceChannelControls());
    };
    connect(&samples, &DrumPadSamplesWidget::channelMappingChanged, this, bind);
    bind();
}

DrumPadSequencerWidget::~DrumPadSequencerWidget()
{
    saveSequences();
}

void DrumPadSequencerWidget::loadSettings(DrumMachineSettings &settings)
{
    m_settings = &settings;

    m_ui->pushButtonUp->setLearnSetting(settings.drumpadPrevSequence());
    m_ui->pushButtonDown->setLearnSetting(settings.drumpadNextSequence());
    m_ui->pushButtonPlayPause->setLearnSetting(settings.drumpadPlayPause());
    m_ui->pushButtonStop->setLearnSetting(settings.drumpadStopSequence());

    connect(m_ui->pushButtonUp, &MidiButton::learnSettingChanged, &settings, &DrumMachineSettings::setDrumpadPrevSequence);
    connect(m_ui->pushButtonDown, &MidiButton::learnSettingChanged, &settings, &DrumMachineSettings::setDrumpadNextSequence);
    connect(m_ui->pushButtonPlayPause, &MidiButton::learnSettingChanged, &settings, &DrumMachineSettings::setDrumpadPlayPause);
    connect(m_ui->pushButtonStop, &MidiButton::learnSettingChanged, &settings, &DrumMachineSettings::setDrumpadStopSequence);
}

void DrumPadSequencerWidget::unsendColors()
{
    m_sendColors = false;

    const quint8 color = m_settings ? m_settings->colorOff() : quint8{0};

    emit sendMidi(midi::MidiMessage{
        .channel = m_ui->pushButtonUp->learnSetting().channel,
        .cmd = m_ui->pushButtonUp->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonUp->learnSetting().note,
        .velocity = color});
    emit sendMidi(midi::MidiMessage{
        .channel = m_ui->pushButtonDown->learnSetting().channel,
        .cmd = m_ui->pushButtonDown->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonDown->learnSetting().note,
        .velocity = color});
    emit sendMidi(midi::MidiMessage{
        .channel = m_ui->pushButtonPlayPause->learnSetting().channel,
        .cmd = m_ui->pushButtonPlayPause->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonPlayPause->learnSetting().note,
        .velocity = color});
    emit sendMidi(midi::MidiMessage{
        .channel = m_ui->pushButtonStop->learnSetting().channel,
        .cmd = m_ui->pushButtonStop->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonStop->learnSetting().note,
        .velocity = color});
}

void DrumPadSequencerWidget::sendColors()
{
    m_sendColors = true;

    emit sendMidi(midi::MidiMessage{
        .channel = m_ui->pushButtonUp->learnSetting().channel,
        .cmd = m_ui->pushButtonUp->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonUp->learnSetting().note,
        .velocity = m_settings ? m_settings->drumpadColorPrevSequence() : quint8{127}});
    emit sendMidi(midi::MidiMessage{
        .channel = m_ui->pushButtonDown->learnSetting().channel,
        .cmd = m_ui->pushButtonDown->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonDown->learnSetting().note,
        .velocity = m_settings ? m_settings->drumpadColorNextSequence() : quint8{127}});
    emit sendMidi(midi::MidiMessage{
        .channel = m_ui->pushButtonPlayPause->learnSetting().channel,
        .cmd = m_ui->pushButtonPlayPause->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonPlayPause->learnSetting().note,
        .velocity = m_settings ? m_settings->drumpadColorPlayPause() : quint8{3}});
    emit sendMidi(midi::MidiMessage{
        .channel = m_ui->pushButtonStop->learnSetting().channel,
        .cmd = m_ui->pushButtonStop->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonStop->learnSetting().note,
        .velocity = m_settings ? m_settings->drumpadColorStopSequence() : quint8{60}});
}

QString DrumPadSequencerWidget::settingsKey() const
{
    return "drumpad/sequenceEditor/" + QString::fromLatin1(QUrl::toPercentEncoding(m_presetId));
}

void DrumPadSequencerWidget::setPreset(const drumpad_presets::Preset &preset)
{
    saveSequences();
    stop();
    m_selected = -1;
    m_sequences.clear();
    m_presetId = preset.id.value_or(preset.name.value_or(QString{}));
    {
        const QSignalBlocker blocker{m_ui->spinBoxTempo};
        m_ui->spinBoxTempo->setValue(preset.tempo.value_or(120));
    }
    m_ui->stepGrid->gridModel().setFiles(preset.files);
    m_ui->pushButtonNew->setEnabled(preset.files.has_value());
    const auto import = [this](const QString &prefix, const auto &groups)
    {
        if (!groups)
            return;
        for (const auto &group : *groups)
            for (const auto &source : group.second)
            {
                Sequence sequence;
                sequence.name = prefix + "/" + group.first + "/" + source.name.value_or(tr("Untitled"));
                // Most downloaded presets encode N steps as sequencerSize=N+1.
                int length = source.sequencerSize.value_or(17);
                if (length > 1 && (length - 1) % 16 == 0)
                    --length;
                int last = 0;
                if (source.pads)
                    for (const auto &row : *source.pads)
                    {
                        bool valid = false;
                        const int pad = row.first.toInt(&valid);
                        if (!valid || pad < 0 || pad >= 24)
                            continue;
                        for (const auto &note : row.second)
                            if (note.start && *note.start >= 0 && *note.start < StepSequencer::MaxSteps)
                                last = std::max(last, *note.start + 1);
                    }
                sequence.length = std::clamp(std::max(length, last), 1, StepSequencer::MaxSteps);
                sequence.steps.fill(0, sequence.length);
                if (source.pads)
                    for (const auto &row : *source.pads)
                    {
                        bool valid = false;
                        const int pad = row.first.toInt(&valid);
                        if (!valid || pad < 0 || pad >= 24)
                            continue;
                        for (const auto &note : row.second)
                            if (note.start && *note.start >= 0 && *note.start < sequence.length)
                                sequence.steps[*note.start] |= 1u << pad;
                    }
                m_sequences.append(sequence);
            }
    };
    import("beatSchool", preset.beatSchool);
    import("easyPlay", preset.easyPlay);
    if (m_settings && !m_presetId.isEmpty())
    {
        const auto document = QJsonDocument::fromJson(m_settings->value(settingsKey()).toByteArray());
        const auto root = document.object();
        if (root["version"].toInt() == 1 && root["sequences"].isArray())
        {
            QVector<Sequence> saved;
            for (const auto &value : root["sequences"].toArray())
            {
                if (!value.isObject() || saved.size() >= 256)
                    break;
                const auto o = value.toObject();
                Sequence sequence;
                sequence.name = o["name"].toString(tr("Untitled"));
                sequence.length = std::clamp(o["length"].toInt(16), 1, StepSequencer::MaxSteps);
                const auto steps = o["steps"].toArray();
                sequence.steps.fill(0, std::max(sequence.length, std::min(steps.size(), StepSequencer::MaxSteps)));
                for (int i = 0; i < steps.size() && i < sequence.steps.size(); ++i)
                    sequence.steps[i] = quint32(steps[i].toInt()) & 0x00ffffffu;
                saved.append(sequence);
            }
            if (!saved.isEmpty())
            {
                m_sequences = std::move(saved);
                const QSignalBlocker blocker{m_ui->spinBoxTempo};
                m_ui->spinBoxTempo->setValue(root["bpm"].toInt(120));
            }
        }
    }
    if (m_sequences.isEmpty())
        m_sequences.append({tr("Sequence 1"), QVector<quint32>(16, 0), 16});
    m_dirty = false;
    refreshSequences(0);
}

void DrumPadSequencerWidget::refreshSequences(int selected)
{
    {
        const QSignalBlocker blocker{m_ui->comboBoxSequence};
        m_ui->comboBoxSequence->clear();
        for (const auto &sequence : m_sequences)
            m_ui->comboBoxSequence->addItem(sequence.name);
        m_ui->comboBoxSequence->setCurrentIndex(selected);
    }
    sequenceSelected();
}

void DrumPadSequencerWidget::saveSequences()
{
    m_saveTimer.stop();
    if (!m_dirty || !m_settings || m_presetId.isEmpty())
        return;
    QJsonArray sequences;
    for (const auto &sequence : m_sequences)
    {
        QJsonArray steps;
        for (const auto mask : sequence.steps)
            steps.append(int(mask));
        sequences.append(QJsonObject{{"name", sequence.name}, {"length", sequence.length}, {"steps", steps}});
    }
    m_settings->setValue(settingsKey(), QJsonDocument(QJsonObject{{"version", 1}, {"bpm", m_ui->spinBoxTempo->value()}, {"sequences", sequences}}).toJson(QJsonDocument::Compact));
    m_dirty = false;
    m_ui->labelSave->setText(tr("Saved locally"));
}

void DrumPadSequencerWidget::publishPattern()
{
    StepSequencer::Pattern pattern;
    pattern.bpm = m_ui->spinBoxTempo->value();
    if (m_selected >= 0 && m_selected < m_sequences.size())
    {
        const auto &sequence = m_sequences[m_selected];
        pattern.length = sequence.length;
        for (int i = 0; i < sequence.length; ++i)
            pattern.steps[i] = sequence.steps[i];
    }
    m_playback.setPattern(pattern);
}

void DrumPadSequencerWidget::patternEdited()
{
    if (m_selected < 0)
        return;
    auto &sequence = m_sequences[m_selected];
    sequence.steps = m_ui->stepGrid->gridModel().steps();
    sequence.length = m_ui->stepGrid->gridModel().length();
    if (m_playback.currentStep() >= sequence.length)
        m_playback.seek(0);
    publishPattern();
    m_dirty = true;
    m_ui->labelSave->setText(tr("Saving…"));
    m_saveTimer.start();
}

void DrumPadSequencerWidget::newSequence()
{
    if (m_sequences.size() >= 256)
        return;
    const int length = m_ui->spinBoxLength->value();
    m_sequences.append({tr("Sequence %1").arg(m_sequences.size() + 1), QVector<quint32>(length, 0), length});
    refreshSequences(m_sequences.size() - 1);
    m_dirty = true;
    m_saveTimer.start();
}

void DrumPadSequencerWidget::duplicateSequence()
{
    if (m_selected < 0 || m_sequences.size() >= 256)
        return;
    auto copy = m_sequences[m_selected];
    copy.name += tr(" (copy)");
    m_sequences.append(copy);
    refreshSequences(m_sequences.size() - 1);
    m_dirty = true;
    m_saveTimer.start();
}

void DrumPadSequencerWidget::midiReceived(const midi::MidiMessage &message)
{
    m_ui->pushButtonUp->midiReceived(message);
    m_ui->pushButtonDown->midiReceived(message);
    m_ui->pushButtonPlayPause->midiReceived(message);
    m_ui->pushButtonStop->midiReceived(message);
}

void DrumPadSequencerWidget::playPause()
{
    if (m_selected < 0)
        return;
    m_playback.setPlaying(!m_playback.playing());
    updateStatusLabel();
}

void DrumPadSequencerWidget::stop()
{
    m_playback.stop();
    m_ui->stepGrid->gridModel().setPlayhead(0);
    m_ui->stepGrid->horizontalScrollBar()->setValue(0);
    updateStatusLabel();
}

void DrumPadSequencerWidget::tempoChanged(int)
{
    publishPattern();
    if (m_selected >= 0)
    {
        m_dirty = true;
        m_saveTimer.start();
    }
}

void DrumPadSequencerWidget::sequenceSelected()
{
    stop();
    m_selected = m_ui->comboBoxSequence->currentIndex();
    const bool valid = m_selected >= 0 && m_selected < m_sequences.size();
    m_ui->stepGrid->setEnabled(valid);
    m_ui->pushButtonPlayPause->setEnabled(valid);
    m_ui->pushButtonStop->setEnabled(valid);
    m_ui->pushButtonDuplicate->setEnabled(valid);
    m_ui->spinBoxLength->setEnabled(valid);
    if (valid)
    {
        const auto &sequence = m_sequences[m_selected];
        m_ui->stepGrid->gridModel().setPattern(sequence.steps, sequence.length);
        const QSignalBlocker blocker{m_ui->spinBoxLength};
        m_ui->spinBoxLength->setValue(sequence.length);
    }
    publishPattern();
    updateStatusLabel();
}

void DrumPadSequencerWidget::pollPlayhead()
{
    const int step = std::clamp(m_playback.currentStep(), 0, m_ui->stepGrid->gridModel().length() - 1);
    const bool changed = step != m_ui->stepGrid->gridModel().playhead();
    m_ui->stepGrid->gridModel().setPlayhead(step);
    if (changed && m_playback.playing() && m_ui->checkBoxFollow->isChecked())
    {
        auto *grid = m_ui->stepGrid;
        const int x = grid->columnViewportPosition(step), width = std::max(1, grid->columnWidth(step));
        if (x < 0 || x + width > grid->viewport()->width())
        {
            // Start the next page at the cursor. Rounding down to bar boundaries
            // leaves it partway across the viewport and wastes the preceding space.
            auto *scroll = grid->horizontalScrollBar();
            scroll->setValue(scroll->value() + x);
        }
    }
    updateStatusLabel();
}

void DrumPadSequencerWidget::updateStatusLabel()
{
    m_ui->pushButtonPlayPause->setText(m_playback.playing() ? tr("▮▮") : tr("▶"));
    m_ui->labelStatus->setText(m_selected >= 0 ? tr("%1 / %2").arg(m_playback.currentStep() + 1).arg(m_sequences[m_selected].length) : tr("No sequence"));
}

void DrumPadSequencerWidget::selectPrevSequence()
{
    if (const auto index = m_ui->comboBoxSequence->currentIndex(); index > 0)
        m_ui->comboBoxSequence->setCurrentIndex(index - 1);
}

void DrumPadSequencerWidget::selectNextSequence()
{
    if (const auto index = m_ui->comboBoxSequence->currentIndex(); index + 1 < m_ui->comboBoxSequence->count())
        m_ui->comboBoxSequence->setCurrentIndex(index + 1);
}
