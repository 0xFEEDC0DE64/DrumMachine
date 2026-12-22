#pragma once
#include <QObject>
#include <QPointer>
#include <QPalette>
#include <QVector>
#include "midicontainers.h"
class QAbstractSlider;
class QSettings;
class QWidget;

// Adds the same behavior to Designer sliders/dials and dynamically created ones.
class ContinuousControls : public QObject
{
    Q_OBJECT
public:
    ContinuousControls(QWidget *root, QSettings &settings);
    bool midiReceived(const midi::MidiMessage &message);
    void refreshFeedback();
signals:
    void sendMidi(const midi::MidiMessage &message);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    struct Entry
    {
        QPointer<QAbstractSlider> slider;
        QString key;
        int defaultValue{}, channel{-1}, controller{-1};
        bool feedback{}, pending{}, suppressRelease{};
    };

    bool active(const Entry &entry) const;
    void save(const Entry &entry);
    void cancelLearn();
    void flushFeedback();
    QWidget *m_root;
    QSettings &m_settings;
    QVector<Entry> m_entries;
    int m_learning{-1};
    QPalette m_palette;
    bool m_receiving{};
};
