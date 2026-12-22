#pragma once

#include <memory>
#include <vector>
#include <array>

#include <QWidget>
#include <QTimer>
#include <QVector>
#include "stepsequencer.h"

class QLabel;
class DrumPadSamplesWidget;

namespace Ui
{
class DrumPadSequencerWidget;
}

namespace drumpad_presets
{
struct Preset;
struct Sequence;
}
class DrumMachineSettings;

namespace midi
{
struct MidiMessage;
}

class DrumPadSequencerWidget : public QWidget
{
    Q_OBJECT

public:
    explicit DrumPadSequencerWidget(QWidget *parent = nullptr);
    ~DrumPadSequencerWidget() override;

    void loadSettings(DrumMachineSettings &settings);
    void unsendColors();
    void sendColors();

    void setPreset(const drumpad_presets::Preset &preset);
    void bindSamples(DrumPadSamplesWidget &samples);

    StepSequencer &playback()
    {
        return m_playback;
    }

signals:
    void sendMidi(const midi::MidiMessage &midiMsg);
    void triggerSample(int index);

public slots:
    void midiReceived(const midi::MidiMessage &message);

private slots:
    void playPause();
    void stop();

    void tempoChanged(int tempo);
    void sequenceSelected();
    void pollPlayhead();
    void patternEdited();
    void newSequence();
    void duplicateSequence();
    void saveSequences();

    void updateStatusLabel();

    void selectPrevSequence();
    void selectNextSequence();

private:
    const std::unique_ptr<Ui::DrumPadSequencerWidget> m_ui;

    DrumMachineSettings *m_settings{};

    struct Sequence
    {
        QString name;
        QVector<quint32> steps;
        int length{16};
    };

    QVector<Sequence> m_sequences;
    int m_selected{-1};
    QString m_presetId;
    bool m_dirty{};
    StepSequencer m_playback;
    QTimer m_timer, m_saveTimer;
    void publishPattern();
    void refreshSequences(int selected);
    QString settingsKey() const;

    bool m_sendColors{};
};
