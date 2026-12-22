#include "drumpadsamplewidget.h"
#include "ui_drumpadsamplewidget.h"

#include <QAbstractEventDispatcher>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QNetworkAccessManager>
#include <QMetaEnum>
#include <QPainter>
#include <QDial>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <algorithm>

#include "audioformat.h"
#include "peakmeter.h"
#include "audiodecoder.h"
#include "drummachinesettings.h"
#include "midicontainers.h"

DrumPadSampleWidget::DrumPadSampleWidget(QWidget *parent) :
    QFrame{parent},
    m_ui{std::make_unique<Ui::DrumPadSampleWidget>()},
    m_player{this}
{
    m_ui->setupUi(this);
    m_channelControls = new QWidget{this};
    m_channelControls->hide();
    auto *controls = new QHBoxLayout{m_channelControls};
    controls->setContentsMargins(1, 0, 1, 0);
    controls->setSpacing(2);
    const auto makeDial = [&](const char *name, const QString &description, int minimum, int maximum, int value)
    {
        auto *dial = new QDial{m_channelControls};
        dial->setObjectName(QString::fromLatin1(name));
        dial->setAccessibleName(description);
        dial->setToolTip(description);
        dial->setRange(minimum, maximum);
        dial->setValue(value);
        dial->setFixedSize(24, 24);
        controls->addWidget(dial);
        return dial;
    };
    auto *volume = makeDial("dialVolume", tr("Volume: 0–100%"), 0, 100, 100);
    auto *pan = makeDial("dialPan", tr("Pan / stereo balance: left — center — right"), -100, 100, 0);
    auto *speed = makeDial("dialSpeed", tr("Speed / pitch: 80–120%, default 100%"), 80, 120, 100);
    connect(volume, &QDial::valueChanged, &m_player, [this](int value)
            {
                m_player.setVolume(value / 100.f);
            });
    connect(pan, &QDial::valueChanged, &m_player, [this](int value)
            {
                m_player.setPan(value / 100.f);
            });
    connect(speed, &QDial::valueChanged, &m_player, [this](int value)
            {
                m_player.setSpeed(value / 100.f);
            });
    connect(&m_player, &AudioPlayer::volumeChanged, volume, [volume](float value)
            {
                QSignalBlocker block{volume};
                volume->setValue(qRound(value * 100));
            });
    connect(&m_player, &AudioPlayer::panChanged, pan, [pan](float value)
            {
                QSignalBlocker block{pan};
                pan->setValue(qRound(value * 100));
            });
    connect(&m_player, &AudioPlayer::speedChanged, speed, [speed](float value)
            {
                QSignalBlocker block{speed};
                speed->setValue(qRound(value * 100));
            });
    auto *meter = new PeakMeter{m_levels, m_channelControls, PeakMeter::Style::Compact};
    meter->setFixedWidth(38);
    meter->setToolTip(tr("Sample peaks after volume and pan, before bank/master effects."));
    controls->addWidget(meter);
    connect(&m_player, &AudioPlayer::bufferChanged, meter, &PeakMeter::reset);

    connect(&m_player, &AudioPlayer::playingChanged, this, &DrumPadSampleWidget::updateStatus);
    connect(&m_player, &AudioPlayer::positionChanged, this, [this](double)
            {
                update();
            });

    connect(m_ui->pushButtonPlay, &QAbstractButton::pressed, this, &DrumPadSampleWidget::pressed);
    connect(m_ui->pushButtonPlay, &QAbstractButton::released, this, &DrumPadSampleWidget::released);

    updateStatus();
}

DrumPadSampleWidget::~DrumPadSampleWidget()
{
    delete m_channelControls.data();
    AudioDecoder::destroy(m_decoder);
}

void DrumPadSampleWidget::setPadNr(quint8 padNr)
{
    m_padNr = padNr;
    m_channelControls->setObjectName(QStringLiteral("sampleChannel%1").arg(padNr + 1));
}

void DrumPadSampleWidget::loadSettings(DrumMachineSettings &settings)
{
    m_settings = &settings;

    m_ui->pushButtonPlay->setLearnSetting(m_settings->drumpadSample(m_padNr));

    connect(m_ui->pushButtonPlay, &MidiButton::learnSettingChanged, this, [this](const MidiLearnSetting &learnSetting)
            {
                Q_ASSERT(m_settings);
                if (m_settings)
                    m_settings->setDrumpadSample(m_padNr, learnSetting);
                else
                    qWarning() << "no settings available";
            });
}

void DrumPadSampleWidget::setFile(const QString &presetId, const drumpad_presets::File &file)
{
    m_presetId = presetId;
    m_file = file;
    m_audioChoke.store(file.choke.value_or(0));

    m_player.setBuffer({});
    m_waveform.reset();
    update();

    startRequest();
}

int DrumPadSampleWidget::volume() const
{
    return qRound(m_player.volume() * 100);
}

void DrumPadSampleWidget::setVolume(int volume)
{
    m_player.setVolume(std::clamp(volume, 0, 100) / 100.f);
}

std::optional<int> DrumPadSampleWidget::choke() const
{
    if (!m_file)
        return {};
    return m_file->choke;
}

void DrumPadSampleWidget::pressed()
{
    m_player.restart();

    if (m_file && m_file->choke && *m_file->choke)
        emit chokeTriggered(*m_file->choke);
}

void DrumPadSampleWidget::released()
{
}

void DrumPadSampleWidget::forceStop()
{
    m_player.setPlaying(false);
}

void DrumPadSampleWidget::injectNetworkAccessManager(QNetworkAccessManager &networkAccessManager)
{
    m_networkAccessManager = &networkAccessManager;
    if (m_file)
        startRequest();
}

void DrumPadSampleWidget::injectDecodingThread(QThread &thread)
{
    QMetaObject::invokeMethod(QAbstractEventDispatcher::instance(&thread), [this]()
                              {
                                  m_decoder = std::make_unique<AudioDecoder>();
                                  connect(this, &DrumPadSampleWidget::startDecoding, m_decoder.get(), &AudioDecoder::startDecodingData);
                                  connect(m_decoder.get(), &AudioDecoder::dataDecoded, this, &DrumPadSampleWidget::decodingFinished);
                                  connect(m_decoder.get(), &AudioDecoder::dataDecodeFailed, this, [this](quint64 id, const QString &message)
                                          {
                                              if (id != m_requestId)
                                                  return;
                                              m_decoding = false;
                                              m_decodeFailed = true;
                                              updateStatus();
                                              m_ui->statusLabel->setToolTip(message);
                                          });
                                  connect(this, &DrumPadSampleWidget::cancelDecoding, m_decoder.get(), &AudioDecoder::cancel);
                              },
                              Qt::BlockingQueuedConnection);
    if (m_reply && m_reply->isFinished())
        requestFinished();
}

void DrumPadSampleWidget::writeSamples(frame_t *begin, frame_t *end)
{
    m_player.writeSamples(begin, end, &m_levels);
}

void DrumPadSampleWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    if (!m_waveform || m_waveform->frameCount() == 0)
        return;

    QPainter painter{this};
    const double progress = m_player.playing()
                                ? m_player.position() / m_waveform->frameCount()
                                : 0.;
    GraphRenderer::renderProgressBackground(painter, rect().adjusted(frameWidth(), frameWidth(), -frameWidth(), -frameWidth()), *m_waveform,
                                            progress, palette().color(QPalette::WindowText));
}

void DrumPadSampleWidget::midiReceived(const midi::MidiMessage &message)
{
    m_ui->pushButtonPlay->midiReceived(message);
}

void DrumPadSampleWidget::unsendColor()
{
    m_sendColors = false;

    const quint8 color = m_settings ? m_settings->colorOff() : quint8{0};

    emit sendMidi(midi::MidiMessage{
        .channel = m_ui->pushButtonPlay->learnSetting().channel,
        .cmd = m_ui->pushButtonPlay->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonPlay->learnSetting().note,
        .velocity = color});

    m_lastMidiColor = color;
}

void DrumPadSampleWidget::sendColor(bool force)
{
    m_sendColors = true;

    uint8_t newColor;

    if (m_file && m_file->color && m_player.buffer().isValid())
    {
        const auto &color = *m_file->color;
        if (color == "purple")
            newColor = m_player.playing() ? 56 : 59;
        else if (color == "red")
            newColor = m_player.playing() ? 4 : 7;
        else if (color == "yellow")
            newColor = m_player.playing() ? 12 : 15;
        else if (color == "green")
            newColor = m_player.playing() ? 20 : 23;
        else if (color == "blue")
            newColor = m_player.playing() ? 44 : 47;
        else
            newColor = m_player.playing() ? 127 : 1;
    }
    else
    {
        newColor = 0;
    }

    if (force || newColor != m_lastMidiColor)
    {
        emit sendMidi(midi::MidiMessage{
            .channel = m_ui->pushButtonPlay->learnSetting().channel,
            .cmd = m_ui->pushButtonPlay->learnSetting().cmd,
            .flag = true,
            .note = m_ui->pushButtonPlay->learnSetting().note,
            .velocity = newColor});
        m_lastMidiColor = newColor;
    }
}

void DrumPadSampleWidget::updateStatus()
{
    QColor newColor;
    if (m_file && m_file->color && m_player.buffer().isValid())
    {
        const auto bright = m_player.playing() ? 255 : 155;
        const auto dark = m_player.playing() ?
#if !defined(Q_OS_WIN)
                                             80
                                             : 0
#else
                                             180
                                             : 80
#endif
            ;

        const auto &color = *m_file->color;
        if (color == "purple")
            newColor = QColor{bright, dark, bright};
        else if (color == "red")
            newColor = QColor{bright, dark, dark};
        else if (color == "yellow")
            newColor = QColor{bright, bright, dark};
        else if (color == "green")
            newColor = QColor{dark, bright, dark};
        else if (color == "blue")
            newColor = QColor{dark, dark, bright};
        else
        {
            qWarning() << "unknown color:" << color;
            newColor = QColor{dark, dark, dark};
        }
    }

    if (newColor.isValid() && (!m_lastColor.isValid() || newColor != m_lastColor))
    {
        QPalette pal;
        pal.setColor(QPalette::Window, newColor);
        m_lastColor = newColor;
        setPalette(pal);
    }

    if (m_sendColors)
        sendColor(false);

    m_ui->statusLabel->setVisible(bool(m_reply) || m_decoding || m_decodeFailed);
    if (m_reply)
    {
        if (!m_reply->isFinished())
            m_ui->statusLabel->setText(tr("Downloading..."));
        else if (m_reply->error() != QNetworkReply::NoError)
        {
            m_ui->statusLabel->setText(tr("Download failed"));
            m_ui->statusLabel->setToolTip(m_reply->errorString());
        }
        else
        {
            if (!m_decoder)
                m_ui->statusLabel->setText(tr("Waiting…"));
            else
                m_ui->statusLabel->setText(tr("Decoding"));
        }
    }
    else if (m_decoding)
        m_ui->statusLabel->setText(tr("Decoding…"));
    else if (m_decodeFailed)
        m_ui->statusLabel->setText(tr("Decoding failed"));

    update();
}

void DrumPadSampleWidget::requestFinished()
{
    if (!m_reply || (sender() && sender() != m_reply.get()))
        return;
    if (m_decoder && m_reply->error() == QNetworkReply::NoError)
    {
        const auto data = m_reply->readAll();
        m_reply->disconnect(this);
        m_reply.reset();
        m_decoding = true;
        emit startDecoding(data, m_requestId);
    }
    updateStatus();
}

void DrumPadSampleWidget::decodingFinished(const QAudioBuffer &buffer, GraphRenderer::WaveformPtr waveform, quint64 requestId)
{
    if (requestId != m_requestId)
        return;
    m_decoding = false;
    m_decodeFailed = !buffer.isValid();
    m_player.setBuffer(buffer);
    m_waveform = std::move(waveform);
    setVolume(100);
    m_player.setPan(0.f);
    m_player.setSpeed(1.f);
    updateStatus();
}

void DrumPadSampleWidget::startRequest()
{
    ++m_requestId;
    m_decodeFailed = false;
    m_ui->statusLabel->setToolTip({});
    m_decoding = false;
    if (m_reply)
    {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply.reset();
    }
    emit cancelDecoding();
    if (m_networkAccessManager && m_file->filename)
    {
        QNetworkRequest request{QUrl{QString{"https://brunner.ninja/komposthaufen/dpm/presets/extracted/%0/%1"}.arg(m_presetId, *m_file->filename)}};
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
        request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, true);
        m_reply = std::shared_ptr<QNetworkReply>{m_networkAccessManager->get(request),
                                                 [](QNetworkReply *reply)
                                                 {
                                                     reply->deleteLater();
                                                 }};
        connect(m_reply.get(), &QNetworkReply::finished, this, &DrumPadSampleWidget::requestFinished);
    }

    updateStatus();
}
