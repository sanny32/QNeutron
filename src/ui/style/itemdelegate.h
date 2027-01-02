#pragma once

#include <QStyledItemDelegate>

class ItemDelegate : public QStyledItemDelegate
{
public:
    static constexpr int DescriptionRole = Qt::UserRole + 1;

    explicit ItemDelegate(QAbstractItemView *view);

    bool helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option,
                   const QModelIndex &index) override;
};

class QTableView;
void setupTable(QTableView *view);
