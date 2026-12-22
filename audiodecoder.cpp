#include "audiodecoder.h"

#include <QAudioBuffer>
#include <QMetaType>
#include <QCoreApplication>
#include <QDebug>
#include <QThread>
#include <QBuffer>

#include "audioformat.h"

AudioDecoder::AudioDecoder(QObject *parent) :
    QObject{parent}
{
}

AudioDecoder::~AudioDecoder()
{
    cancel();
}

void AudioDecoder::createDecoder()
{
    // Each job gets a backend with its own connections, so queued signals from
    // a stopped pipeline cannot be attributed to its replacement.
    cancel();
    m_decoder = std::make_unique<QAudioDecoder>();
    connect(m_decoder.get(), qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), this, &AudioDecoder::error);
    connect(m_decoder.get(), &QAudioDecoder::finished, this, &AudioDecoder::finished);
    connect(m_decoder.get(), &QAudioDecoder::bufferReady, this, &AudioDecoder::bufferReady);
    connect(m_decoder.get(), &QAudioDecoder::durationChanged, this, &AudioDecoder::durationChanged);
    m_decoder->setAudioFormat(audioFormat());
}

void AudioDecoder::cancel()
{
    if (m_decoder)
        m_decoder->disconnect(this);
    m_decoder.reset(); // Backend releases its source before the source is freed.
    m_device.reset();
    m_bytearray.clear();
    m_lastProgressUpdate = {};
}

void AudioDecoder::destroy(std::unique_ptr<AudioDecoder> &decoder)
{
    if (!decoder)
        return;
    if (decoder->thread() == QThread::currentThread())
    {
        decoder.reset();
    }
    else
    {
        // The owner shuts down its widgets before stopping the decoder thread.
        Q_ASSERT(decoder->thread()->isRunning());
        QMetaObject::invokeMethod(decoder.get(), [&decoder]
                                  {
                                      decoder.reset();
                                  },
                                  Qt::BlockingQueuedConnection);
    }
}

void AudioDecoder::startDecodingFilename(const QString &filename)
{
    createDecoder();
    m_decoder->setSourceFilename(filename);
    m_decoder->start();
}

void AudioDecoder::startDecodingData(QByteArray data, quint64 requestId)
{
    createDecoder();
    m_requestId = requestId;
    // QByteArray is implicitly shared across the queued connection. The actual
    // QIODevice is created and consumed only on this decoder's thread.
    m_device = std::make_unique<QBuffer>();
    m_device->setData(data);
    m_device->open(QIODevice::ReadOnly);
    m_decoder->setSourceDevice(m_device.get());
    m_decoder->start();
}

void AudioDecoder::error(const QAudioDecoder::Error error)
{
    qDebug() << "error:" << error << m_decoder->errorString() << m_decoder->sourceFilename();
    if (m_device)
        emit dataDecodeFailed(m_requestId, m_decoder->errorString());
}

void AudioDecoder::finished()
{
    QAudioBuffer buffer{std::move(m_bytearray), audioFormat()};
    auto waveform = std::make_shared<GraphRenderer::Waveform>(buffer);
    if (m_device)
        emit dataDecoded(buffer, std::move(waveform), m_requestId);
    else
    {
        emit filenameDecoded(buffer, waveform, m_decoder->sourceFilename());
        emit decodingFinished(buffer, std::move(waveform));
    }
}

void AudioDecoder::bufferReady()
{
    const auto &format = m_decoder->audioFormat();
    const auto buffer = m_decoder->read();
    if (!buffer.isValid())
        return;

    Q_ASSERT(buffer.byteCount() == buffer.sampleCount() * (format.sampleSize() / 8));

    m_bytearray.append(buffer.constData<char>(), buffer.byteCount());

    const auto now = QDateTime::currentDateTime();
    if (m_lastProgressUpdate.isNull() || m_lastProgressUpdate.msecsTo(now) > 100)
    {
        emit progress(m_decoder->position(), m_decoder->duration());
        m_lastProgressUpdate = now;
    }
}

void AudioDecoder::durationChanged(const qint64 duration)
{
    if (duration == -1)
        return;

    const auto &format = m_decoder->audioFormat();
    const auto reserve = (format.sampleSize() / 8) * format.sampleRate() * format.channelCount() * (duration + 1000) / 1000;
    m_bytearray.reserve(reserve);
}

namespace
{
void registerMetaType()
{
    qRegisterMetaType<GraphRenderer::WaveformPtr>();
}
Q_COREAPP_STARTUP_FUNCTION(registerMetaType)
}
