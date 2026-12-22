#pragma once

#include <memory>

#include <QFrame>
#include <QPointer>

#include "drumpadpresets.h"
#include "audioplayer.h"
#include "audiopeaklevels.h"
#include "graphrenderer.h"

namespace Ui
{
class DrumPadSampleWidget;
}
class QNetworkAccessManager;
class QNetworkReply;
class QAudioBuffer;
class AudioDecoder;
class DrumMachineSettings;

namespace midi
{
struct MidiMessage;
}
struct frame_t;

class DrumPadSampleWidget : public QFrame
{
    Q_OBJECT

public:
    explicit DrumPadSampleWidget(QWidget *parent = nullptr);
    ~DrumPadSampleWidget() override;

    quint8 padNr() const
    {
        return m_padNr;
    }

    void setPadNr(quint8 padNr);

    QWidget *channelControls() const
    {
        return m_channelControls;
    }

    void loadSettings(DrumMachineSettings &settings);

    void setFile(const QString &presetId, const drumpad_presets::File &file);

    int volume() const;
    void setVolume(int volume);

    std::optional<int> choke() const;

    void pressed();
    void released();

    void forceStop();

    int audioChoke() const
    {
        return m_audioChoke.load();
    }

    void triggerFromAudioThread()
    {
        m_player.restartFromAudioThread();
    }

    void stopFromAudioThread()
    {
        m_player.stopFromAudioThread();
    }

    void injectNetworkAccessManager(QNetworkAccessManager &networkAccessManager);
    void injectDecodingThread(QThread &thread);

    void writeSamples(frame_t *begin, frame_t *end);

    void midiReceived(const midi::MidiMessage &message);

    void unsendColor();
    void sendColor(bool force);

signals:
    void chokeTriggered(int choke);
    void startDecoding(QByteArray data, quint64 requestId);
    void cancelDecoding();
    void sendMidi(const midi::MidiMessage &midiMsg);

protected:
    void paintEvent(QPaintEvent *event) override;

private slots:
    void updateStatus();
    void requestFinished();
    void decodingFinished(const QAudioBuffer &buffer, GraphRenderer::WaveformPtr waveform, quint64 requestId);

private:
    void startRequest();

    const std::unique_ptr<Ui::DrumPadSampleWidget> m_ui;

    DrumMachineSettings *m_settings{};

    std::shared_ptr<QNetworkReply> m_reply;
    quint64 m_requestId{};
    bool m_decoding{};
    bool m_decodeFailed{};

    std::unique_ptr<AudioDecoder> m_decoder;

    std::atomic<int> m_audioChoke{0};
    AudioPlayer m_player;
    PeakLevels m_levels;
    QPointer<QWidget> m_channelControls;
    GraphRenderer::WaveformPtr m_waveform;

    QString m_presetId;
    std::optional<drumpad_presets::File> m_file;

    QNetworkAccessManager *m_networkAccessManager{};

    quint8 m_padNr{};

    bool m_sendColors{};

    QColor m_lastColor;
    quint8 m_lastMidiColor{};
};
