#pragma once

#include <QObject>
#include <QFileInfo>
#include <QImage>
#include <QCache>
#include <QFutureWatcher>
#include <QQueue>
#include <QSet>
#include <QThreadPool>

struct TrackMetadata
{
    QString path, title, artist, album, date, genre, key;
    qint64 size{}, modified{};
    int duration{}, bitrate{}, sampleRate{}, track{};
    double bpm{};
    QImage cover;
    bool matches(const QFileInfo &file) const;
};
Q_DECLARE_METATYPE(TrackMetadata)

// GUI-owned service; tag parsing, thumbnail decoding and SQLite run on one worker.
class TrackMetadataCache : public QObject
{
    Q_OBJECT
public:
    explicit TrackMetadataCache(QString databasePath, QObject *parent = nullptr);
    ~TrackMetadataCache() override;
    static TrackMetadataCache &instance();
    void request(const QFileInfo &file, bool priority = false);
    static bool isAudioFile(const QFileInfo &file);
signals:
    void ready(const TrackMetadata &metadata);

private:
    void startNext();
    bool m_busy{};
    QString m_databasePath;
    QThreadPool m_pool;
    QFutureWatcher<TrackMetadata> m_watcher;
    QQueue<QFileInfo> m_pending;
    QSet<QString> m_requested;
    QCache<QString, TrackMetadata> m_cache{512};
};
