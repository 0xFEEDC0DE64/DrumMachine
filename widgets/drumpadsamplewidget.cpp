#include "drumpadsamplewidget.h"
#include "ui_drumpadsamplewidget.h"

#include <QAbstractEventDispatcher>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QNetworkAccessManager>
#include <QMetaEnum>
#include <QPainter>

#include "audioformat.h"
#include "peakmeter.h"
#include "audiodecoder.h"
#include "drummachinesettings.h"
#include "midicontainers.h"

namespace {
QString toString(QString value) { return value; }
QString toString(int value) { return QString::number(value); }
QString toString(bool value) { return value?"true":"false"; }
} // namespace

DrumPadSampleWidget::DrumPadSampleWidget(QWidget *parent) :
    QFrame{parent},
    m_ui{std::make_unique<Ui::DrumPadSampleWidget>()},
    m_player{this}
{
    m_ui->setupUi(this);
    auto *meter = new PeakMeter(m_levels, this, PeakMeter::Style::Compact);
    meter->setToolTip(tr("This sample’s output peaks before bank/master effects and volume.\nRed indicates peaks above ±1.0; clears after 2 seconds without clipping, or on click."));
    m_ui->verticalLayout->addWidget(meter);
    connect(&m_player, &AudioPlayer::bufferChanged, meter, &PeakMeter::reset);

    connect(m_ui->dialSpeed, &QAbstractSlider::valueChanged, &m_player, [&player=m_player](int value){ player.setSpeed(float(value)/100.f); });
    connect(m_ui->dialVolume, &QAbstractSlider::valueChanged, &m_player, [&player=m_player](int value){ player.setVolume(float(value)/100.f); });

    connect(&m_player, &AudioPlayer::playingChanged, this, &DrumPadSampleWidget::updateStatus);
    connect(&m_player, &AudioPlayer::positionChanged, this, [this](double) { update(); });

    connect(m_ui->pushButtonPlay, &QAbstractButton::pressed, this, &DrumPadSampleWidget::pressed);
    connect(m_ui->pushButtonPlay, &QAbstractButton::released, this, &DrumPadSampleWidget::released);

    updateStatus();
}

DrumPadSampleWidget::~DrumPadSampleWidget()
{
    AudioDecoder::destroy(m_decoder);
}

void DrumPadSampleWidget::loadSettings(DrumMachineSettings &settings)
{
    m_settings = &settings;

    m_ui->pushButtonPlay->setLearnSetting(m_settings->drumpadSample(m_padNr));

    connect(m_ui->pushButtonPlay, &MidiButton::learnSettingChanged, this, [this](const MidiLearnSetting &learnSetting){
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

    m_player.setBuffer({});
    m_waveform.reset();
    update();

    startRequest();

    const auto setupLabel = [&](const auto &value, QLabel *label){
        QString text;
        QFont font;
        QPalette pal;

        if (value)
            text = toString(*value);
        else
        {
            text = tr("(null)");
            font.setItalic(true);
            pal.setColor(label->foregroundRole(), Qt::gray);
        }

        label->setText(text);
        label->setFont(font);
        label->setPalette(pal);
    };

    setupLabel(file.stopOnRelease, m_ui->stopOnReleaseLabel);
    setupLabel(file.looped, m_ui->loopedLabel);
    setupLabel(file.choke, m_ui->chokeLabel);
}

int DrumPadSampleWidget::speed() const
{
    return m_ui->dialSpeed->value();
}

void DrumPadSampleWidget::setSpeed(int speed)
{
    m_ui->dialSpeed->setValue(speed);
}

int DrumPadSampleWidget::volume() const
{
    return m_ui->dialVolume->value();
}

void DrumPadSampleWidget::setVolume(int volume)
{
    m_ui->dialVolume->setValue(volume);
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
    QMetaObject::invokeMethod(QAbstractEventDispatcher::instance(&thread), [this](){
        m_decoder = std::make_unique<AudioDecoder>();
        connect(this, &DrumPadSampleWidget::startDecoding, m_decoder.get(), &AudioDecoder::startDecodingData);
        connect(m_decoder.get(), &AudioDecoder::dataDecoded, this, &DrumPadSampleWidget::decodingFinished);
        connect(this, &DrumPadSampleWidget::cancelDecoding, m_decoder.get(), &AudioDecoder::cancel);
    }, Qt::BlockingQueuedConnection);
    if (m_reply && m_reply->isFinished()) requestFinished();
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

    QPainter painter(this);
    const double progress = m_player.playing()
            ? m_player.position() / m_waveform->frameCount() : 0.;
    GraphRenderer::renderProgressBackground(painter, rect().adjusted(frameWidth(), frameWidth(),
                                            -frameWidth(), -frameWidth()), *m_waveform,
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

    emit sendMidi(midi::MidiMessage {
        .channel = m_ui->pushButtonPlay->learnSetting().channel,
        .cmd = m_ui->pushButtonPlay->learnSetting().cmd,
        .flag = true,
        .note = m_ui->pushButtonPlay->learnSetting().note,
        .velocity = color
    });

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
        emit sendMidi(midi::MidiMessage {
            .channel = m_ui->pushButtonPlay->learnSetting().channel,
            .cmd = m_ui->pushButtonPlay->learnSetting().cmd,
            .flag = true,
            .note = m_ui->pushButtonPlay->learnSetting().note,
            .velocity = newColor
        });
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
        80 : 0
#else
        180 : 80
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

    if (m_reply)
    {
        if (!m_reply->isFinished())
            m_ui->statusLabel->setText(tr("Downloading..."));
        else if (m_reply->error() != QNetworkReply::NoError)
            m_ui->statusLabel->setText(QMetaEnum::fromType<QNetworkReply::NetworkError>().valueToKey(m_reply->error()));
        else
        {
            if (!m_decoder)
                m_ui->statusLabel->setText(tr("Waiting for decoder thread..."));
            else
                m_ui->statusLabel->setText(tr("Decoding"));
        }
    }
    else
        m_ui->statusLabel->setText(m_player.playing() ? tr("Playing") : tr("Ready"));

    update();
}

void DrumPadSampleWidget::requestFinished()
{
    if (!m_reply || (sender() && sender() != m_reply.get())) return;
    if (m_decoder && m_reply->error() == QNetworkReply::NoError) {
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
    if (requestId != m_requestId) return;
    m_decoding = false;
    m_player.setBuffer(buffer);
    m_waveform = std::move(waveform);
    setSpeed(100);
    setVolume(100);
    updateStatus();
}

void DrumPadSampleWidget::startRequest()
{
    ++m_requestId;
    m_decoding = false;
    if (m_reply) {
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
            [](QNetworkReply *reply) { reply->deleteLater(); }};
        connect(m_reply.get(), &QNetworkReply::finished, this, &DrumPadSampleWidget::requestFinished);
    }

    updateStatus();
}
