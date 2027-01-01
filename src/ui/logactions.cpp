#include "logactions.h"
#include <QtWidgets>
#include <algorithm>

namespace {
QString frameHex(QTableWidget *view, int row)
{
    const auto *cell = view->item(row, 0);
    return cell ? QString::fromLatin1(cell->data(Qt::UserRole).toByteArray().toHex(' ').toUpper()) : QString();
}

void copyRows(QTableWidget *view, bool hex)
{
    auto rows = view->selectionModel()->selectedRows();
    std::sort(rows.begin(), rows.end());
    QStringList lines;
    for (const auto &index : rows) {
        if (hex) {
            const auto frame = frameHex(view, index.row());
            if (!frame.isEmpty())
                lines.append(frame);
        } else {
            QStringList fields;
            for (int col = 0; col < view->columnCount(); ++col)
                fields.append(index.siblingAtColumn(col).data().toString());
            lines.append(fields.join('\t'));
        }
    }
    if (!lines.isEmpty())
        QApplication::clipboard()->setText(lines.join('\n'));
}

void showFrame(QTableWidget *view, int row)
{
    const auto hex = frameHex(view, row);
    if (hex.isEmpty())
        return;
    QDialog dialog(view);
    dialog.setWindowTitle("Frame details");
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);
    for (int col = 0; col < view->columnCount(); ++col) {
        const auto text = view->item(row, col)->text();
        if (text.isEmpty())
            continue;
        auto *label = new QLabel(text);
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);
        form->addRow(view->horizontalHeaderItem(col)->text(), label);
    }
    auto *bytes = new QPlainTextEdit(hex);
    bytes->setReadOnly(true);
    bytes->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(bytes);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto *copy = buttons->addButton("Copy HEX", QDialogButtonBox::ActionRole);
    QObject::connect(copy, &QPushButton::clicked, &dialog, [hex] { QApplication::clipboard()->setText(hex); });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(540, 360);
    dialog.exec();
}
}

void LogActions::install(QTableWidget *view, bool traffic)
{
    view->setContextMenuPolicy(Qt::ActionsContextMenu);
    auto *copy = view->addAction("Copy rows", QKeySequence::Copy, view, [view] { copyRows(view, false); });
    copy->setShortcutContext(Qt::WidgetShortcut);
    copy->setObjectName("copyRows");
    QAction *hex = nullptr;
    QAction *details = nullptr;
    if (traffic) {
        hex = view->addAction("Copy HEX", view, [view] { copyRows(view, true); });
        hex->setObjectName("copyHex");
        details = view->addAction("Frame details…", view, [view] {
            const auto rows = view->selectionModel()->selectedRows();
            if (rows.size() == 1)
                showFrame(view, rows.first().row());
        });
        QObject::connect(view, &QTableWidget::cellDoubleClicked, view, [view](int row) { showFrame(view, row); });
    }
    auto update = [view, copy, hex, details] {
        const auto rows = view->selectionModel()->selectedRows();
        copy->setEnabled(!rows.isEmpty());
        if (hex) {
            const bool hasFrame = std::any_of(rows.begin(), rows.end(), [](const QModelIndex &index) {
                return !index.data(Qt::UserRole).toByteArray().isEmpty();
            });
            hex->setEnabled(hasFrame);
            details->setEnabled(hasFrame && rows.size() == 1);
        }
    };
    QObject::connect(view, &QTableWidget::itemSelectionChanged, view, update);
    update();
    view->addAction("Clear log", view, [view] {
        if (view->rowCount() && QMessageBox::question(view, "Clear log", "Clear all entries in this log?",
                                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                                    == QMessageBox::Yes)
            view->setRowCount(0);
    })->setObjectName("clearLog");
}
