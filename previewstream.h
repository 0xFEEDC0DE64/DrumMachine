#pragma once
#include <QIODevice>
#include <QTemporaryFile>

// Compressed download spool. Accessed on the GUI thread by QNAM and Qt's
// GStreamer QIODevice adapter; decoding/output happen in the media backend.
class PreviewStream : public QIODevice
{
public:
    explicit PreviewStream(QObject *parent = nullptr);

    bool isSequential() const override
    {
        return true;
    }

    bool atEnd() const override
    {
        return false;
    } // Empty while downloading is not EOF.

    qint64 bytesAvailable() const override;
    bool append(const QByteArray &bytes);
    bool finish();

    QString fileName() const
    {
        return m_file.fileName();
    }

protected:
    qint64 readData(char *data, qint64 size) override;

    qint64 writeData(const char *, qint64) override
    {
        return -1;
    }

private:
    QTemporaryFile m_file;
    qint64 m_written{}, m_read{};
};
