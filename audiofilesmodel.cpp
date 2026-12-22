#include "audiofilesmodel.h"
#include <QDir>
#include <QDateTime>
#include <QMimeData>
#include <QUrl>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

AudioFilesModel::AudioFilesModel(QObject *parent, TrackMetadataCache *cache) :
    QAbstractTableModel{parent},
    m_cache{cache ? cache : &TrackMetadataCache::instance()}
{
    connect(m_cache, &TrackMetadataCache::ready, this, [this](const TrackMetadata &tags)
            {
                const auto found = m_paths.constFind(tags.path);
                if (found == m_paths.cend() || !tags.matches(m_rows[*found].file))
                    return;
                m_rows[*found].tags = tags;
                m_rows[*found].tags.cover = {}; // The table needs text only; thumbnails live in the shared cache.
                emit dataChanged(index(*found, Title), index(*found, Bitrate));
            });
    connect(&m_filesWatcher, &QFileSystemWatcher::directoryChanged, this, [this]
            {
                setDirectory(m_directory);
            });
}

void AudioFilesModel::setDirectory(const QString &directory)
{
    m_directory = directory;
    const auto generation = ++m_generation;
    if (!m_filesWatcher.directories().isEmpty())
        m_filesWatcher.removePaths(m_filesWatcher.directories());
    if (!directory.isEmpty())
        m_filesWatcher.addPath(directory);
    beginResetModel();
    m_rows.clear();
    m_paths.clear();
    endResetModel();
    if (directory.isEmpty())
        return;
    auto *watcher = new QFutureWatcher<QFileInfoList>{this};
    connect(watcher, &QFutureWatcher<QFileInfoList>::finished, this, [this, watcher, generation]
            {
                const auto files = watcher->result();
                watcher->deleteLater();
                if (generation != m_generation)
                    return;
                beginResetModel();
                for (const auto &file : files)
                {
                    m_paths.insert(file.absoluteFilePath(), m_rows.size());
                    m_rows.push_back({file, {}});
                }
                endResetModel();
                for (const auto &row : m_rows)
                    if (TrackMetadataCache::isAudioFile(row.file))
                        m_cache->request(row.file);
            });
    watcher->setFuture(QtConcurrent::run([directory]
                                         {
                                             auto files = QDir(directory).entryInfoList(QDir::Files | QDir::Readable, QDir::Name);
                                             // Populate QFileInfo's stat cache on the worker as well.
                                             for (const auto &file : files)
                                             {
                                                 file.size();
                                                 file.lastModified();
                                             }
                                             return files;
                                         }));
}

QString AudioFilesModel::filePath(const QModelIndex &i) const
{
    return i.isValid() && i.row() < m_rows.size() ? m_rows[i.row()].file.absoluteFilePath() : QString{};
}

int AudioFilesModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int AudioFilesModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant AudioFilesModel::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() < 0 || i.row() >= m_rows.size())
        return {};
    const auto &row = m_rows[i.row()];
    const auto &t = row.tags;
    if (role == Qt::ToolTipRole)
        return row.file.absoluteFilePath();
    if (role != Qt::DisplayRole && role != Qt::EditRole)
        return {};
    switch (i.column())
    {
    case Name:
        return row.file.fileName();
    case Title:
        return t.title;
    case Artist:
        return t.artist;
    case Album:
        return t.album;
    case Date:
        return t.date;
    case Genre:
        return t.genre;
    case Bpm:
        return t.bpm > 0 ? QVariant(t.bpm) : QVariant{};
    case Key:
        return t.key;
    case Duration:
        if (role == Qt::EditRole)
            return t.duration;
        return t.duration > 0 ? QStringLiteral("%1:%2").arg(t.duration / 60000).arg(t.duration / 1000 % 60, 2, 10, QLatin1Char('0')) : QString{};
    case Bitrate:
        return t.bitrate > 0 ? QVariant(t.bitrate) : QVariant{};
    case Size:
        return role == Qt::EditRole ? QVariant(row.file.size()) : QVariant(QLocale().formattedDataSize(row.file.size()));
    case Type:
        return row.file.suffix().toUpper();
    case Modified:
        return role == Qt::EditRole ? QVariant(row.file.lastModified()) : QVariant(QLocale().toString(row.file.lastModified(), QLocale::ShortFormat));
    default:
        return {};
    }
}

QVariant AudioFilesModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    const QStringList names = {tr("Filename"), tr("Title"), tr("Artist"), tr("Album"), tr("Year / date"), tr("Genre"), tr("BPM"), tr("Key"), tr("Duration"), tr("kbps"), tr("Size"), tr("Type"), tr("Modified")};
    return names.value(section);
}

Qt::ItemFlags AudioFilesModel::flags(const QModelIndex &i) const
{
    if (!i.isValid())
        return Qt::NoItemFlags;
    auto flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    if (TrackMetadataCache::isAudioFile(m_rows[i.row()].file))
        flags |= Qt::ItemIsDragEnabled;
    return flags;
}

QStringList AudioFilesModel::mimeTypes() const
{
    return {"text/uri-list"};
}

QMimeData *AudioFilesModel::mimeData(const QModelIndexList &indexes) const
{
    auto *mime = new QMimeData;
    QList<QUrl> urls;
    QSet<int> rows;
    for (const auto &i : indexes)
    {
        if (!i.isValid() || rows.contains(i.row()) || !(flags(i) & Qt::ItemIsDragEnabled))
            continue;
        rows.insert(i.row());
        urls.append(QUrl::fromLocalFile(filePath(i)));
    }
    mime->setUrls(urls);
    return mime;
}
