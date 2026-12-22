#include "trackdeck.h"
#include "ui_trackdeck.h"

#include <QAbstractEventDispatcher>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QMimeData>
#include "trackmetadata.h"
#include <QUrl>
#include <QFileInfo>
#include <QButtonGroup>
#include <QBoxLayout>

#include "audioformat.h"
#include "peakmeter.h"
#include "audiodecoder.h"

TrackDeck::TrackDeck(QWidget *parent) :
    QWidget{parent},
    m_ui{std::make_unique<Ui::TrackDeck>()},
    m_loopGroup{this},
    m_player{this},
    m_timer{this}
{
    m_ui->setupUi(this);
    m_ui->progressBar->hide();
    connect(&TrackMetadataCache::instance(), &TrackMetadataCache::ready, this, [this](const TrackMetadata &metadata)
            {
                if (metadata.path == m_filename && metadata.matches(m_trackFile))
                    m_ui->trackHeader->setTrack(m_filename, metadata);
            });
    auto *meter = new PeakMeter{m_levels, this, PeakMeter::Style::Bars};
    meter->setObjectName("deckPeakMeter");
    meter->setToolTip(tr("Deck peaks after volume and EQ/filter, before crossfader/master.\nRed bars indicate peaks above ±1.0; clears after 2 seconds without clipping, or on click."));
    m_ui->horizontalLayout->removeItem(m_ui->horizontalSpacer);
    delete m_ui->horizontalSpacer;
    m_ui->horizontalSpacer = nullptr;
    m_ui->horizontalLayout->insertWidget(2, meter, 1);
    connect(&m_player, &AudioPlayer::bufferChanged, meter, &PeakMeter::reset);
    const auto bindEq = [this](QDial *dial, AudioEffects::Parameter parameter)
    {
        dial->setToolTip(tr("EQ: −24 to +12 dB; double-click resets"));
        connect(dial, &QDial::valueChanged, this, [this, parameter](int v)
                {
                    m_effects.set(parameter, v / 100.f);
                });
    };
    bindEq(m_ui->dialLow, AudioEffects::Low);
    bindEq(m_ui->dialMid, AudioEffects::Mid);
    bindEq(m_ui->dialHigh, AudioEffects::High);
    connect(m_ui->dialFilter, &QDial::valueChanged, this, [this](int v)
            {
                m_effects.set(AudioEffects::Sweep, v / 100.f);
            });

    m_loopGroup.addButton(m_ui->pushButtonLoopOff, -1);
    m_loopGroup.addButton(m_ui->pushButtonLoop1, 1);
    m_loopGroup.addButton(m_ui->pushButtonLoop2, 2);
    m_loopGroup.addButton(m_ui->pushButtonLoop4, 4);
    m_loopGroup.addButton(m_ui->pushButtonLoop8, 8);
    connect(&m_loopGroup, &QButtonGroup::idClicked, [&player = m_player, &bpmInput = *m_ui->doubleSpinBoxBpm](int id)
            {
                const auto position = player.position();

                const auto bpm = bpmInput.value();
                const auto beatsPerSecond = bpm / 60.;
                const auto framesPerBeat = frameRate / beatsPerSecond;

                switch (id)
                {
                case 1:
                    player.setLoop(std::make_pair(position, position + (framesPerBeat / 4)));
                    break;
                case 2:
                    player.setLoop(std::make_pair(position, position + (framesPerBeat / 2)));
                    break;
                case 4:
                    player.setLoop(std::make_pair(position, position + framesPerBeat));
                    break;
                case 8:
                    player.setLoop(std::make_pair(position, position + (framesPerBeat * 2)));
                    break;
                default:
                    player.setLoop({});
                }
            });

    connect(m_ui->pushButtonBpm, &QAbstractButton::pressed, this, &TrackDeck::bpmTap);

    connect(m_ui->pushButtonPlay, &QAbstractButton::pressed, &m_player, &AudioPlayer::togglePlaying);
    connect(m_ui->pushButtonStop, &QAbstractButton::pressed, &m_player, &AudioPlayer::stop);

    connect(m_ui->sliderZoom, &QAbstractSlider::valueChanged, m_ui->scratchWidget, &ScratchWidget::setBeatWidth);
    connect(m_ui->sliderSpeed, &QAbstractSlider::valueChanged, this, &TrackDeck::speedChanged);
    connect(m_ui->sliderVolume, &QAbstractSlider::valueChanged, &m_player, [&player = m_player](int value)
            {
                player.setVolume(float(value) / 100.f);
            });

    connect(m_ui->previewWidget, &PreviewWidget::positionSelected, &m_player, &AudioPlayer::setPosition);
    connect(&m_player, &AudioPlayer::positionChanged, m_ui->previewWidget, &PreviewWidget::setPosition);
    connect(m_ui->scratchWidget, &ScratchWidget::scratchBegin, this, &TrackDeck::scratchBegin);
    connect(m_ui->scratchWidget, &ScratchWidget::scratchEnd, this, &TrackDeck::scratchEnd);
    connect(&m_player, &AudioPlayer::positionChanged, m_ui->scratchWidget, &ScratchWidget::setPosition);
    connect(&m_player, &AudioPlayer::playingChanged, this, &TrackDeck::updatePlayButtonText);

    connect(m_ui->sliderSpeed, &QAbstractSlider::valueChanged, this, &TrackDeck::updatePlaybackBpm);
    connect(m_ui->doubleSpinBoxBpm, &QDoubleSpinBox::valueChanged, this, &TrackDeck::updatePlaybackBpm);

    connect(&m_timer, &QTimer::timeout, this, &TrackDeck::timeout);
    m_timer.setSingleShot(true);
    m_timer.setInterval(1000);

    updatePlaybackBpm();
}

TrackDeck::~TrackDeck()
{
    AudioDecoder::destroy(m_decoder);
}

void TrackDeck::loadTrack(const QString &filename)
{
    const QFileInfo file{filename};
    if (!TrackMetadataCache::isAudioFile(file))
        return;
    m_trackFile = file;
    m_filename = file.absoluteFilePath();
    m_ui->trackHeader->setTrack(m_filename);
    TrackMetadataCache::instance().request(file, true);
    m_player.setBuffer({});
    m_ui->previewWidget->setWaveform({});
    m_ui->scratchWidget->setWaveform({});
    emit startDecoding(m_filename);
    m_ui->progressBar->show();
    m_ui->progressBar->setValue(0);
}

void TrackDeck::injectDecodingThread(QThread &thread)
{
    QMetaObject::invokeMethod(QAbstractEventDispatcher::instance(&thread), [this]()
                              {
                                  m_decoder = std::make_unique<AudioDecoder>();
                                  connect(this, &TrackDeck::startDecoding, m_decoder.get(), &AudioDecoder::startDecodingFilename);
                                  connect(m_decoder.get(), &AudioDecoder::progress, this, &TrackDeck::decodingProgress);
                                  connect(m_decoder.get(), &AudioDecoder::filenameDecoded, this,
                                          [this](const QAudioBuffer &buffer, GraphRenderer::WaveformPtr waveform, const QString &filename)
                                          {
                                              if (filename == m_filename)
                                                  decodingFinished(buffer, std::move(waveform));
                                          });
                                  if (!m_filename.isEmpty())
                                      m_decoder->startDecodingFilename(m_filename);
                              },
                              Qt::BlockingQueuedConnection);
}

void TrackDeck::writeSamples(frame_t *begin, frame_t *end)
{
    while (begin != end)
    {
        std::array<frame_t, 256> buffer{};
        const auto count = std::min<std::ptrdiff_t>(buffer.size(), end - begin);
        m_player.writeSamples(buffer.data(), buffer.data() + count);
        m_effects.process(buffer.data(), buffer.data() + count);
        m_levels.measure(buffer.data(), buffer.data() + count);
        for (int i = 0; i < count; ++i)
            for (int c = 0; c < 2; ++c)
                begin[i][c] += buffer[i][c];
        begin += count;
    }
}

bool TrackDeck::mirrored() const
{
    return m_ui->horizontalLayoutMain->direction() == QBoxLayout::RightToLeft;
}

void TrackDeck::setMirrored(bool mirrored)
{
    if (mirrored != this->mirrored())
    {
        m_ui->horizontalLayoutMain->setDirection(mirrored ? QBoxLayout::RightToLeft : QBoxLayout::LeftToRight);
        emit mirroredChanged(this->mirrored());
    }
}

namespace
{
QString droppedTrack(const QMimeData *mime)
{
    const auto urls = mime->urls();
    if (urls.size() != 1 || !urls.front().isLocalFile())
        return {};
    const QFileInfo file{urls.front().toLocalFile()};
    return TrackMetadataCache::isAudioFile(file) ? file.absoluteFilePath() : QString{};
}
}

void TrackDeck::dragEnterEvent(QDragEnterEvent *event)
{
    if (!droppedTrack(event->mimeData()).isEmpty())
    {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void TrackDeck::dragLeaveEvent(QDragLeaveEvent *event)
{
    event->accept();
}

void TrackDeck::dropEvent(QDropEvent *event)
{
    const auto filename = droppedTrack(event->mimeData());
    if (filename.isEmpty())
        return;
    loadTrack(filename);
    event->setDropAction(Qt::CopyAction);
    event->accept();
}

void TrackDeck::decodingProgress(int progress, int total)
{
    m_ui->progressBar->setMaximum(total);
    m_ui->progressBar->setValue(progress);
}

void TrackDeck::decodingFinished(const QAudioBuffer &buffer, GraphRenderer::WaveformPtr waveform)
{
    m_player.setBuffer(buffer);

    for (auto *btn : m_loopGroup.buttons())
        btn->setEnabled(true);

    m_ui->previewWidget->setWaveform(waveform);
    m_ui->scratchWidget->setWaveform(std::move(waveform));
    m_ui->progressBar->hide();
}

void TrackDeck::scratchBegin()
{
    disconnect(m_ui->sliderSpeed, &QAbstractSlider::valueChanged, this, &TrackDeck::speedChanged);
    m_ui->sliderSpeed->setEnabled(false);
    connect(m_ui->scratchWidget, &ScratchWidget::scratchSpeed, &m_player, &AudioPlayer::setSpeed);
    disconnect(&m_player, &AudioPlayer::playingChanged, this, &TrackDeck::updatePlayButtonText);

    m_playingBeforeScratch = m_player.playing();
    m_player.setPlaying(true);

    m_speedBeforeScratch = m_player.speed();

    m_stopOnEndBeforeScratch = m_player.stopOnEnd();
    m_player.setStopOnEnd(false);
}

void TrackDeck::scratchEnd()
{
    m_player.setPlaying(m_playingBeforeScratch);
    m_player.setSpeed(m_speedBeforeScratch);
    m_player.setStopOnEnd(m_stopOnEndBeforeScratch);

    disconnect(m_ui->scratchWidget, &ScratchWidget::scratchSpeed, &m_player, &AudioPlayer::setSpeed);
    m_ui->sliderSpeed->setEnabled(true);
    connect(m_ui->sliderSpeed, &QAbstractSlider::valueChanged, this, &TrackDeck::speedChanged);
    connect(&m_player, &AudioPlayer::playingChanged, this, &TrackDeck::updatePlayButtonText);
}

void TrackDeck::speedChanged(int value)
{
    m_player.setSpeed(float(value) / 100.f);
}

void TrackDeck::updatePlayButtonText(bool playing)
{
    m_ui->pushButtonBpm->setEnabled(playing);
    m_ui->pushButtonPlay->setText(playing ? tr("▮▮") : tr("▶"));
}

void TrackDeck::bpmTap()
{
    const auto position = m_player.position();
    if (m_bpmTap)
    {
        std::get<1>(*m_bpmTap) = position;
        std::get<2>(*m_bpmTap)++;
        const auto framesPerBeat = (std::get<1>(*m_bpmTap) - std::get<0>(*m_bpmTap)) / std::get<2>(*m_bpmTap);
        m_ui->scratchWidget->setFramesPerBeat(framesPerBeat);
        const auto beatsPerSecond = frameRate / framesPerBeat;
        const auto bpm = 60. * beatsPerSecond;
        m_ui->doubleSpinBoxBpm->setValue(bpm);
    }
    else
    {
        m_bpmTap = std::make_tuple(position, position, 0);
    }

    m_ui->pushButtonBpm->setText(QString::number(std::get<2>(*m_bpmTap)));
    m_timer.start();
}

void TrackDeck::timeout()
{
    const auto framesPerBeat = (std::get<1>(*m_bpmTap) - std::get<0>(*m_bpmTap)) / std::get<2>(*m_bpmTap);
    m_ui->scratchWidget->setFramesPerBeat(framesPerBeat);
    const auto beatsPerSecond = frameRate / framesPerBeat;
    const auto bpm = 60. * beatsPerSecond;
    m_ui->pushButtonBpm->setText(tr("BPM tap"));
    m_ui->doubleSpinBoxBpm->setValue(bpm);
    m_bpmTap = {};
}

void TrackDeck::updatePlaybackBpm()
{
    m_ui->labelPlaybackBpm->setText(QString::number(m_ui->doubleSpinBoxBpm->value() * m_ui->sliderSpeed->value() / 100., 'f', 2));
}
