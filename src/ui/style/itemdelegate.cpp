#include "itemdelegate.h"
#include <QAbstractItemView>
#include <QHelpEvent>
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
