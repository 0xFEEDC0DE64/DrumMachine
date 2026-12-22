#include "drumpadpresetsmodel.h"

#include <iterator>

#include <QFont>
#include <QColor>

#include "drumpadpresets.h"

enum
{
    ColumnId,
    ColumnName,
    ColumnAuthor,
    ColumnOrderBy,
    ColumnVersion,
    ColumnTempo,
    ColumnPrice,
    ColumnPriceForSession,
    ColumnHasInfo,
    ColumnTags,
    ColumnDELETED,
    ColumnDifficulty,
    ColumnSample,
    ColumnAudioPreview1Name,
    ColumnAudioPreview2Name,
    ColumnBeatSchool,
    ColumnEasyPlay,
    NumberOfColumns
};

DrumPadPresetsModel::DrumPadPresetsModel(QObject *parent) :
    QAbstractTableModel{parent}
{
}

DrumPadPresetsModel::DrumPadPresetsModel(const std::map<QString, drumpad_presets::Preset> &presets, QObject *parent) :
    QAbstractTableModel{parent}
{
    m_presets.reserve(std::size(presets));
    for (const auto &pair : presets)
        m_presets.emplace_back(pair.second);
}

DrumPadPresetsModel::DrumPadPresetsModel(std::vector<drumpad_presets::Preset> &&presets, QObject *parent) :
    QAbstractTableModel{parent}
{
    m_presets = std::move(presets);
}

DrumPadPresetsModel::DrumPadPresetsModel(const std::vector<drumpad_presets::Preset> &presets, QObject *parent) :
    QAbstractTableModel{parent}
{
    m_presets = presets;
}

DrumPadPresetsModel::~DrumPadPresetsModel() = default;

void DrumPadPresetsModel::setPresets(const std::map<QString, drumpad_presets::Preset> &presets)
{
    beginResetModel();
    m_presets.clear();
    m_presets.reserve(std::size(presets));
    for (const auto &pair : presets)
        m_presets.emplace_back(pair.second);
    endResetModel();
}

void DrumPadPresetsModel::setPresets(std::vector<drumpad_presets::Preset> &&presets)
{
    beginResetModel();
    m_presets = std::move(presets);
    endResetModel();
}

void DrumPadPresetsModel::setPresets(const std::vector<drumpad_presets::Preset> &presets)
{
    beginResetModel();
    m_presets = presets;
    endResetModel();
}

const drumpad_presets::Preset &DrumPadPresetsModel::getPreset(const QModelIndex &index) const
{
    return getPreset(index.row());
}

const drumpad_presets::Preset &DrumPadPresetsModel::getPreset(int row) const
{
    Q_ASSERT(row >= 0 && row < int(std::size(m_presets)));
    return m_presets.at(row);
}

QModelIndex DrumPadPresetsModel::findPresetById(const QString &id) const
{
    for (auto iter = std::cbegin(m_presets); iter != std::cend(m_presets); iter++)
    {
        if (iter->id != id)
            continue;

        return createIndex(std::distance(std::cbegin(m_presets), iter), 0);
    }

    return {};
}

int DrumPadPresetsModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent)

    return std::size(m_presets);
}

int DrumPadPresetsModel::columnCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent)

    return NumberOfColumns;
}

QVariant DrumPadPresetsModel::data(const QModelIndex &index, int role) const
{
    if (role != Qt::DisplayRole && role != Qt::EditRole && role != Qt::FontRole && role != Qt::ForegroundRole)
        return {};

    if (index.column() < 0)
        return {};
    if (index.column() >= NumberOfColumns)
        return {};
    if (index.row() < 0)
        return {};
    if (index.row() >= int(std::size(m_presets)))
        return {};

    const auto &preset = getPreset(index);

    const auto handleData = [&](const auto &val) -> QVariant
    {
        if (!val)
        {
            if (role == Qt::DisplayRole)
                return this->tr("(null)");
            else if (role == Qt::FontRole)
            {
                QFont font;
                font.setItalic(true);
                return font;
            }
            else if (role == Qt::ForegroundRole)
                return QColor{Qt::gray};
            return {};
        }

        if (role == Qt::DisplayRole || role == Qt::EditRole)
            return *val;

        return {};
    };

    const auto handleStringVectorData = [&](const auto &val) -> QVariant
    {
        if (!val)
        {
            if (role == Qt::DisplayRole)
                return this->tr("(null)");
            else if (role == Qt::FontRole)
            {
                QFont font;
                font.setItalic(true);
                return font;
            }
            else if (role == Qt::ForegroundRole)
                return QColor{Qt::gray};
            return {};
        }

        if (role == Qt::DisplayRole || role == Qt::EditRole)
        {
            QString text;
            for (auto iter = std::cbegin(*val); iter != std::cend(*val); iter++)
            {
                if (iter != std::cbegin(*val))
                    text += ", ";
                text += *iter;
            }
            return text;
        }

        return {};
    };

    const auto sequenceCount = [role](const auto &groups) -> QVariant
    {
        if (role != Qt::DisplayRole && role != Qt::EditRole)
            return {};

        qulonglong count = 0;
        if (groups)
            for (const auto &group : *groups)
                count += group.second.size();
        return QVariant::fromValue(count);
    };

    switch (index.column())
    {
    case ColumnId:
    {
        if (preset.id)
        {
            bool ok;
            if (auto id = preset.id->toInt(&ok); ok)
                return id;
        }

        return handleData(preset.id);
    }
    case ColumnName:
        return handleData(preset.name);
    case ColumnAuthor:
        return handleData(preset.author);
    case ColumnOrderBy:
        return handleData(preset.orderBy);
    case ColumnVersion:
        return handleData(preset.version);
    case ColumnTempo:
        return handleData(preset.tempo);
    case ColumnPrice:
        return handleData(preset.price);
    case ColumnPriceForSession:
        return handleData(preset.priceForSession);
    case ColumnHasInfo:
        return handleData(preset.hasInfo);
    case ColumnTags:
        return handleStringVectorData(preset.tags);
    case ColumnDELETED:
        return handleData(preset.DELETED);
    case ColumnDifficulty:
        return handleData(preset.difficulty);
    case ColumnSample:
        return handleData(preset.sample);
    case ColumnAudioPreview1Name:
        return handleData(preset.audioPreview1Name);
    case ColumnAudioPreview2Name:
        return handleData(preset.audioPreview2Name);
    case ColumnBeatSchool:
        return sequenceCount(preset.beatSchool);
    case ColumnEasyPlay:
        return sequenceCount(preset.easyPlay);
    }

    Q_UNREACHABLE();
}

QVariant DrumPadPresetsModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole && role != Qt::EditRole)
        return {};

    if (orientation != Qt::Horizontal)
        return {};

    if (section < 0)
        return {};
    if (section >= NumberOfColumns)
        return {};

    switch (section)
    {
    case ColumnId:
        return tr("id");
    case ColumnName:
        return tr("name");
    case ColumnAuthor:
        return tr("author");
    case ColumnOrderBy:
        return tr("orderBy");
    case ColumnVersion:
        return tr("version");
    case ColumnTempo:
        return tr("tempo");
    case ColumnPrice:
        return tr("price");
    case ColumnPriceForSession:
        return tr("priceForSession");
    case ColumnHasInfo:
        return tr("hasInfo");
    case ColumnTags:
        return tr("tags");
    case ColumnDELETED:
        return tr("DELETED");
    case ColumnDifficulty:
        return tr("difficulty");
    case ColumnSample:
        return tr("sample");
    case ColumnAudioPreview1Name:
        return tr("audioPreview1Name");
    case ColumnAudioPreview2Name:
        return tr("audioPreview2Name");
    case ColumnBeatSchool:
        return tr("beatSchool");
    case ColumnEasyPlay:
        return tr("easyPlay");
    }

    Q_UNREACHABLE();
}
