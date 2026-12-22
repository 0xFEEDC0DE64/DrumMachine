#include "trackheaderwidget.h"
#include <QPainter>
#include <QFileInfo>

TrackHeaderWidget::TrackHeaderWidget(QWidget *parent) :
    QWidget{parent}
{
    setMinimumHeight(68);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setTrack({});
}

void TrackHeaderWidget::setTrack(const QString &filename, const TrackMetadata &m)
{
    m_cover = m.cover;
    m_lines.clear();
    m_lines.append(!m.title.isEmpty() ? m.title : (filename.isEmpty() ? tr("Drop an audio file here") : QFileInfo(filename).fileName()));
    const bool tagged = !m.title.isEmpty() || !m.artist.isEmpty() || !m.album.isEmpty() || !m.date.isEmpty() || !m.genre.isEmpty();
    if (tagged)
    {
        QStringList credits;
        if (!m.artist.isEmpty())
            credits << m.artist;
        if (!m.album.isEmpty())
            credits << m.album;
        if (!credits.isEmpty())
            m_lines.append(credits.join(" — "));
        QStringList details;
        if (!m.date.isEmpty())
            details << m.date;
        if (!m.genre.isEmpty())
            details << m.genre;
        if (m.bpm > 0)
            details << tr("%1 BPM").arg(m.bpm);
        if (!m.key.isEmpty())
            details << m.key;
        if (m.duration > 0)
            details << QStringLiteral("%1:%2").arg(m.duration / 60000).arg(m.duration / 1000 % 60, 2, 10, QLatin1Char('0'));
        if (m.bitrate > 0)
            details << tr("%1 kbps").arg(m.bitrate);
        if (!details.isEmpty())
            m_lines.append(details.join(" · "));
    }
    setToolTip(m_lines.join('\n') + (filename.isEmpty() ? QString{} : '\n' + filename));
    setAccessibleName(m_lines.join(". "));
    update();
}

void TrackHeaderWidget::paintEvent(QPaintEvent *)
{
    QPainter painter{this};
    const QRect cover{0, 2, 64, 64};
    painter.fillRect(cover, palette().alternateBase());
    if (m_cover.isNull())
    {
        painter.setPen(palette().color(QPalette::Mid));
        QFont icon = font();
        icon.setPixelSize(32);
        painter.setFont(icon);
        painter.drawText(cover, Qt::AlignCenter, QStringLiteral("♫"));
    }
    else
    {
        const auto size = m_cover.size().scaled(cover.size(), Qt::KeepAspectRatio);
        const QRect target{cover.center() - QPoint(size.width() / 2, size.height() / 2), size};
        painter.drawImage(target, m_cover);
    }
    QFont titleFont = font();
    titleFont.setBold(true);
    int y = m_lines.size() == 1 ? 24 : 2;
    for (int i = 0; i < m_lines.size(); ++i)
    {
        painter.setFont(i == 0 ? titleFont : font());
        painter.setPen(palette().color(i == 0 ? QPalette::WindowText : QPalette::Text));
        const int available = qMax(0, width() - 76);
        painter.drawText(QRect(76, y, available, 21), Qt::AlignVCenter | Qt::AlignLeft,
                         painter.fontMetrics().elidedText(m_lines[i], Qt::ElideRight, available));
        y += 21;
    }
}
