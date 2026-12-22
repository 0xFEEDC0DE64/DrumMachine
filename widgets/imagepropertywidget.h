#pragma once

#include <QWidget>
#include <QPixmap>
#include <QPointer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

// Read-only image property, using the application's network manager and cache.
class ImagePropertyWidget : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource)
public:
    explicit ImagePropertyWidget(QWidget *parent = nullptr);
    ~ImagePropertyWidget() override;
    void injectNetworkAccessManager(QNetworkAccessManager &manager);

    QUrl source() const
    {
        return m_source;
    }

    void setSource(const QUrl &source);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    void load();
    void cancelRequest();
    QPointer<QNetworkAccessManager> m_manager;
    QPointer<QNetworkReply> m_reply;
    QUrl m_source;
    QPixmap m_pixmap;
    QString m_status;
    quint64 m_generation{};
};
