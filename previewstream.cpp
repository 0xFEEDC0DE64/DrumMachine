#include "previewstream.h"
#include <algorithm>

PreviewStream::PreviewStream(QObject *parent) :
    QIODevice{parent}
{
    if (m_file.open())
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
}

qint64 PreviewStream::bytesAvailable() const
{
    return m_written - m_read + QIODevice::bytesAvailable();
}

bool PreviewStream::append(const QByteArray &bytes)
{
    if (!m_file.seek(m_written) || m_file.write(bytes) != bytes.size())
        return false;
    m_written += bytes.size();
    emit readyRead();
    return true;
}

bool PreviewStream::finish()
{
    return m_file.flush();
}

qint64 PreviewStream::readData(char *data, qint64 size)
{
    if (!m_file.seek(m_read))
        return -1;
    const auto count = m_file.read(data, std::min(size, m_written - m_read));
    if (count > 0)
        m_read += count;
    return count;
}
