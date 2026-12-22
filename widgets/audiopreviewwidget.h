#pragma once
#include <QWidget>
#include <QPointer>
#include <QUrl>
#include <QTimer>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;
class QMediaPlayer;
class QLabel;
class QPushButton;
class QSlider;
class PreviewStream;

class AudioPreviewWidget : public QWidget
{
    Q_OBJECT
public:
    explicit AudioPreviewWidget(QWidget *parent = nullptr);
    ~AudioPreviewWidget() override;
    void injectNetworkAccessManager(QNetworkAccessManager &manager);
    void setSource(const QUrl &url, const QString &name = {});

    QUrl source() const
    {
        return m_source;
    }

public slots:
    void playPause();
    void stop();

protected:
    void hideEvent(QHideEvent *event) override;

private:
    void ensurePlayer();
    void startDownload();
    void tryStartStream();
    void cancelDownload();
    bool drainReply();
    void clearMedia();
    void updateControls();
    void loadCompletedFile(qint64 position);
    void applyPendingSeek();
    void fail(const QString &message);
    QPointer<QNetworkAccessManager> m_manager;
    QPointer<QNetworkReply> m_reply;
    QUrl m_source;
    std::unique_ptr<PreviewStream> m_stream;
    QMediaPlayer *m_player{};
    QLabel *m_title;
    QLabel *m_status;
    QPushButton *m_play;
    QPushButton *m_stop;
    QSlider *m_position;
    bool m_wantPlay{}, m_complete{}, m_streamStarted{}, m_streamFailed{}, m_changingMedia{};
    qint64 m_pendingSeek{-1};
    QTimer m_startDelay;
    bool m_loadingFile{};
};
