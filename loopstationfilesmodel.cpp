#include "loopstationfilesmodel.h"

namespace
{
enum
{
    ColumnFilename,
    ColumnType,
    ColumnSide,
    ColumnPad,
    NumberOfColumns
};
}

void LoopStationFilesModel::setPreset(const loopstation_presets::Preset &preset)
{
    beginResetModel();
    m_presetId = preset.id.value_or(QString{});
    m_pads = preset.pads;
    endResetModel();
}

int LoopStationFilesModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() || !m_pads ? 0 : int(m_pads->size());
}

int LoopStationFilesModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : NumberOfColumns;
}

QVariant LoopStationFilesModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rowCount() || (role != Qt::DisplayRole && role != Qt::EditRole))
        return {};

    switch (index.column())
    {
    case ColumnFilename:
        return m_presetId.isEmpty() ? QVariant{} : QStringLiteral("%1_%2.wav").arg(m_presetId).arg(index.row() + 1, 2, 10, QLatin1Char('0'));
    case ColumnType:
        return m_pads->at(index.row());
    case ColumnSide:
        return index.row() < 24 ? tr("Left") : tr("Right");
    case ColumnPad:
        return index.row() % 24 + 1;
    default:
        return {};
    }
}

QVariant LoopStationFilesModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || (role != Qt::DisplayRole && role != Qt::EditRole))
        return {};
    switch (section)
    {
    case ColumnFilename:
        return tr("filename");
    case ColumnType:
        return tr("type");
    case ColumnSide:
        return tr("side");
    case ColumnPad:
        return tr("pad");
    default:
        return {};
    }
}
