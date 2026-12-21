#pragma once

#include <memory>

#include <QObject>
#include <QAudioDecoder>
#include <QByteArray>
#include <QDateTime>

#include "graphrenderer.h"

class QAudioBuffer;
class QBuffer;

class AudioDecoder : public QObject
{
    Q_OBJECT

public:
    explicit AudioDecoder(QObject *parent = nullptr);
    ~AudioDecoder() override;
    static void destroy(std::unique_ptr<AudioDecoder> &decoder);

signals:
    void progress(int progress, int total);
    void dataDecodeFailed(quint64 requestId, const QString &message);
    void decodingFinished(const QAudioBuffer &buffer, GraphRenderer::WaveformPtr waveform);
    void filenameDecoded(const QAudioBuffer &buffer, GraphRenderer::WaveformPtr waveform, const QString &filename);
    void dataDecoded(const QAudioBuffer &buffer, GraphRenderer::WaveformPtr waveform, quint64 requestId);

public slots:
    void startDecodingFilename(const QString &filename);
    void startDecodingData(QByteArray data, quint64 requestId);
    void cancel();

private slots:
    void error(const QAudioDecoder::Error error);
    void finished();
    void bufferReady();
    void durationChanged(const qint64 duration);

private:
    void createDecoder();
    std::unique_ptr<QBuffer> m_device;
    std::unique_ptr<QAudioDecoder> m_decoder;
    quint64 m_requestId{};
    QByteArray m_bytearray;
    QDateTime m_lastProgressUpdate;
};
