#include "itemdelegate.h"
#include <QAbstractItemView>
#include <QHelpEvent>
#include <QToolTip>

bool ItemDelegate::helpEvent(QHelpEvent *event, QAbstractItemView *view,
                             const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if (event->type() != QEvent::ToolTip)
        return QStyledItemDelegate::helpEvent(event, view, option, index);

    QStyleOptionViewItem item(option);
    initStyleOption(&item, index);
    item.rect = view->visualRect(index);
    const auto *style = view->style();
    const auto textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &item, view);
    // Fusion adds this padding on both sides when drawing the text.
    const int padding = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &item, view) + 1;
    const int width = textRect.width() - 2 * padding;
    if (item.text.isEmpty() || item.fontMetrics.horizontalAdvance(item.text) <= width) {
        QToolTip::hideText();
        event->ignore();
        return false;
    }

    const auto detail = index.data(Qt::ToolTipRole).toString();
    QToolTip::showText(event->globalPos(), detail.isEmpty() ? item.text : detail,
                       view->viewport(), item.rect);
    return true;
}
