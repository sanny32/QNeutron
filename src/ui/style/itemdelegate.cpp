#include "itemdelegate.h"
#include <QAbstractItemView>
#include <QHelpEvent>
#include <QHeaderView>
#include <QTableView>
#include <QPainter>
#include <QToolTip>

ItemDelegate::ItemDelegate(QAbstractItemView *view) : QStyledItemDelegate(view)
{
    view->setMouseTracking(true);
    connect(view, &QAbstractItemView::viewportEntered, this, [] { QToolTip::hideText(); });
}

bool ItemDelegate::helpEvent(QHelpEvent *event, QAbstractItemView *view,
                             const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if (event->type() != QEvent::ToolTip)
        return QStyledItemDelegate::helpEvent(event, view, option, index);

    const auto rect = view->visualRect(index).intersected(view->viewport()->rect());
    if (!index.isValid() || !rect.contains(event->pos()) || view->indexAt(event->pos()) != index) {
        QToolTip::hideText();
        event->ignore();
        return false;
    }

    const auto description = index.data(DescriptionRole).toString();
    if (!description.isEmpty()) {
        QToolTip::showText(event->globalPos(), description, view->viewport(), rect);
        return true;
    }

    QStyleOptionViewItem item(option);
    initStyleOption(&item, index);
    item.rect = view->visualRect(index);
    item.widget = view;
    item.textElideMode = view->textElideMode();
    const auto *style = view->style();
    const auto textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &item, view);
    // Fusion adds this padding on both sides when drawing the text.
    const int padding = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &item, view) + 1;
    const int width = textRect.width() - 2 * padding;
    if (item.text.isEmpty() || item.fontMetrics.elidedText(item.text, item.textElideMode, width) == item.text) {
        QToolTip::hideText();
        event->ignore();
        return false;
    }

    const auto detail = index.data(Qt::ToolTipRole).toString();
    QToolTip::showText(event->globalPos(), detail.isEmpty() ? item.text : detail,
                       view->viewport(), rect);
    return true;
}

namespace {
class RowDelegate : public ItemDelegate
{
public:
    using ItemDelegate::ItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem item(option);
        if (index.column() == 1 && index.data(Qt::UserRole).toBool())
            item.palette.setColor(QPalette::Text, option.palette.color(QPalette::Link));
        ItemDelegate::paint(painter, item, index);
        painter->fillRect(option.rect.left(), option.rect.bottom(), option.rect.width(), 1,
                          option.palette.color(QPalette::Mid));
    }
};

}

void setupTable(QTableView *view)
{
    view->setFrameShape(QFrame::NoFrame);
    view->setShowGrid(false);
    view->setItemDelegate(new RowDelegate(view));
    view->setIconSize({14, 14});
    auto font = view->font();
    font.setBold(true);
    view->horizontalHeader()->setFont(font);
    view->horizontalHeader()->setHighlightSections(false);
    view->verticalHeader()->hide();
    view->verticalHeader()->setMinimumSectionSize(20);
    view->verticalHeader()->setDefaultSectionSize(24);
    view->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    view->horizontalHeader()->setStretchLastSection(true);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setWordWrap(false);
}
