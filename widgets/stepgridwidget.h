#pragma once
#include <QTableView>
#include <QAbstractTableModel>
#include <QColor>
#include <array>
#include "drumpadpresets.h"

class StepGridModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    explicit StepGridModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : 24;
    }

    int columnCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : m_length;
    }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    void setFiles(const std::optional<std::array<drumpad_presets::File, 24>> &files);
    void setPattern(QVector<quint32> steps, int length);
    void setLength(int length);
    void setStep(int row, int column, bool enabled);
    bool step(int row, int column) const;

    const QVector<quint32> &steps() const
    {
        return m_steps;
    }

    int length() const
    {
        return m_length;
    }

    int playhead() const
    {
        return m_playhead;
    }

    void setPlayhead(int step);

    QColor rowColor(int row) const
    {
        return m_colors.at(row);
    }

signals:
    void edited();

private:
    QVector<quint32> m_steps;
    int m_length{16}, m_playhead{-1};
    std::array<QString, 24> m_names;
    std::array<QColor, 24> m_colors;
};

class StepGridWidget : public QTableView
{
    Q_OBJECT
public:
    explicit StepGridWidget(QWidget *parent = nullptr);
    void setChannelControls(const std::array<QWidget *, 24> &controls);

    StepGridModel &gridModel()
    {
        return m_model;
    }

signals:
    void audition(int row);
    void seekRequested(int step);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void paintStep(const QPoint &position);
    StepGridModel m_model;
    bool m_painting{}, m_paintValue{};
};
