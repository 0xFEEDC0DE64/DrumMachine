#pragma once

#include <QAbstractTableModel>
#include "loopstationpresets.h"

class LoopStationFilesModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    using QAbstractTableModel::QAbstractTableModel;
    void setPreset(const loopstation_presets::Preset &preset);
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    QString m_presetId;
    std::optional<std::array<QString, 48>> m_pads;
};
