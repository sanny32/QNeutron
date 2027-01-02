#pragma once

#include <QFile>
#include <QFileDialog>
#include <QMessageBox>

inline QString chooseCsvPath(QWidget *view, const QString &title, const QString &suggestedName)
{
    QFileDialog dialog(view, title, {}, "CSV files (*.csv)");
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix("csv");
    dialog.selectFile(suggestedName);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    const auto path = dialog.selectedFiles().first();
    auto *root = view->window();
    while (root->parentWidget())
        root = root->parentWidget()->window();
    for (auto *file : root->findChildren<QFile *>("activeLogFile")) {
        if (file->isOpen() && QFileInfo(*file) == QFileInfo(path)) {
            QMessageBox::warning(view, title, "This file is already being recorded. Choose another file.");
            return {};
        }
    }
    return path;
}
