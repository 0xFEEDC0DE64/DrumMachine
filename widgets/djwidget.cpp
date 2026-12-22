#include "djwidget.h"
#include "ui_djwidget.h"

#include <QStandardPaths>
#include <QHeaderView>
#include <QPushButton>

#include "audioformat.h"
#include "midicontainers.h"

DjWidget::DjWidget(QWidget *parent) :
    QWidget{parent},
    m_ui{std::make_unique<Ui::DjWidget>()}
{
    m_ui->setupUi(this);
    m_ui->trackDeckB->setMirrored(true);
    m_ui->horizontalSlider->setInvertedAppearance(false);
    m_ui->horizontalSlider->setToolTip(tr("Crossfader: left deck / both / right deck"));
    connect(m_ui->horizontalSlider, &QSlider::valueChanged, this, [this](int value)
            {
                m_crossfade[0].set(AudioEffects::Gain, std::min(1.f, 1.f - value / 100.f));
                m_crossfade[1].set(AudioEffects::Gain, std::min(1.f, 1.f + value / 100.f));
            });

    const auto createSlot = [this](TrackDeck &trackDeck)
    {
        return [this, &trackDeck]()
        {
            const auto index = m_ui->treeViewFiles->currentIndex();
            if (!index.isValid())
                return;
            trackDeck.loadTrack(m_filesModel.filePath(m_sortFilterProxyModel.mapToSource(index)));
        };
    };

    connect(m_ui->pushButtonLoadDeckA, &QAbstractButton::pressed, m_ui->trackDeckA, createSlot(*m_ui->trackDeckA));
    connect(m_ui->pushButtonLoadDeckB, &QAbstractButton::pressed, m_ui->trackDeckB, createSlot(*m_ui->trackDeckB));

    m_directoryModel.setFilter(QDir::Dirs | QDir::Drives | QDir::NoDotAndDotDot);
    const auto rootIndex = m_directoryModel.setRootPath(QDir::homePath());
    m_ui->treeViewDirectories->setModel(&m_directoryModel);
    m_ui->treeViewDirectories->setRootIndex(rootIndex);
    for (auto i = 0, count = m_directoryModel.columnCount(); i < count; i++)
        m_ui->treeViewDirectories->setColumnHidden(i, i != 0);

    connect(m_ui->treeViewDirectories->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &DjWidget::directorySelected);

    m_sortFilterProxyModel.setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_sortFilterProxyModel.setSourceModel(&m_filesModel);
    m_sortFilterProxyModel.setSortRole(Qt::EditRole);
    m_sortFilterProxyModel.setSortCaseSensitivity(Qt::CaseInsensitive);
    m_sortFilterProxyModel.setFilterKeyColumn(-1);
    m_ui->treeViewFiles->setModel(&m_sortFilterProxyModel);
    m_ui->treeViewFiles->setRootIsDecorated(false);
    m_ui->treeViewFiles->setUniformRowHeights(true);
    m_ui->treeViewFiles->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_ui->treeViewFiles->setSelectionMode(QAbstractItemView::SingleSelection);
    m_ui->treeViewFiles->setDragDropMode(QAbstractItemView::DragOnly);
    m_ui->treeViewFiles->setDefaultDropAction(Qt::CopyAction);
    m_ui->treeViewFiles->setSortingEnabled(true);
    m_ui->treeViewFiles->sortByColumn(AudioFilesModel::Name, Qt::AscendingOrder);
    m_ui->treeViewFiles->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_ui->treeViewFiles->setColumnWidth(AudioFilesModel::Name, 260);
    for (int column = AudioFilesModel::Title; column <= AudioFilesModel::Album; ++column)
        m_ui->treeViewFiles->setColumnWidth(column, 170);
    auto *refresh = new QPushButton{tr("↻"), this};
    refresh->setToolTip(tr("Refresh files and changed tags"));
    m_ui->horizontalLayoutSearch->addWidget(refresh);
    connect(refresh, &QPushButton::clicked, this, [this]
            {
                m_filesModel.setDirectory(m_filesModel.directory());
            });
    m_ui->lineEditSearch->setPlaceholderText(tr("Search filenames, titles, artists, albums…"));

    if (const auto locations = QStandardPaths::standardLocations(QStandardPaths::MusicLocation); !locations.isEmpty())
    {
        const auto index = m_directoryModel.index(locations.first());
        m_ui->treeViewDirectories->selectionModel()->select(index, QItemSelectionModel::Clear | QItemSelectionModel::Select | QItemSelectionModel::Current | QItemSelectionModel::Rows);

        m_filesModel.setDirectory(m_directoryModel.filePath(index));
    }

    connect(m_ui->lineEditSearch, &QLineEdit::textChanged, &m_sortFilterProxyModel, &QSortFilterProxyModel::setFilterFixedString);
}

DjWidget::~DjWidget() = default;

void DjWidget::injectDecodingThread(QThread &thread)
{
    m_ui->trackDeckA->injectDecodingThread(thread);
    m_ui->trackDeckB->injectDecodingThread(thread);
}

void DjWidget::writeSamples(frame_t *begin, frame_t *end)
{
    TrackDeck *decks[] = {m_ui->trackDeckA, m_ui->trackDeckB};
    while (begin != end)
    {
        const auto count = std::min<std::ptrdiff_t>(256, end - begin);
        for (int deck = 0; deck < 2; ++deck)
        {
            std::array<frame_t, 256> buffer{};
            decks[deck]->writeSamples(buffer.data(), buffer.data() + count);
            m_crossfade[deck].process(buffer.data(), buffer.data() + count);
            for (int i = 0; i < count; ++i)
                for (int c = 0; c < 2; ++c)
                    begin[i][c] += buffer[i][c];
        }
        begin += count;
    }
}

void DjWidget::loadSettings(DrumMachineSettings &settings)
{
    Q_UNUSED(settings)
}

void DjWidget::unsendColors()
{
}

void DjWidget::sendColors()
{
}

void DjWidget::midiReceived(const midi::MidiMessage &message)
{
    Q_UNUSED(message)
}

void DjWidget::directorySelected()
{
    const auto selected = m_ui->treeViewDirectories->currentIndex();
    if (selected.isValid())
    {
        m_filesModel.setDirectory(m_directoryModel.filePath(selected));
    }
}
