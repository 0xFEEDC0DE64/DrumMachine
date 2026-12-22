#pragma once

#include <QWidget>

#include <memory>
#include <array>
#include <functional>

#include "drumpadpresets.h"
#include "audioeffects.h"
#include "audiopeaklevels.h"

namespace Ui
{
class DrumPadSamplesWidget;
}

namespace midi
{
struct MidiMessage;
}
class QNetworkAccessManager;
class DrumPadSampleWidget;
class DrumMachineSettings;
struct frame_t;

class DrumPadSamplesWidget : public QWidget
{
    Q_OBJECT

public:
    explicit DrumPadSamplesWidget(QWidget *parent = nullptr);
    ~DrumPadSamplesWidget() override;

    void loadSettings(DrumMachineSettings &settings);

    void setPreset(const drumpad_presets::Preset &preset);
    std::array<QWidget *, 24> sequenceChannelControls();

    void midiReceived(const midi::MidiMessage &message);

    void writeSamples(frame_t *begin, frame_t *end);
    void sequenceActions(uint32_t stops, uint32_t triggers);

    void injectNetworkAccessManager(QNetworkAccessManager &networkAccessManager);
    void injectDecodingThread(QThread &thread);

    void unsendColors();
    void sendColors();

signals:
    void channelMappingChanged();
    void sendMidi(const midi::MidiMessage &midiMsg);

public slots:
    void sequencerTriggerSample(int index);

private slots:
    void showSettings();
    void chokeTriggered(int choke);
    void updateWidgets();
    void stopAll();

private:
    std::array<std::reference_wrapper<DrumPadSampleWidget>, 24> getWidgets();

    const std::unique_ptr<Ui::DrumPadSamplesWidget> m_ui;

    DrumMachineSettings *m_settings{};

    drumpad_presets::Preset m_preset;
    std::atomic<bool> m_swapped{false};
    AudioEffects m_bankEffects[2];
    PeakLevels m_bankLevels[2];
};
