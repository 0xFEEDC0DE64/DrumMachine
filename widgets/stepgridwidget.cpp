#include "stepgridwidget.h"
#include "stepsequencer.h"
#include <QHeaderView>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QFileInfo>
#include <QPointer>
#include <QScrollBar>
#include <algorithm>

StepGridModel::StepGridModel(QObject *parent) :
    QAbstractTableModel{parent},
    m_steps(16, 0)
{
    setFiles({});
}

bool StepGridModel::step(int row, int column) const
{
    return row >= 0 && row < 24 && column >= 0 && column < m_length && (m_steps[column] & (1u << row));
}

QVariant StepGridModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};
    if (role == Qt::CheckStateRole)
        return step(index.row(), index.column()) ? Qt::Checked : Qt::Unchecked;
    if (role == Qt::ToolTipRole)
        return tr("%1 — step %2\nClick or drag to draw; right-drag to erase. Space toggles the focused step.").arg(m_names[index.row()]).arg(index.column() + 1);
    return {};
}

QVariant StepGridModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Vertical && section >= 0 && section < 24)
    {
        if (role == Qt::DisplayRole)
            return QStringLiteral("%1  %2").arg(section + 1, 2).arg(m_names[section]);
        if (role == Qt::ToolTipRole)
            return m_names[section] + tr("\nClick to audition this sample");
        if (role == Qt::ForegroundRole)
            return m_colors[section];
    }
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole)
        return section % 4 == 0 ? QStringLiteral("%1.%2").arg(section / 16 + 1).arg(section % 16 / 4 + 1) : QString::number(section % 4 + 1);
    return {};
}

Qt::ItemFlags StepGridModel::flags(const QModelIndex &i) const
{
    return i.isValid() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::NoItemFlags;
}

void StepGridModel::setFiles(const std::optional<std::array<drumpad_presets::File, 24>> &files)
{
    for (int i = 0; i < 24; ++i)
    {
        m_names[i] = files ? files->at(i).filename.value_or(tr("Empty pad")) : tr("Pad %1").arg(i + 1);
        const auto color = files ? files->at(i).color.value_or(QString{}) : QString{};
        m_colors[i] = color == "purple" ? QColor("#bf7de8") : color == "red"  ? QColor("#ee7772")
                                                          : color == "yellow" ? QColor("#d8b64e")
                                                          : color == "green"  ? QColor("#6bbd83")
                                                          : color == "blue"   ? QColor("#6ba5e8")
                                                                              : QColor("#a6a6b0");
    }
    emit headerDataChanged(Qt::Vertical, 0, 23);
    emit dataChanged(index(0, 0), index(23, m_length - 1));
}

void StepGridModel::setPattern(QVector<quint32> steps, int length)
{
    beginResetModel();
    m_length = std::clamp(length, 1, StepSequencer::MaxSteps);
    m_steps = std::move(steps);
    m_steps.resize(std::clamp(m_steps.size(), m_length, StepSequencer::MaxSteps));
    m_playhead = -1;
    endResetModel();
}

void StepGridModel::setLength(int length)
{
    if (length == m_length)
        return;
    setPattern(m_steps, length);
    emit edited();
}

void StepGridModel::setStep(int row, int column, bool enabled)
{
    if (row < 0 || row >= 24 || column < 0 || column >= m_length || step(row, column) == enabled)
        return;
    if (enabled)
        m_steps[column] |= 1u << row;
    else
        m_steps[column] &= ~(1u << row);
    emit dataChanged(index(row, column), index(row, column));
    emit edited();
}

void StepGridModel::setPlayhead(int step)
{
    if (step == m_playhead)
        return;
    const int previous = m_playhead;
    m_playhead = step;
    if (previous >= 0 && previous < m_length)
    {
        emit dataChanged(index(0, previous), index(23, previous));
        emit headerDataChanged(Qt::Horizontal, previous, previous);
    }
    if (step >= 0 && step < m_length)
    {
        emit dataChanged(index(0, step), index(23, step));
        emit headerDataChanged(Qt::Horizontal, step, step);
    }
}

namespace
{
// Child widgets live in the header viewport, so controls stay beside their sample
// while the step columns scroll independently. One existing meter consumes each peak source.
class ChannelHeader : public QHeaderView
{
public:
    explicit ChannelHeader(QWidget *parent) :
        QHeaderView{Qt::Vertical, parent}
    {
        connect(this, &QHeaderView::geometriesChanged, this, &ChannelHeader::positionControls);
        connect(this, &QHeaderView::sectionResized, this, &ChannelHeader::positionControls);
        connect(this, &QHeaderView::sectionCountChanged, this, &ChannelHeader::positionControls);
    }

    void setControls(const std::array<QWidget *, 24> &controls)
    {
        for (int i = 0; i < 24; ++i)
        {
            m_controls[i] = controls[i];
            if (controls[i])
                controls[i]->setParent(viewport());
        }
        positionControls();
    }

    int controlsWidth() const
    {
        return m_controls[0] ? m_controls[0]->sizeHint().width() + 4 : 0;
    }

protected:
    void paintSection(QPainter *p, const QRect &rect, int section) const override
    {
        QHeaderView::paintSection(p, rect.adjusted(0, 0, -controlsWidth(), 0), section);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QHeaderView::resizeEvent(event);
        positionControls();
    }

    void scrollContentsBy(int dx, int dy) override
    {
        QHeaderView::scrollContentsBy(dx, dy);
        positionControls();
    }

public:
    void positionControls()
    {
        for (int i = 0; i < 24; ++i)
            if (auto *control = m_controls[i].data())
            {
                const int y = sectionViewportPosition(i);
                control->setGeometry(viewport()->width() - controlsWidth() + 2, y, controlsWidth() - 4, sectionSize(i));
                control->setVisible(i < count()); // The viewport clips offscreen rows; MIDI stays active.
            }
    }

private:
    std::array<QPointer<QWidget>, 24> m_controls;
};

class StepHeader : public QHeaderView
{
public:
    StepHeader(StepGridModel &model, QWidget *parent) :
        QHeaderView{Qt::Horizontal, parent},
        m_model{model}
    {
    }

protected:
    void paintSection(QPainter *p, const QRect &rect, int section) const override
    {
        QHeaderView::paintSection(p, rect, section);
        if (section != m_model.playhead())
            return;
        p->save();
        p->setPen(Qt::NoPen);
        p->setBrush(QColor("#e5bf57"));
        const int x = rect.center().x(), y = rect.bottom();
        p->drawPolygon(QPolygon({QPoint(x - 5, y - 5), QPoint(x + 5, y - 5), QPoint(x, y)}));
        p->restore();
    }

private:
    StepGridModel &m_model;
};

class StepDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override
    {
        const auto &m = *static_cast<const StepGridModel *>(i.model());
        p->save();
        const bool current = i.column() == m.playhead();
        p->fillRect(o.rect, current ? QColor("#52616a") : QColor("#24262b"));
        QColor color = m.step(i.row(), i.column()) ? m.rowColor(i.row()) : ((i.column() / 4) % 2 ? QColor("#464950") : QColor("#35383f"));
        p->setPen(Qt::NoPen);
        p->setBrush(color);
        p->drawRoundedRect(o.rect.adjusted(3, 4, -3, -4), 3, 3);
        if (i.column() % 4 == 0)
        {
            p->setPen(QColor("#73767c"));
            p->drawLine(o.rect.topLeft(), o.rect.bottomLeft());
        }
        if (current)
        {
            p->setPen(QColor("#e8e4bc"));
            p->drawLine(o.rect.topLeft(), o.rect.topRight());
        }
        if (o.state & QStyle::State_HasFocus)
        {
            p->setPen(Qt::white);
            p->setBrush(Qt::NoBrush);
            p->drawRect(o.rect.adjusted(1, 1, -2, -2));
        }
        p->restore();
    }
};
}

StepGridWidget::StepGridWidget(QWidget *parent) :
    QTableView{parent},
    m_model{this}
{
    setModel(&m_model);
    setItemDelegate(new StepDelegate{this});
    setHorizontalHeader(new StepHeader{m_model, this});
    setVerticalHeader(new ChannelHeader{this});
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this]
            {
                static_cast<ChannelHeader *>(verticalHeader())->positionControls();
            });
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    setShowGrid(false);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    horizontalHeader()->setMinimumSectionSize(24);
    horizontalHeader()->setDefaultSectionSize(30);
    verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    verticalHeader()->setDefaultSectionSize(27);
    verticalHeader()->setTextElideMode(Qt::ElideMiddle);
    const auto fitNames = [this]
    {
        int width = 0;
        const QFontMetrics metrics{verticalHeader()->font()};
        for (int row = 0; row < m_model.rowCount(); ++row)
            width = std::max(width, metrics.horizontalAdvance(m_model.headerData(row, Qt::Vertical, Qt::DisplayRole).toString()));
        verticalHeader()->setFixedWidth(std::clamp(width + 20, 45, 220) + static_cast<ChannelHeader *>(verticalHeader())->controlsWidth());
    };
    connect(&m_model, &QAbstractItemModel::headerDataChanged, this,
            [fitNames](Qt::Orientation orientation, int, int)
            {
                if (orientation == Qt::Vertical)
                    fitNames();
            });
    fitNames();
    verticalHeader()->setSectionsClickable(true);
    horizontalHeader()->setSectionsClickable(true);
    connect(verticalHeader(), &QHeaderView::sectionClicked, this, &StepGridWidget::audition);
    connect(horizontalHeader(), &QHeaderView::sectionClicked, this, &StepGridWidget::seekRequested);
}

void StepGridWidget::setChannelControls(const std::array<QWidget *, 24> &controls)
{
    static_cast<ChannelHeader *>(verticalHeader())->setControls(controls);
    // Recalculate the name width plus the fixed compact controls.
    m_model.headerDataChanged(Qt::Vertical, 0, 23);
}

void StepGridWidget::paintStep(const QPoint &p)
{
    const auto i = indexAt(p);
    if (!i.isValid())
        return;
    setCurrentIndex(i);
    m_model.setStep(i.row(), i.column(), m_paintValue);
}

void StepGridWidget::mousePressEvent(QMouseEvent *e)
{
    const auto i = indexAt(e->pos());
    if (i.isValid() && (e->button() == Qt::LeftButton || e->button() == Qt::RightButton))
    {
        m_painting = true;
        m_paintValue = e->button() == Qt::LeftButton && !m_model.step(i.row(), i.column());
        paintStep(e->pos());
        e->accept();
        return;
    }
    QTableView::mousePressEvent(e);
}

void StepGridWidget::mouseMoveEvent(QMouseEvent *e)
{
    if (m_painting)
        paintStep(e->pos());
    else
        QTableView::mouseMoveEvent(e);
}

void StepGridWidget::mouseReleaseEvent(QMouseEvent *e)
{
    m_painting = false;
    QTableView::mouseReleaseEvent(e);
}

void StepGridWidget::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Space && currentIndex().isValid())
    {
        const auto i = currentIndex();
        m_model.setStep(i.row(), i.column(), !m_model.step(i.row(), i.column()));
        e->accept();
    }
    else
        QTableView::keyPressEvent(e);
}
