#pragma once
#include <QAbstractTableModel>
#include <QFileSystemWatcher>
#include <QHash>
#include "trackmetadata.h"

 class AudioFilesModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column
    {
        Name,
        Title,
        Artist,
        Album,
        Date,
        Genre,
        Bpm,
        Key,
        Duration,
        Bitrate,
        Size,
        Type,
        Modified,
        ColumnCount
    };

    explicit AudioFilesModel(QObject *parent = nullptr, TrackMetadataCache *cache = nullptr);
    void setDirectory(const QString &directory);

    QString directory() const
    {
        return m_directory;
    }

    QString filePath(const QModelIndex &index) const;
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;

    Qt::DropActions supportedDragActions() const override
    {
        return Qt::CopyAction;
    }

private:
    struct Row
    {
        QFileInfo file;
        TrackMetadata tags;
    };

    QVector<Row> m_rows;
    QHash<QString, int> m_paths;
    QString m_directory;
    quint64 m_generation{};
    TrackMetadataCache *m_cache;
    QFileSystemWatcher m_filesWatcher;
};
