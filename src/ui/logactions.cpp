#include "dialogs/dialoglayout.h"
#include "logactions.h"
#include <QtWidgets>
#include <algorithm>

namespace {
QString frameHex(QTableWidget *view, int row)
{
    const auto *cell = view->item(row, 0);
    return cell ? QString::fromLatin1(cell->data(Qt::UserRole).toByteArray().toHex(' ').toUpper()) : QString();
}

QByteArray csvLine(QStringList fields)
{
    for (auto &field : fields) {
        if (field.contains(',') || field.contains('"') || field.contains('\r') || field.contains('\n')) {
            field.replace('"', "\"\"");
            field = '"' + field + '"';
        }
    }
    return fields.join(',').toUtf8() + "\r\n";
}

QByteArray csvHeader(QTableWidget *view, bool traffic)
{
    QStringList headers;
    for (int col = 0; col < view->columnCount(); ++col)
        headers.append(view->horizontalHeaderItem(col)->text());
    if (traffic)
        headers.append("HEX");
    return QByteArray::fromHex("EFBBBF") + csvLine(headers);
}

QByteArray csvRow(QTableWidget *view, bool traffic, int row)
{
    QStringList fields;
    for (int col = 0; col < view->columnCount(); ++col)
        fields.append(view->item(row, col)->text());
    if (traffic)
        fields.append(frameHex(view, row));
    return csvLine(fields);
}

QString choosePath(QTableWidget *view, const QString &title, bool recording)
{
    QFileDialog dialog(view, title, {}, "CSV files (*.csv)");
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix("csv");
    const auto prefix = view->objectName() + (recording ? "_live_" : "_");
    dialog.selectFile(prefix + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz") + ".csv");
    if (dialog.exec() != QDialog::Accepted)
        return {};
    const auto path = dialog.selectedFiles().first();
    for (auto *file : view->window()->findChildren<QFile *>("activeLogFile")) {
        if (file->isOpen() && QFileInfo(*file) == QFileInfo(path)) {
            QMessageBox::warning(view, title, "This file is already being recorded. Choose another file.");
            return {};
        }
    }
    return path;
}

void saveLog(QTableWidget *view, bool traffic)
{
    // Capture the current rows before new frames can displace them while choosing a path.
    auto data = csvHeader(view, traffic);
    for (int row = 0; row < view->rowCount(); ++row)
        data += csvRow(view, traffic, row);
    const auto title = traffic ? QStringLiteral("Save traffic log") : QStringLiteral("Save events log");
    const auto path = choosePath(view, title, false);
    if (path.isEmpty())
        return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        QMessageBox::critical(view, title, file.errorString());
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
    auto *layout = new QVBoxLayout;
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
    DialogLayout::setup(&dialog, layout, buttons);
    dialog.resize(540, 360);
    dialog.exec();
}
}

LogActions::LogActions(QTableWidget *view, QTabWidget *tabs, bool traffic)
    : QObject(view), _view(view), _tabs(tabs), _traffic(traffic),
      _title(tabs->tabText(tabs->indexOf(view))), _file(this)
{
    _file.setObjectName("activeLogFile");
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
    auto *save = view->addAction("Save log as…", view, [view, traffic] { saveLog(view, traffic); });
    save->setObjectName("saveLog");
    auto updateSave = [view, save] { save->setEnabled(view->rowCount() > 0); };
    QObject::connect(view->model(), &QAbstractItemModel::rowsInserted, view, updateSave);
    QObject::connect(view->model(), &QAbstractItemModel::rowsRemoved, view, updateSave);
    updateSave();
    _record = view->addAction("Start recording…", this, &LogActions::toggleRecording);
    _record->setObjectName("recordLog");
    view->addAction("Clear log", view, [view] {
        if (view->rowCount() && QMessageBox::question(view, "Clear log", "Clear all entries in this log?",
                                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                                    == QMessageBox::Yes)
            view->setRowCount(0);
    })->setObjectName("clearLog");
}

void LogActions::toggleRecording()
{
    if (_file.isOpen()) {
        _file.close();
        updateRecording();
        return;
    }
    const auto title = "Record " + _title;
    const auto path = choosePath(_view, title, true);
    if (path.isEmpty())
        return;
    _file.setFileName(path);
    if (!_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::critical(_view, title, _file.errorString());
        return;
    }
    write(csvHeader(_view, _traffic));
    updateRecording();
}

void LogActions::updateRecording()
{
    const bool active = _file.isOpen();
    _record->setText(active ? "Stop recording" : "Start recording…");
    _tabs->setTabText(_tabs->indexOf(_view), active ? _title + " • REC" : _title);
}

void LogActions::recordLastRow()
{
    if (_file.isOpen())
        write(csvRow(_view, _traffic, _view->rowCount() - 1));
}

void LogActions::write(const QByteArray &data)
{
    if (_file.write(data) == data.size() && _file.flush())
        return;
    const auto error = _file.fileName() + "\n" + _file.errorString();
    _file.close();
    updateRecording();
    // Avoid a nested event loop in a frame callback.
    auto *alert = new QMessageBox(QMessageBox::Critical, _title + " recording stopped", error,
                                  QMessageBox::Ok, _view);
    alert->setAttribute(Qt::WA_DeleteOnClose);
    alert->setTextFormat(Qt::PlainText);
    alert->open();
}
