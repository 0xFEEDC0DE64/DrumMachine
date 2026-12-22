#include "imagepropertywidget.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QBuffer>
#include <QImageReader>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

ImagePropertyWidget::ImagePropertyWidget(QWidget *parent) :
    QWidget{parent}
{
    setMinimumSize(80, 96);
    setMaximumHeight(240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setFocusPolicy(Qt::NoFocus);
    m_status = tr("No image");
}

ImagePropertyWidget::~ImagePropertyWidget()
{
    cancelRequest();
}

QSize ImagePropertyWidget::sizeHint() const
{
    return {240, 160};
}

void ImagePropertyWidget::injectNetworkAccessManager(QNetworkAccessManager &manager)
{
    if (m_manager == &manager)
        return;
    m_manager = &manager;
    load();
}

void ImagePropertyWidget::setSource(const QUrl &source)
{
    if (source == m_source)
        return;
    m_source = source;
    load();
}

void ImagePropertyWidget::cancelRequest()
{
    if (!m_reply)
        return;
    auto *reply = m_reply.data();
    m_reply.clear();
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
}

void ImagePropertyWidget::load()
{
    const auto generation = ++m_generation;
    cancelRequest();
    m_pixmap = {};
    m_status = m_source.isEmpty() ? tr("No image") : tr("Loading image…");
    update();
    if (m_source.isEmpty())
        return;
    if (!m_source.isValid() || (m_source.scheme() != "https" && m_source.scheme() != "http"))
    {
        m_status = tr("Image unavailable");
        return;
    }
    if (!m_manager)
        return;

    QNetworkRequest request{m_source};
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, true);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(15000);
    auto *reply = m_manager->get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation]
            {
                const bool ok = reply->error() == QNetworkReply::NoError;
                const QByteArray bytes = ok ? reply->readAll() : QByteArray{};
                reply->deleteLater();
                if (generation != m_generation)
                    return;
                m_reply.clear();
                if (!ok)
                {
                    m_status = tr("Image unavailable");
                    update();
                    return;
                }
                // Decode and downsize away from the GUI; only QPixmap creation/painting
                // happens on the GUI thread. Old preset results cannot replace new ones.
                auto *watcher = new QFutureWatcher<QImage>{this};
                connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, generation]
                        {
                            const auto image = watcher->result();
                            watcher->deleteLater();
                            if (generation != m_generation)
                                return;
                            m_pixmap = QPixmap::fromImage(image);
                            m_status = m_pixmap.isNull() ? tr("Image unavailable") : QString{};
                            update();
                        });
                watcher->setFuture(QtConcurrent::run([bytes]
                                                     {
                                                         QBuffer buffer;
                                                         buffer.setData(bytes);
                                                         buffer.open(QIODevice::ReadOnly);
                                                         QImageReader reader{&buffer};
                                                         reader.setAutoTransform(true);
                                                         const QSize size = reader.size();
                                                         if (size.isValid() && (size.width() > 1024 || size.height() > 1024))
                                                             reader.setScaledSize(size.scaled(1024, 1024, Qt::KeepAspectRatio));
                                                         return reader.read();
                                                     }));
            });
}

void ImagePropertyWidget::paintEvent(QPaintEvent *)
{
    QPainter painter{this};
    painter.fillRect(rect(), palette().brush(QPalette::Base));
    if (m_pixmap.isNull())
    {
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(rect().adjusted(6, 6, -6, -6), Qt::AlignCenter | Qt::TextWordWrap, m_status);
        return;
    }
    const QSize size = m_pixmap.size().scaled(contentsRect().size(), Qt::KeepAspectRatio);
    const QRect target{QPoint((width() - size.width()) / 2, (height() - size.height()) / 2), size};
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawPixmap(target, m_pixmap);
}
