#include "audiopreviewwidget.h"
#include "previewstream.h"
#include <QMediaPlayer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QSignalBlocker>
#include <QTimer>

namespace
{
QString timeText(qint64 milliseconds)
{
    const auto seconds = milliseconds / 1000;
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

QPointer<AudioPreviewWidget> activePreview;
}

AudioPreviewWidget::AudioPreviewWidget(QWidget *parent) :
    QWidget{parent}
{
    auto *layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    m_title = new QLabel{this};
    m_title->setObjectName("previewTitle");
    m_title->setTextFormat(Qt::PlainText);
    m_title->setWordWrap(true);
    layout->addWidget(m_title);
    auto *row = new QHBoxLayout;
    m_play = new QPushButton{tr("▶"), this};
    m_play->setObjectName("previewPlayPause");
    m_play->setFixedWidth(32);
    m_stop = new QPushButton{tr("◼"), this};
    m_stop->setObjectName("previewStop");
    m_stop->setFixedWidth(32);
    m_stop->setToolTip(tr("Stop and rewind"));
    m_position = new QSlider{Qt::Horizontal, this};
    m_position->setObjectName("previewPosition");
    m_position->setRange(0, 10000);
    m_position->setEnabled(false);
    m_position->setTracking(false);
    m_position->setAccessibleName(tr("Preview position"));
    row->addWidget(m_play);
    row->addWidget(m_stop);
    row->addWidget(m_position, 1);
    layout->addLayout(row);
    m_status = new QLabel{this};
    m_status->setObjectName("previewStatus");
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    connect(m_play, &QPushButton::clicked, this, &AudioPreviewWidget::playPause);
    connect(m_stop, &QPushButton::clicked, this, &AudioPreviewWidget::stop);
    connect(m_position, &QSlider::valueChanged, this, [this](int value)
            {
                if (m_player && m_complete && m_player->isSeekable())
                    m_player->setPosition(m_player->duration() * value / 10000);
            });
    m_startDelay.setSingleShot(true);
    m_startDelay.setInterval(500);
    connect(&m_startDelay, &QTimer::timeout, this, &AudioPreviewWidget::tryStartStream);
    updateControls();
}

AudioPreviewWidget::~AudioPreviewWidget()
{
    cancelDownload();
    // Detach the QIODevice before destroying the spool.
    delete m_player;
}

void AudioPreviewWidget::injectNetworkAccessManager(QNetworkAccessManager &manager)
{
    if (m_manager && m_manager != &manager)
    {
        stop();
        clearMedia();
    }
    m_manager = &manager;
    updateControls();
}

void AudioPreviewWidget::setSource(const QUrl &url, const QString &name)
{
    // Even identical URLs on different preset selections must stop auditioning.
    stop();
    if (url != m_source)
        clearMedia();
    m_source = url;
    m_title->setText(name);
    m_title->setVisible(!name.isEmpty());
    m_status->clear();
    updateControls();
}

void AudioPreviewWidget::ensurePlayer()
{
    if (m_player)
        return;
    m_player = new QMediaPlayer{this, QMediaPlayer::StreamPlayback};
    m_player->setObjectName("previewPlayer");
    m_player->setNotifyInterval(100);
    connect(m_player, &QMediaPlayer::positionChanged, this, [this]
            {
                updateControls();
            });
    connect(m_player, &QMediaPlayer::durationChanged, this, [this]
            {
                applyPendingSeek();
                updateControls();
            });
    connect(m_player, &QMediaPlayer::seekableChanged, this, [this]
            {
                applyPendingSeek();
                updateControls();
            });
    connect(m_player, &QMediaPlayer::stateChanged, this, [this]
            {
                updateControls();
            });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status)
            {
                if (m_changingMedia)
                    return;
                if (status == QMediaPlayer::EndOfMedia)
                    m_wantPlay = false;
                applyPendingSeek();
                updateControls();
            });
    connect(m_player, qOverload<QMediaPlayer::Error>(&QMediaPlayer::error), this, [this](QMediaPlayer::Error error)
            {
                if (error == QMediaPlayer::NoError || m_changingMedia)
                    return;
                if (m_reply)
                {
                    // Some containers need their index at the end. Retry from the full
                    // local file once downloaded, without making another HTTP request.
                    m_streamFailed = true;
                    m_changingMedia = true;
                    m_player->setMedia({});
                    m_changingMedia = false;
                    m_status->setText(tr("Downloading preview…"));
                }
                else
                {
                    m_wantPlay = false;
                    m_status->setText(tr("Preview unavailable (audio format or output device)."));
                    updateControls();
                }
            });
}

void AudioPreviewWidget::playPause()
{
    if (m_wantPlay)
    {
        m_wantPlay = false;
        if (m_player)
            m_player->pause();
        updateControls();
        return;
    }
    if (!m_manager || m_source.isEmpty())
        return;
    if (activePreview && activePreview != this)
        activePreview->stop();
    activePreview = this;
    ensurePlayer();
    if (!m_player->isAvailable())
    {
        fail(tr("Audio playback backend unavailable."));
        return;
    }
    m_wantPlay = true;
    m_status->clear();
    if (m_complete)
    {
        if (m_player->media().isNull() || m_player->error() != QMediaPlayer::NoError)
            loadCompletedFile(0);
        else if (!m_loadingFile)
            m_player->play();
    }
    else if (m_reply)
    {
        if (m_streamStarted && !m_streamFailed)
            m_player->play();
        else if (!m_startDelay.isActive())
            tryStartStream();
    }
    else
        startDownload();
    updateControls();
}

void AudioPreviewWidget::stop()
{
    m_wantPlay = false;
    m_pendingSeek = -1;
    m_loadingFile = false;
    if (m_player)
    {
        m_player->stop();
        m_player->setPosition(0);
    }
    if (!m_complete)
        clearMedia(); // Stop also cancels a download still in flight.
    {
        const QSignalBlocker blocker{m_position};
        m_position->setValue(0);
    }
    m_status->clear();
    updateControls();
}

void AudioPreviewWidget::hideEvent(QHideEvent *event)
{
    stop();
    QWidget::hideEvent(event);
}

void AudioPreviewWidget::cancelDownload()
{
    m_startDelay.stop();
    if (!m_reply)
        return;
    auto *reply = m_reply.data();
    m_reply.clear();
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
}

void AudioPreviewWidget::clearMedia()
{
    cancelDownload();
    m_changingMedia = true;
    if (m_player)
        m_player->setMedia({});
    m_changingMedia = false;
    m_stream.reset();
    m_complete = m_streamStarted = m_streamFailed = false;
    m_pendingSeek = -1;
    m_loadingFile = false;
}

void AudioPreviewWidget::fail(const QString &message)
{
    m_wantPlay = false;
    clearMedia();
    m_status->setText(message);
    updateControls();
}

void AudioPreviewWidget::startDownload()
{
    if (!m_source.isValid() || (m_source.scheme() != "https" && m_source.scheme() != "http"))
    {
        fail(tr("Invalid audio preview address."));
        return;
    }
    m_stream = std::make_unique<PreviewStream>();
    if (!m_stream->isOpen())
    {
        fail(tr("Cannot create audio preview temporary file."));
        return;
    }
    QNetworkRequest request{m_source};
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, true);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(30000);
    m_startDelay.start();
    m_reply = m_manager->get(request);
    m_reply->setReadBufferSize(256 * 1024);
    connect(m_reply, &QNetworkReply::readyRead, this, [this]
            {
                if (!drainReply())
                    return;
                if (!m_startDelay.isActive())
                    tryStartStream();
            });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total)
            {
                if (!m_reply)
                    return;
                m_status->setText(total > 0 ? tr("Downloading %1% — %2").arg(received * 100 / total).arg(m_wantPlay ? tr("playing when ready") : tr("paused")) : tr("Buffering preview…"));
            });
    connect(m_reply, &QNetworkReply::finished, this, [this]
            {
                if (!m_reply)
                    return;
                if (m_reply->error() != QNetworkReply::NoError)
                {
                    fail(tr("Preview download failed. Press play to retry."));
                    return;
                }
                if (!drainReply())
                    return;
                m_startDelay.stop();
                m_reply->deleteLater();
                m_reply.clear();
                if (!m_stream->finish())
                {
                    fail(tr("Cannot save audio preview."));
                    return;
                }
                m_complete = true;
                // The sequential backend cannot seek or signal EOF reliably. Reopen the
                // completed compressed file and continue at the current playback time.
                const qint64 position = m_streamFailed ? 0 : m_player->position();
                loadCompletedFile(position);
            });
    m_status->setText(tr("Loading preview…"));
}

void AudioPreviewWidget::tryStartStream()
{
    // Fast previews finish within this grace period and need only one decoder.
    if (!m_reply || m_reply->isFinished() || m_streamStarted || !m_wantPlay || m_reply->attribute(QNetworkRequest::SourceIsFromCacheAttribute).toBool() || m_stream->bytesAvailable() < 64 * 1024)
        return;
    m_streamStarted = true;
    m_player->setMedia(QMediaContent(m_source), m_stream.get());
    if (!m_streamFailed)
        m_player->play();
}

bool AudioPreviewWidget::drainReply()
{
    while (m_reply && m_reply->bytesAvailable() > 0)
    {
        const auto bytes = m_reply->read(64 * 1024);
        if (bytes.isEmpty())
            break;
        if (!m_stream->append(bytes))
        {
            fail(tr("Cannot save audio preview."));
            return false;
        }
    }
    return bool(m_reply);
}

void AudioPreviewWidget::loadCompletedFile(qint64 position)
{
    m_pendingSeek = position;
    m_loadingFile = true;
    m_changingMedia = true;
    m_player->pause();
    m_player->setMedia(QMediaContent(QUrl::fromLocalFile(m_stream->fileName())));
    // Preroll silently. Starting play here used to replay the beginning while
    // seekability and duration were still being discovered asynchronously.
    m_player->pause();
    m_changingMedia = false;
    applyPendingSeek();
    updateControls();
}

void AudioPreviewWidget::applyPendingSeek()
{
    if (m_changingMedia || !m_loadingFile || m_pendingSeek < 0)
        return;
    const auto status = m_player->mediaStatus();
    if (status != QMediaPlayer::LoadedMedia && status != QMediaPlayer::BufferedMedia)
        return;
    if (m_pendingSeek > 0 && !m_player->isSeekable())
        return;
    const auto position = m_pendingSeek;
    m_pendingSeek = -1;
    m_loadingFile = false;
    m_player->setPosition(position);
    if (m_wantPlay)
        m_player->play();
}

void AudioPreviewWidget::updateControls()
{
    const bool valid = !m_source.isEmpty() && m_manager;
    m_play->setEnabled(valid);
    m_play->setText(m_wantPlay ? tr("▮▮") : tr("▶"));
    m_play->setToolTip(m_wantPlay ? tr("Pause preview") : tr("Play preview"));
    m_stop->setEnabled(m_reply || m_complete || m_wantPlay);
    const qint64 duration = m_player ? m_player->duration() : 0;
    const qint64 position = m_player ? m_player->position() : 0;
    m_position->setEnabled(m_complete && duration > 0 && m_player->isSeekable());
    m_position->setToolTip(m_complete ? tr("Preview position") : tr("Seeking becomes available after the download completes"));
    if (!m_position->isSliderDown())
    {
        const QSignalBlocker blocker{m_position};
        m_position->setValue(duration > 0 ? int(position * 10000 / duration) : 0);
    }
    if (m_complete && m_player->error() == QMediaPlayer::NoError)
        m_status->setText(timeText(position) + " / " + timeText(duration));
}
