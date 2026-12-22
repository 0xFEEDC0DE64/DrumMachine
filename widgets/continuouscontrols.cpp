#include "continuouscontrols.h"
#include <QAbstractSlider>
#include <QSlider>
#include <QDial>
#include <QSettings>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QTimer>
#include <cmath>

namespace
{
int fromMidi(const QAbstractSlider &s, int v)
{
    // Symmetric controls have a real center at CC 64, with exact endpoints.
    if (s.minimum() == -s.maximum())
        return qRound(v < 64 ? s.minimum() * (64 - v) / 64. : s.maximum() * (v - 64) / 63.);
    return s.minimum() + qRound(v * (s.maximum() - s.minimum()) / 127.);
}

int toMidi(const QAbstractSlider &s)
{
    if (s.minimum() == -s.maximum() && s.maximum())
        return qRound(s.value() < 0 ? 64. + 64. * s.value() / s.maximum() : 64. + 63. * s.value() / s.maximum());
    return s.maximum() == s.minimum() ? 0 : qRound(127. * (s.value() - s.minimum()) / (s.maximum() - s.minimum()));
}
}

ContinuousControls::ContinuousControls(QWidget *root, QSettings &settings) :
    QObject{root},
    m_root{root},
    m_settings{settings}
{
    for (auto *slider : root->findChildren<QAbstractSlider *>())
    {
        if ((!qobject_cast<QSlider *>(slider) && !qobject_cast<QDial *>(slider)) || !slider->isEnabled())
            continue;
        QStringList path;
        for (auto *p = static_cast<QObject *>(slider); p && p != root; p = p->parent())
            if (!p->objectName().isEmpty())
                path.prepend(p->objectName());
        Entry entry;
        entry.slider = slider;
        entry.key = "continuousMidi/" + path.join('/');
        entry.defaultValue = slider->value();
        entry.channel = settings.value(entry.key + "/channel", -1).toInt();
        entry.controller = settings.value(entry.key + "/controller", -1).toInt();
        entry.feedback = settings.value(entry.key + "/feedback", false).toBool();
        const int index = m_entries.size();
        m_entries.push_back(entry);
        slider->installEventFilter(this);
        slider->setToolTip(slider->toolTip() + tr("\nDouble-click: reset • Right-click: MIDI learn (absolute CC)"));
        connect(slider, &QAbstractSlider::valueChanged, this, [this, index]
                {
                    if (!m_receiving)
                        m_entries[index].pending = true;
                });
    }
    auto *timer = new QTimer{this};
    connect(timer, &QTimer::timeout, this, &ContinuousControls::flushFeedback);
    timer->start(33);
}

bool ContinuousControls::active(const Entry &e) const
{
    return e.slider && e.slider->isEnabled() && e.slider->isVisibleTo(m_root);
}

void ContinuousControls::save(const Entry &e)
{
    m_settings.setValue(e.key + "/channel", e.channel);
    m_settings.setValue(e.key + "/controller", e.controller);
    m_settings.setValue(e.key + "/feedback", e.feedback);
}

void ContinuousControls::cancelLearn()
{
    if (m_learning >= 0 && m_entries[m_learning].slider)
        m_entries[m_learning].slider->setPalette(m_palette);
    m_learning = -1;
}

bool ContinuousControls::eventFilter(QObject *object, QEvent *event)
{
    int index = 0;
    for (; index < m_entries.size(); ++index)
        if (m_entries[index].slider == object)
            break;
    if (index == m_entries.size())
        return false;
    auto &e = m_entries[index];
    if (event->type() == QEvent::MouseButtonDblClick && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
    {
        // QDial recalculates its value from the cursor on release, even when
        // the double-click itself was consumed. End and swallow this gesture.
        e.suppressRelease = true;
        e.slider->setSliderDown(false);
        e.slider->setValue(e.defaultValue);
        return true;
    }
    if (event->type() == QEvent::MouseButtonPress)
        e.suppressRelease = false;
    if (e.suppressRelease && event->type() == QEvent::MouseMove)
        return true;
    if (e.suppressRelease && event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
    {
        e.suppressRelease = false;
        e.slider->setSliderDown(false);
        return true;
    }
    if (event->type() == QEvent::Hide)
        e.suppressRelease = false;
    if (event->type() == QEvent::Hide && m_learning == index)
        cancelLearn();
    if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape && m_learning >= 0)
    {
        cancelLearn();
        return true;
    }
    if (event->type() != QEvent::ContextMenu)
        return false;
    QMenu menu{e.slider};
    auto *reset = menu.addAction(tr("Reset to %1").arg(e.defaultValue));
    auto *learn = menu.addAction(m_learning == index ? tr("Cancel MIDI learn") : tr("Learn MIDI CC…"));
    auto *clear = menu.addAction(tr("Clear MIDI mapping"));
    clear->setEnabled(e.channel >= 0);
    if (e.channel >= 0)
        menu.addAction(tr("Channel %1 / CC %2").arg(e.channel + 1).arg(e.controller))->setEnabled(false);
    auto *feedback = menu.addAction(tr("Send MIDI feedback"));
    feedback->setCheckable(true);
    feedback->setChecked(e.feedback);
    auto *chosen = menu.exec(static_cast<QContextMenuEvent *>(event)->globalPos());
    if (chosen == reset)
        e.slider->setValue(e.defaultValue);
    if (chosen == learn)
    {
        const bool cancel = m_learning == index;
        cancelLearn();
        if (!cancel)
        {
            m_learning = index;
            m_palette = e.slider->palette();
            auto palette = m_palette;
            palette.setColor(QPalette::Highlight, Qt::red);
            palette.setColor(QPalette::Button, QColor(180, 70, 70));
            e.slider->setPalette(palette);
        }
    }
    if (chosen == clear)
    {
        cancelLearn();
        e.channel = e.controller = -1;
        save(e);
    }
    if (chosen == feedback)
    {
        e.feedback = feedback->isChecked();
        e.pending = true;
        save(e);
    }
    return true;
}

bool ContinuousControls::midiReceived(const midi::MidiMessage &message)
{
    if (m_learning >= 0)
    {
        if (!active(m_entries[m_learning]))
            cancelLearn();
        else
        {
            if (message.cmd == midi::Command::ControlChange && message.note < 128 && message.velocity < 128)
            {
                auto &e = m_entries[m_learning];
                e.channel = message.channel;
                e.controller = message.note;
                save(e);
                cancelLearn();
            }
            return true; // Don't trigger a pad or tab while learning a control.
        }
    }
    if (message.cmd != midi::Command::ControlChange || message.velocity > 127)
        return false;
    bool handled = false;
    m_receiving = true;
    for (auto &e : m_entries)
    {
        if (!active(e) || e.channel != message.channel || e.controller != message.note)
            continue;
        e.pending = false; // Never echo incoming MIDI to the controller.
        e.slider->setValue(fromMidi(*e.slider, message.velocity));
        handled = true;
    }
    m_receiving = false;
    return handled;
}

void ContinuousControls::refreshFeedback()
{
    for (auto &e : m_entries)
        e.pending = true;
}

void ContinuousControls::flushFeedback()
{
    for (auto &e : m_entries)
    {
        if (!e.pending)
            continue;
        e.pending = false;
        if (!active(e) || !e.feedback || e.channel < 0 || e.channel > 15 || e.controller < 0 || e.controller > 127)
            continue;
        emit sendMidi(midi::MidiMessage{.channel = quint8(e.channel), .cmd = midi::Command::ControlChange, .flag = true, .note = quint8(e.controller), .velocity = quint8(toMidi(*e.slider))});
    }
}
