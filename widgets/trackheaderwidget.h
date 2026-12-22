#pragma once
#include <QWidget>
#include "trackmetadata.h"

class TrackHeaderWidget : public QWidget
{
public:
    explicit TrackHeaderWidget(QWidget *parent = nullptr);
    void setTrack(const QString &filename, const TrackMetadata &metadata = {});

    QSize sizeHint() const override
    {
        return {360, 68};
    }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QImage m_cover;
    QStringList m_lines;
};
