#include "trackmetadata.h"

#include <QCoreApplication>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QBuffer>
#include <QImageReader>
#include <QJsonObject>
#include <QJsonDocument>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>
#include <taglib/fileref.h>
#include <taglib/tpropertymap.h>
#include <taglib/tvariant.h>
#include <taglib/audioproperties.h>

namespace
{
QString fingerprint(const QFileInfo &f)
{
    return f.absoluteFilePath() + QLatin1Char('\n') + QString::number(f.size()) + QLatin1Char('\n') + QString::number(f.lastModified().toMSecsSinceEpoch());
}

QString string(const TagLib::String &s)
{
    return QString::fromUtf8(s.toCString(true));
}

TrackMetadata readTags(const QFileInfo &info)
{
    TrackMetadata m;
    m.path = info.absoluteFilePath();
    m.size = info.size();
    m.modified = info.lastModified().toMSecsSinceEpoch();
    TagLib::FileRef file{QFile::encodeName(m.path).constData(), true, TagLib::AudioProperties::Fast};
    if (file.isNull())
        return m;
    const auto properties = file.properties();
    const auto tag = [&](const char *key)
    {
        return properties.contains(key) ? string(properties[key].toString()) : QString{};
    };
    m.title = tag("TITLE");
    m.artist = tag("ARTIST");
    m.album = tag("ALBUM");
    m.date = tag("DATE");
    m.genre = tag("GENRE");
    m.key = tag("INITIALKEY");
    m.bpm = tag("BPM").toDouble();
    m.track = tag("TRACKNUMBER").section('/', 0, 0).toInt();
    if (auto *audio = file.audioProperties())
    {
        m.duration = audio->lengthInMilliseconds();
        m.bitrate = audio->bitrate();
        m.sampleRate = audio->sampleRate();
    }
    const auto pictures = file.complexProperties("PICTURE");
    for (const auto &picture : pictures)
    {
        if (!m.cover.isNull() && string(picture["pictureType"].toString()) != "Front Cover")
            continue;
        const auto bytes = picture["data"].toByteVector();
        if (bytes.size() > 16 * 1024 * 1024)
            continue;
        QBuffer source;
        source.setData(QByteArray(bytes.data(), int(bytes.size())));
        source.open(QIODevice::ReadOnly);
        QImageReader reader{&source};
        reader.setAutoTransform(true);
        const auto size = reader.size();
        if (!size.isValid() || qint64(size.width()) * size.height() > 40000000)
            continue;
        reader.setScaledSize(size.scaled(160, 160, Qt::KeepAspectRatio));
        const auto image = reader.read();
        if (!image.isNull())
            m.cover = image.scaled(160, 160, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (!m.cover.isNull() && string(picture["pictureType"].toString()) == "Front Cover")
            break;
    }
    return m;
}

TrackMetadata cachedRead(const QFileInfo &info, const QString &path)
{
    const QString connection = QUuid::createUuid().toString();
    TrackMetadata m;
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(path);
        const bool available = db.open();
        QSqlQuery query{db};
        bool hit = false;
        if (available && query.exec("CREATE TABLE IF NOT EXISTS tracks (path TEXT PRIMARY KEY, size INTEGER, modified INTEGER, tags BLOB, cover BLOB)"))
        {
            query.prepare("SELECT tags, cover FROM tracks WHERE path=? AND size=? AND modified=?");
            query.addBindValue(info.absoluteFilePath());
            query.addBindValue(info.size());
            query.addBindValue(info.lastModified().toMSecsSinceEpoch());
            if (query.exec() && query.next())
            {
                const auto doc = QJsonDocument::fromJson(query.value(0).toByteArray());
                if (doc.isObject())
                {
                    const auto o = doc.object();
                    m.path = info.absoluteFilePath();
                    m.size = info.size();
                    m.modified = info.lastModified().toMSecsSinceEpoch();
                    m.title = o["title"].toString();
                    m.artist = o["artist"].toString();
                    m.album = o["album"].toString();
                    m.date = o["date"].toString();
                    m.genre = o["genre"].toString();
                    m.key = o["key"].toString();
                    m.duration = o["duration"].toInt();
                    m.bitrate = o["bitrate"].toInt();
                    m.sampleRate = o["sampleRate"].toInt();
                    m.track = o["track"].toInt();
                    m.bpm = o["bpm"].toDouble();
                    m.cover.loadFromData(query.value(1).toByteArray());
                    hit = true;
                }
            }
        }
        if (!hit)
        {
            m = readTags(info);
            // Do not store a result if the file changed during parsing.
            if (available && m.matches(QFileInfo(m.path)))
            {
                const QJsonObject o{{"title", m.title}, {"artist", m.artist}, {"album", m.album}, {"date", m.date}, {"genre", m.genre}, {"key", m.key}, {"duration", m.duration}, {"bitrate", m.bitrate}, {"sampleRate", m.sampleRate}, {"track", m.track}, {"bpm", m.bpm}};
                QByteArray cover;
                QBuffer buffer{&cover};
                buffer.open(QIODevice::WriteOnly);
                if (!m.cover.isNull())
                    m.cover.save(&buffer, "PNG");
                query.prepare("INSERT OR REPLACE INTO tracks VALUES (?, ?, ?, ?, ?)");
                query.addBindValue(m.path);
                query.addBindValue(m.size);
                query.addBindValue(m.modified);
                query.addBindValue(QJsonDocument(o).toJson(QJsonDocument::Compact));
                query.addBindValue(cover);
                query.exec();
            }
        }
    }
    QSqlDatabase::removeDatabase(connection);
    return m;
}
}

bool TrackMetadata::matches(const QFileInfo &f) const
{
    return path == f.absoluteFilePath() && size == f.size() && modified == f.lastModified().toMSecsSinceEpoch();
}

TrackMetadataCache::TrackMetadataCache(QString path, QObject *parent) :
    QObject{parent},
    m_databasePath{std::move(path)}
{
    QDir().mkpath(QFileInfo(m_databasePath).absolutePath());
    m_pool.setMaxThreadCount(1);
    connect(&m_watcher, &QFutureWatcher<TrackMetadata>::finished, this, [this]
            {
                const auto result = m_watcher.result();
                // Use the original fingerprint even if the file has since changed.
                const auto key = result.path + '\n' + QString::number(result.size) + '\n' + QString::number(result.modified);
                m_requested.remove(key);
                m_cache.insert(key, new TrackMetadata{result});
                emit ready(result);
                m_busy = false;
                startNext();
            });
}

TrackMetadataCache::~TrackMetadataCache()
{
    m_pool.waitForDone();
}

TrackMetadataCache &TrackMetadataCache::instance()
{
    static auto *cache = new TrackMetadataCache{QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/dj-metadata-v1.sqlite", qApp};
    return *cache;
}

bool TrackMetadataCache::isAudioFile(const QFileInfo &file)
{
    static const QStringList extensions = {"mp3", "flac", "ogg", "opus", "wav", "wave", "aif", "aiff", "m4a", "mp4", "aac", "wma", "ape", "wv", "mpc", "oga"};
    return file.isFile() && extensions.contains(file.suffix().toLower());
}

void TrackMetadataCache::request(const QFileInfo &file, bool priority)
{
    const auto key = fingerprint(file);
    if (auto *cached = m_cache.object(key))
    {
        const auto result = *cached;
        QMetaObject::invokeMethod(this, [this, result]
                                  {
                                      emit ready(result);
                                  },
                                  Qt::QueuedConnection);
        return;
    }
    if (m_requested.contains(key))
    {
        if (priority)
        {
            for (int i = 0; i < m_pending.size(); ++i)
                if (fingerprint(m_pending[i]) == key)
                {
                    m_pending.prepend(m_pending.takeAt(i));
                    break;
                }
        }
        return;
    }
    m_requested.insert(key);
    if (priority)
        m_pending.prepend(file);
    else
        m_pending.enqueue(file);
    startNext();
}

void TrackMetadataCache::startNext()
{
    if (m_busy || m_pending.isEmpty())
        return;
    m_busy = true;
    const auto file = m_pending.dequeue();
    const auto path = m_databasePath;
    m_watcher.setFuture(QtConcurrent::run(&m_pool, [file, path]
                                          {
                                              return cachedRead(file, path);
                                          }));
}
