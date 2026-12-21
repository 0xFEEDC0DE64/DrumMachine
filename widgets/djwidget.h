#pragma once

#include <QWidget>
#include <QFileSystemModel>
#include <QSortFilterProxyModel>

#include <memory>

#include "treetotableproxymodel.h"
#include "audioeffects.h"

namespace Ui { class DjWidget; }
class DrumMachineSettings;
struct frame_t;
namespace midi { struct MidiMessage; }

class DjWidget : public QWidget
{
    Q_OBJECT

public:
    explicit DjWidget(QWidget *parent = nullptr);
    ~DjWidget() override;

    void injectDecodingThread(QThread &thread);
    void writeSamples(frame_t *begin, frame_t *end);
    void loadSettings(DrumMachineSettings &settings);
    void unsendColors();
    void sendColors();

signals:
    void sendMidi(const midi::MidiMessage &midiMsg);

public slots:
    void midiReceived(const midi::MidiMessage &message);

private slots:
    void directorySelected();

private:
    const std::unique_ptr<Ui::DjWidget> m_ui;

    AudioEffects m_crossfade[2];
    QFileSystemModel m_directoryModel;
    QFileSystemModel m_filesModel;
    TreeToTableProxyModel m_filesTableModel;
    QSortFilterProxyModel m_sortFilterProxyModel;
};
