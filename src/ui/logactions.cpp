#include "dialogs/csvfiledialog.h"
#include "dialogs/dialoglayout.h"
#include "logactions.h"
#include "appicons.h"
#include "data/csvreader.h"
#include "style/itemdelegate.h"
#include "style/appstyle.h"
#include <QtWidgets>
#include <algorithm>

namespace {
constexpr int frameRole = Qt::UserRole + 2;
constexpr int serialRole = Qt::UserRole + 3;
const QStringList trafficHeaders{"Time", "RX/TX", "Format", "ASDU", "CA", "Summary"};
const QStringList eventHeaders{"Time", "Event"};

QString frameHex(QTableView *view, int row)
{
    const auto cell = view->model()->index(row, 0);
    return QString::fromLatin1(cell.data(Qt::UserRole).toByteArray().toHex(' ').toUpper());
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

QByteArray csvHeader(QTableView *view, bool traffic)
{
    QStringList headers;
    for (int col = 0; col < view->model()->columnCount(); ++col)
        headers.append(view->model()->headerData(col, Qt::Horizontal).toString());
    if (traffic)
        headers.append("HEX");
    return QByteArray::fromHex("EFBBBF") + csvLine(headers);
}

QByteArray csvRow(QTableView *view, bool traffic, int row)
{
    QStringList fields;
    for (int col = 0; col < view->model()->columnCount(); ++col)
        fields.append(view->model()->index(row, col).data().toString());
    if (traffic)
        fields.append(frameHex(view, row));
    return csvLine(fields);
}

QString choosePath(QTableView *view, const QString &title, bool recording)
{
    const auto prefix = view->objectName().section("Window", 0, 0) + (recording ? "_live_" : "_");
    return chooseCsvPath(view, title, prefix + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz") + ".csv");
}

void saveLog(QTableView *view, bool traffic)
{
    // Capture the current rows before new frames can displace them while choosing a path.
    auto data = csvHeader(view, traffic);
    for (int row = 0; row < view->model()->rowCount(); ++row)
        if (!view->isRowHidden(row))
            data += csvRow(view, traffic, row);
    const auto title = traffic ? QStringLiteral("Save traffic log") : QStringLiteral("Save events log");
    const auto path = choosePath(view, title, false);
    if (path.isEmpty())
        return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        QMessageBox::critical(view, title, file.errorString());
}

void copyRows(QTableView *view, bool hex)
{
    auto rows = view->selectionModel()->selectedRows();
    std::sort(rows.begin(), rows.end());
    QStringList lines;
    for (const auto &index : rows) {
        if (view->isRowHidden(index.row()))
            continue;
        if (hex) {
            const auto frame = frameHex(view, index.row());
            if (!frame.isEmpty())
                lines.append(frame);
        } else {
            QStringList fields;
            for (int col = 0; col < view->model()->columnCount(); ++col)
                fields.append(index.siblingAtColumn(col).data().toString());
            lines.append(fields.join('\t'));
        }
    }
    if (!lines.isEmpty())
        QApplication::clipboard()->setText(lines.join('\n'));
}

void showFrame(QTableView *view, int row)
{
    const auto hex = frameHex(view, row);
    if (hex.isEmpty())
        return;
    QDialog dialog(view);
    dialog.setWindowTitle("Frame details");
    auto *layout = new QVBoxLayout;
    auto *form = new QFormLayout;
    layout->addLayout(form);
    for (int col = 0; col < view->model()->columnCount(); ++col) {
        const auto text = view->model()->index(row, col).data().toString();
        if (text.isEmpty())
            continue;
        auto *label = new QLabel(text);
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);
        form->addRow(view->model()->headerData(col, Qt::Horizontal).toString(), label);
    }
    auto *bytes = new QPlainTextEdit(hex);
    bytes->setReadOnly(true);
    bytes->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    auto *tree = new QTreeWidget;
    tree->setHeaderLabels({"Field", "Value"});
    tree->setColumnWidth(0, 210);
    tree->setAlternatingRowColors(true);
    ConnectionSettings settings;
    const auto cell = view->model()->index(row, 0);
    const auto serial = cell.data(serialRole);
    if (serial.isValid()) {
        settings.serial = true;
        settings.line = serial.value<QIec101Parameters>();
    }
    QList<TrafficDecoder::Field> fields;
    TrafficDecoder::decode(cell.data(Qt::UserRole).toByteArray(), settings, &fields);
    auto populate = [](auto &self, QTreeWidgetItem *parent, const QList<TrafficDecoder::Field> &fields) -> void {
        for (const auto &field : fields) {
            auto *item = new QTreeWidgetItem(parent, {field.name, field.value});
            item->setData(0, Qt::UserRole, field.offset);
            item->setData(1, Qt::UserRole, field.size);
            self(self, item, field.children);
        }
    };
    populate(populate, tree->invisibleRootItem(), fields);
    tree->expandAll();
    QObject::connect(tree, &QTreeWidget::currentItemChanged, bytes, [bytes](QTreeWidgetItem *item) {
        if (!item)
            return;
        const int start = item->data(0, Qt::UserRole).toInt() * 3;
        const int count = item->data(1, Qt::UserRole).toInt();
        QTextEdit::ExtraSelection mark;
        mark.cursor = bytes->textCursor();
        if (count <= 0) {
            bytes->setExtraSelections({});
            return;
        }
        mark.cursor.setPosition(start);
        bytes->setTextCursor(mark.cursor);
        mark.cursor.setPosition(start + count * 3 - 1, QTextCursor::KeepAnchor);
        mark.format.setBackground(bytes->palette().highlight());
        mark.format.setForeground(bytes->palette().highlightedText());
        bytes->setExtraSelections({mark});
    });
    tree->setCurrentItem(tree->topLevelItem(0));
    auto *split = new QSplitter(Qt::Vertical);
    split->addWidget(tree);
    split->addWidget(bytes);
    split->setSizes({290, 100});
    layout->addWidget(split, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto *copy = buttons->addButton("Copy HEX", QDialogButtonBox::ActionRole);
    QObject::connect(copy, &QPushButton::clicked, &dialog, [hex] { QApplication::clipboard()->setText(hex); });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    DialogLayout::setup(&dialog, layout, buttons);
    dialog.resize(670, 620);
    dialog.exec();
}

QAction *setupLogActions(QTableView *view, bool traffic)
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
    QObject::connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, view, update);
    update();
    auto *save = view->addAction(AppIcons::icon("save"), "Save log as…", view, [view, traffic] { saveLog(view, traffic); });
    save->setObjectName("saveLog");
    auto updateSave = [view, save] { save->setEnabled(view->model()->rowCount() > 0); };
    QObject::connect(view->model(), &QAbstractItemModel::rowsInserted, view, updateSave);
    QObject::connect(view->model(), &QAbstractItemModel::rowsRemoved, view, updateSave);
    updateSave();
    return save;
}
}

LogActions::LogActions(QTabWidget *tabs, bool traffic)
    : QWidget(tabs), _view(new QTableWidget(this)), _tabs(tabs), _traffic(traffic),
      _title(traffic ? "Traffic" : "Events"), _file(this)
{
    auto *view = _view;
    const auto &headers = traffic ? trafficHeaders : eventHeaders;
    view->setColumnCount(headers.size());
    view->setHorizontalHeaderLabels(headers);
    view->setObjectName(_title.toLower());
    setupTable(view);
    view->setColumnWidth(0, 150);
    if (traffic) {
        view->setColumnWidth(1, 85);
        view->setColumnWidth(3, 172);
        view->setColumnWidth(4, 76);
        view->verticalHeader()->setDefaultSectionSize(27);
    }
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setupFilters();
    layout->addWidget(view);
    if (tabs) {
        tabs->addTab(this, _title);
        applyLimits();
        _file.setObjectName("activeLogFile");
    }
    setupLogActions(view, traffic);
    if (traffic)
        connect(view, &QTableWidget::cellDoubleClicked, view, [view](int row) { showFrame(view, row); });
    if (!tabs)
        return;
    view->addAction(AppIcons::icon("settings"), "Log settings…", this, &LogActions::configure)->setObjectName("logSettings");
    _record = view->addAction(AppIcons::icon("record"), "Start recording…", this, &LogActions::toggleRecording);
    _record->setObjectName("recordLog");
    view->addAction(AppIcons::icon("clear"), "Clear log", this, [this, view] {
        if (!empty() && QMessageBox::question(activeView(), "Clear log", "Clear all entries in this log?",
                                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                                    == QMessageBox::Yes) {
            _pending.clear();
            view->setRowCount(0);
        }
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
    const auto path = choosePath(activeView(), title, true);
    if (path.isEmpty())
        return;
    _path = path;
    _part = 0;
    _file.setFileName(path);
    if (!_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::critical(activeView(), title, _file.errorString());
        return;
    }
    write(csvHeader(_view, _traffic));
    updateRecording();
}

void LogActions::updateRecording()
{
    const bool active = _file.isOpen();
    _record->setIcon(AppIcons::icon(active ? "stop" : "record"));
    _record->setText(active ? "Stop recording" : "Start recording…");
    updateTab();
}

void LogActions::updateTab()
{
    QString text = _title;
    if (_file.isOpen())
        text += " • REC";
    if (_paused)
        text += " • Paused";
    _tabs->setTabText(_tabs->indexOf(this), text);
}

void LogActions::write(const QByteArray &data)
{
    if (_file.write(data) == data.size() && _file.flush())
        return;
    recordingError();
}

void LogActions::recordingError()
{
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

void LogActions::setupFilters()
{
    _filtersAction = _view->addAction("Filters…", QKeySequence::Find, this, &LogActions::editFilters);
    _filtersAction->setShortcutContext(Qt::WidgetShortcut);
    _filtersAction->setObjectName("logFilters");
    if (!_tabs)
        return;

    auto *pause = _view->addAction(AppIcons::icon("pause"), "Pause");
    _pause = pause;
    connect(pause, &QAction::toggled, this, [this, pause](bool checked) {
        _paused = checked;
        updateTab();
        pause->setIcon(AppIcons::icon(checked ? "resume" : "pause"));
        pause->setText(checked ? "Resume" : "Pause");
        if (!checked) {
            _view->setUpdatesEnabled(false);
            for (const auto &entry : std::as_const(_pending))
                display(entry);
            _pending.clear();
            _view->setUpdatesEnabled(true);
        }
    });
    pause->setObjectName("pauseLog");
    pause->setCheckable(true);

    if (_tabs->cornerWidget())
        return;
    auto *corner = new QWidget;
    auto *layout = new QHBoxLayout(corner);
    layout->setContentsMargins(4, 3, 6, 5);
    auto *button = new QToolButton;
    button->setObjectName("openLogWindow");
    button->setIcon(AppIcons::icon("open-window"));
    button->setIconSize({18, 18});
    button->setFixedSize(24, 24);
    button->setAutoRaise(true);
    button->setToolTip("Open log in a separate window");
    button->setAccessibleName(button->toolTip());
    layout->addWidget(button);
    _tabs->setCornerWidget(corner);
    connect(button, &QToolButton::clicked, _tabs, [tabs = _tabs] {
        if (auto *log = qobject_cast<LogActions *>(tabs->currentWidget()))
            log->openWindow();
    });
}

struct LogActions::FilterForm
{
    struct Term {
        QString key;
        QLineEdit *edit;
        QString *value;
    };
    QList<Term> terms;
    QList<QPair<QString, QWidget *>> rows;
    QList<QLineEdit *> inputs;
    QList<QComboBox *> boxes;
    QLineEdit *search;

    FilterForm(QDialog *dialog, Filters &draft, bool traffic)
    {
        auto edit = [&](const QString &name, const QString &label, QString &value, int maximum = 0) {
            auto *input = new QLineEdit(value);
            input->setObjectName(name);
            input->setClearButtonEnabled(true);
            if (maximum) {
                auto *validator = new QIntValidator(0, maximum, input);
                auto locale = QLocale::c();
                locale.setNumberOptions(QLocale::RejectGroupSeparator);
                validator->setLocale(locale);
                input->setValidator(validator);
            }
            rows.append({label, input});
            inputs.append(input);
            if (name != "logSearch")
                terms.append({label == "ASDU" ? QStringLiteral("type") : label.toLower(), input, &value});
            connect(input, &QLineEdit::textChanged, dialog, [&value](const QString &text) { value = text.trimmed(); });
            return input;
        };
        search = edit("logSearch", "Search", draft.search);
        search->addAction(AppIcons::icon("search"), QLineEdit::LeadingPosition);
        if (traffic) {
            auto combo = [&](const QString &name, const QString &label, QString &value, const QStringList &options) {
                auto *box = new QComboBox;
                box->setObjectName(name);
                box->addItems(options);
                if (!value.isEmpty())
                    box->setCurrentText(value);
                rows.append({label, box});
                boxes.append(box);
                connect(box, &QComboBox::currentIndexChanged, dialog, [box, &value](int index) {
                    value = index ? box->currentText() : QString();
                });
            };
            combo("logDirection", "Direction", draft.direction, {"All directions", "RX", "TX"});
            combo("logFormat", "Format", draft.format, {"All formats", "I", "S", "U", "Fixed", "Variable", "ACK"});
            edit("logAsdu", "ASDU", draft.asdu)->setPlaceholderText("Type or ID");
            edit("logCa", "CA", draft.ca, 65535);
            edit("logIoa", "IOA", draft.ioa, 16777215);
            edit("logCot", "COT", draft.cot, 63);
        }
    }

    QToolButton *createPopup(QDialog *dialog, Filters &draft)
    {
        auto *button = new QToolButton(dialog);
        button->setObjectName("trafficFilters");
        button->setAutoRaise(true);
        button->setIconSize({20, 20});
        button->setFixedSize(34, 34);
        button->setAccessibleName("Traffic filters");
        auto *popup = new QFrame(button, Qt::Popup);
        popup->setObjectName("trafficFilterPopup");
        popup->setAttribute(Qt::WA_WindowPropagation);
        popup->setAttribute(Qt::WA_NoMouseReplay);
        popup->setFrameShape(QFrame::StyledPanel);
        popup->setMinimumWidth(280);
        auto *form = new QFormLayout(popup);
        form->setContentsMargins(14, 12, 14, 12);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        for (const auto &[label, field] : rows)
            if (field != search && qobject_cast<QLineEdit *>(field))
                form->addRow(label, field);

        connect(button, &QToolButton::clicked, popup, [button, popup, first = terms.first().edit] {
            popup->adjustSize();
            const auto area = button->screen()->availableGeometry();
            auto pos = button->mapToGlobal(QPoint(button->width() - popup->width(), button->height()));
            pos.setX(qBound(area.left(), pos.x(), area.right() + 1 - popup->width()));
            if (pos.y() + popup->height() > area.bottom() + 1)
                pos.setY(button->mapToGlobal(QPoint()).y() - popup->height());
            popup->move(pos);
            popup->show();
            first->setFocus();
            first->selectAll();
        });
        for (auto key : {Qt::Key_Escape, Qt::Key_Return, Qt::Key_Enter})
            new QShortcut(QKeySequence(key), popup, [popup] { popup->close(); });

        // Both editors update the same filter values. Block the mirror's signals
        // so each change only runs the table filter once.
        const auto normal = AppIcons::icon("filter");
        const auto active = AppIcons::accentIcon("filter");
        auto indicate = [button, terms = terms, normal, active] {
            const int count = std::count_if(terms.begin(), terms.end(), [](const Term &term) {
                return !term.value->isEmpty();
            });
            button->setIcon(count ? active : normal);
            button->setToolTip(count ? QString("Traffic filters (%1)").arg(count) : QStringLiteral("Traffic filters"));
        };
        auto compose = [terms = terms, search = search, &draft, indicate] {
            QStringList parts;
            if (!draft.search.isEmpty())
                parts.append(draft.search);
            for (const auto &term : terms)
                if (!term.value->isEmpty())
                    parts.append(term.key + ":" + *term.value);
            const QSignalBlocker blocker(search);
            search->setText(parts.join(' '));
            indicate();
        };
        for (const auto &term : terms)
            connect(term.edit, &QLineEdit::textChanged, dialog, compose);
        compose();
        connect(search, &QLineEdit::textChanged, dialog, [terms = terms, &draft, indicate](const QString &text) {
            static const QRegularExpression token(R"((?<!\S)(type|ca|ioa|cot):(\w+)(?=\s|$))",
                                                  QRegularExpression::CaseInsensitiveOption);
            for (const auto &term : terms)
                term.value->clear();
            QStringList plain;
            qsizetype start = 0;
            auto matches = token.globalMatch(text);
            while (matches.hasNext()) {
                const auto match = matches.next();
                for (const auto &term : terms) {
                    if (term.key != match.captured(1).toLower())
                        continue;
                    auto value = match.captured(2);
                    int pos = 0;
                    if (term.edit->validator() && term.edit->validator()->validate(value, pos) != QValidator::Acceptable)
                        break;
                    *term.value = value;
                    const auto part = text.mid(start, match.capturedStart() - start).trimmed();
                    if (!part.isEmpty())
                        plain.append(part);
                    start = match.capturedEnd();
                    break;
                }
            }
            plain.append(text.mid(start).trimmed());
            draft.search = plain.join(' ').trimmed();
            for (const auto &term : terms) {
                const QSignalBlocker blocker(term.edit);
                term.edit->setText(*term.value);
            }
            indicate();
        });
        return button;
    }
};

void LogActions::openWindow()
{
    if (_expanded) {
        auto *window = _expanded->window();
        if (window->isMinimized())
            window->showNormal();
        window->raise();
        window->activateWindow();
        return;
    }
    auto *dialog = new QDialog(this, Qt::Window);
    dialog->setObjectName("logWindow");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto title = [this, dialog] {
        dialog->setWindowTitle(_tabs->windowTitle().isEmpty() ? _title : _title + " — " + _tabs->windowTitle());
    };
    connect(_tabs, &QWidget::windowTitleChanged, dialog, title);
    title();

    auto *table = new QTableView(dialog);
    _expanded = table;
    connect(dialog, &QDialog::finished, this, [this] { _expanded.clear(); });
    table->setObjectName(_view->objectName() + "Window");
    table->setModel(_view->model());
    setupTable(table);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table->verticalHeader()->setDefaultSectionSize(_view->verticalHeader()->defaultSectionSize());
    for (int col = 0; col < _view->columnCount() - 1; ++col)
        table->setColumnWidth(col, _view->columnWidth(col));
    auto *save = setupLogActions(table, _traffic);
    if (_traffic)
        connect(table, &QTableView::doubleClicked, table, [table](const QModelIndex &index) {
            showFrame(table, index.row());
        });

    auto *toolbar = new QToolBar(dialog);
    toolbar->setObjectName("logToolbar");
    toolbar->setMovable(false);
    toolbar->setIconSize({20, 20});
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    auto add = [toolbar](QAction *action) {
        toolbar->addAction(action);
        auto *button = toolbar->widgetForAction(action);
        button->setObjectName(action->objectName());
        button->setMinimumSize(34, 34);
    };
    add(_pause);
    add(_record);
    toolbar->addSeparator();
    add(save);
    add(_view->findChild<QAction *>("clearLog"));
    toolbar->addSeparator();
    add(_view->findChild<QAction *>("logSettings"));

    FilterForm fields(dialog, _windowFilters, _traffic);
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    toolbar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    row->addWidget(toolbar);
    fields.search->setMinimumWidth(140);
    fields.search->setMaximumWidth(420);
    fields.search->setPlaceholderText(_traffic ? "Search traffic…" : "Search events…");
    row->addWidget(fields.search, 1);
    for (auto *box : fields.boxes)
        row->addWidget(box);
    if (_traffic)
        row->addWidget(fields.createPopup(dialog, _windowFilters));
    row->addStretch();

    auto refresh = [this, table] { filter(table, _windowFilters); };
    for (auto *input : fields.inputs)
        connect(input, &QLineEdit::textChanged, dialog, refresh);
    for (auto *box : fields.boxes)
        connect(box, &QComboBox::currentIndexChanged, dialog, refresh);
    auto *find = new QShortcut(QKeySequence::Find, dialog);
    connect(find, &QShortcut::activated, fields.search, [search = fields.search] {
        search->setFocus();
        search->selectAll();
    });

    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(10, 0, 10, 10);
    layout->setSpacing(0);
    layout->addLayout(row);
    layout->addSpacing(4);
    auto *separator = new QFrame;
    separator->setObjectName("logSeparator");
    separator->setFrameShape(QFrame::StyledPanel);
    separator->setProperty(AppStyle::separatorProperty, true);
    separator->setFixedHeight(1);
    layout->addWidget(separator);
    layout->addWidget(table, 1);
    refresh();
    dialog->resize(_traffic ? 1160 : 880, 560);
    fields.search->setFocus();
    dialog->show();
    table->scrollToBottom();
}

void LogActions::editFilters()
{
    auto draft = _filters;
    QDialog dialog(this);
    dialog.setWindowTitle(_title + " filters");
    dialog.setMinimumWidth(390);
    FilterForm fields(&dialog, draft, _traffic);
    const auto &inputs = fields.inputs;
    const auto &boxes = fields.boxes;
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setProperty(AppStyle::accentProperty, "primary");
    ok->setDefault(true);
    for (auto *input : inputs)
        connect(input, &QLineEdit::textChanged, &dialog, [inputs, ok] {
            ok->setEnabled(std::all_of(inputs.begin(), inputs.end(), [](auto *field) {
                return field->text().isEmpty() || field->hasAcceptableInput();
            }));
        });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    for (const auto &[label, input] : fields.rows)
        form->addRow(label, input);
    auto *reset = new QPushButton("Reset");
    reset->setObjectName("resetLogFilters");
    connect(reset, &QPushButton::clicked, &dialog, [inputs, boxes] {
        for (auto *input : inputs)
            input->clear();
        for (auto *box : boxes)
            box->setCurrentIndex(0);
    });
    DialogLayout::setup(&dialog, form, buttons, reset);
    fields.search->selectAll();
    fields.search->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return;
    _filters = draft;
    const int count = std::count_if(inputs.begin(), inputs.end(), [](auto *input) {
        return !input->text().trimmed().isEmpty();
    }) + std::count_if(boxes.begin(), boxes.end(), [](auto *box) { return box->currentIndex() > 0; });
    _filtersAction->setText(count ? QString("Filters (%1)…").arg(count) : QStringLiteral("Filters…"));
    filter(_view, _filters);
}

bool LogActions::matches(int row, const Filters &filters) const
{
    auto text = [&](int col) { return _view->item(row, col)->text(); };
    if (_traffic) {
        if ((!filters.direction.isEmpty() && text(1) != filters.direction)
            || (!filters.format.isEmpty() && text(2) != filters.format)
            || (!filters.ca.isEmpty() && text(4) != QString::number(filters.ca.toInt())))
            return false;
        const auto info = _view->item(row, 0)->data(frameRole).value<TrafficDecoder::Frame>();
        const auto type = filters.asdu;
        bool numeric;
        const int id = type.toInt(&numeric);
        if ((numeric ? id < 0 || id != info.typeId : !text(3).contains(type, Qt::CaseInsensitive))
            || (!filters.ioa.isEmpty() && !info.addresses.contains(filters.ioa.toUInt()))
            || (!filters.cot.isEmpty() && info.cot != filters.cot.toInt()))
            return false;
    }
    const auto needle = filters.search;
    if (needle.isEmpty())
        return true;
    for (int i = 0; i < _view->columnCount(); ++i)
        if (text(i).contains(needle, Qt::CaseInsensitive))
            return true;
    return _traffic && frameHex(_view, row).contains(needle, Qt::CaseInsensitive);
}

void LogActions::filter(QTableView *table, const Filters &filters)
{
    table->clearSelection();
    table->setUpdatesEnabled(false);
    for (int row = 0; row < table->model()->rowCount(); ++row)
        table->setRowHidden(row, !matches(row, filters));
    table->setUpdatesEnabled(true);
}

bool LogActions::empty() const
{
    return _pending.isEmpty() && !_view->rowCount();
}

void LogActions::append(const QStringList &fields)
{
    receive({fields});
}

void LogActions::appendFrame(const QString &time, bool incoming, const QByteArray &frame, const ConnectionSettings &settings)
{
    const auto decoded = TrafficDecoder::decode(frame, settings);
    Entry entry{{time, incoming ? "RX" : "TX", decoded.format, decoded.type, decoded.ca, decoded.summary}, frame, decoded};
    if (settings.serial)
        entry.serial = settings.line;
    receive(std::move(entry));
}

void LogActions::receive(Entry entry)
{
    if (_file.isOpen()) {
        auto fields = entry.fields;
        if (_traffic)
            fields.append(QString::fromLatin1(entry.bytes.toHex(' ').toUpper()));
        const auto data = csvLine(fields);
        if (_rotate && _file.pos() + data.size() > _rotate && _file.pos() > csvHeader(_view, _traffic).size()) {
            _file.close();
            const QFileInfo original(_path);
            do {
                const auto name = QString("%1_%2.csv").arg(original.completeBaseName()).arg(++_part, 3, 10, QChar('0'));
                _file.setFileName(original.dir().filePath(name));
            } while (QFileInfo::exists(_file.fileName()));
            if (_file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
                write(csvHeader(_view, _traffic));
            else
                recordingError();
        }
        if (_file.isOpen())
            write(data);
    }
    if (_paused) {
        if (_pending.size() >= _limit)
            _pending.removeFirst();
        _pending.append(std::move(entry));
    } else {
        display(entry);
    }
}

void LogActions::display(const Entry &entry)
{
    auto *scroll = _view->verticalScrollBar();
    const bool follow = _tabs && scroll->value() == scroll->maximum();
    const auto *expandedScroll = _expanded ? _expanded->verticalScrollBar() : nullptr;
    const bool followExpanded = expandedScroll && expandedScroll->value() == expandedScroll->maximum();
    if (_tabs && _view->rowCount() >= _limit)
        _view->removeRow(0);
    const int row = _view->rowCount();
    _view->insertRow(row);
    for (int i = 0; i < entry.fields.size(); ++i)
        _view->setItem(row, i, new QTableWidgetItem(entry.fields[i]));
    if (_traffic) {
        auto *cell = _view->item(row, 0);
        cell->setData(Qt::UserRole, entry.bytes);
        cell->setData(frameRole, QVariant::fromValue(entry.decoded));
        if (entry.serial)
            cell->setData(serialRole, QVariant::fromValue(*entry.serial));
        _view->item(row, 1)->setData(Qt::UserRole, entry.fields[1] == "TX");
        if (!entry.fields[3].isEmpty())
            _view->item(row, 5)->setToolTip(entry.fields[5] + "\n" + QString::fromLatin1(entry.bytes.toHex(' ')));
    }
    if (_tabs && !matches(row, _filters))
        _view->setRowHidden(row, true);
    if (follow)
        _view->scrollToBottom();
    if (_expanded) {
        _expanded->setRowHidden(row, !matches(row, _windowFilters));
        if (followExpanded)
            _expanded->scrollToBottom();
    }
}

void LogActions::applyLimits()
{
    QSettings settings;
    settings.beginGroup("Logs/" + _title);
    _limit = qBound(1, settings.value("rows", 2000).toInt(), 100000);
    _rotate = 1024LL * qBound(0, settings.value("rotateKiB", 0).toInt(), 1048576);
    while (_pending.size() > _limit)
        _pending.removeFirst();
    while (_view->rowCount() > _limit)
        _view->removeRow(0);
}

QTableView *LogActions::activeView() const
{
    if (_expanded && _expanded->window()->isActiveWindow())
        return _expanded.data();
    return _view;
}

void LogActions::configure()
{
    QDialog dialog(activeView());
    dialog.setWindowTitle(_title + " log settings");
    auto *form = new QFormLayout;
    auto *rows = new QSpinBox;
    rows->setObjectName("logRows");
    rows->setRange(1, 100000);
    rows->setValue(_limit);
    form->addRow("Maximum rows", rows);
    auto *size = new QSpinBox;
    size->setObjectName("logRotate");
    size->setRange(0, 1048576);
    size->setSuffix(" KiB");
    size->setSpecialValueText("Off");
    size->setValue(_rotate / 1024);
    form->addRow("Rotate recording at", size);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setProperty(AppStyle::accentProperty, "primary");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    DialogLayout::setup(&dialog, form, buttons);
    dialog.setMinimumWidth(360);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QSettings settings;
    settings.beginGroup("Logs/" + _title);
    settings.setValue("rows", rows->value());
    settings.setValue("rotateKiB", size->value());
    for (auto *log : window()->findChildren<LogActions *>())
        if (log->_tabs && log->_traffic == _traffic)
            log->applyLimits();
}

namespace {
// Earlier CSV files store the decoded fields but omit IEC 101 address widths.
// Reuse the last matching layout, then try the other legal widths.
void inferSerialLayout(ConnectionSettings &settings, const QStringList &fields, const QByteArray &bytes)
{
    auto &line = settings.line;
    if (fields[2] == "Fixed") {
        if (bytes.size() >= 4 && bytes.size() <= 6)
            line.linkAddressSize = bytes.size() - 4;
        return;
    }
    if (fields[2] != "Variable" || fields[3].isEmpty())
        return;
    auto matches = [&] {
        const auto info = TrafficDecoder::decode(bytes, settings);
        return info.type == fields[3] && info.ca == fields[4] && info.summary == fields[5];
    };
    if (matches())
        return;
    const auto previous = line;
    for (int link : {1, 2, 0})
        for (int cause : {2, 1})
            for (int ca : {2, 1})
                for (int ioa : {3, 2, 1}) {
                    line.linkAddressSize = link;
                    line.application = {quint8(cause), quint8(ca), quint8(ioa), quint16(254 - link)};
                    if (matches())
                        return;
                }
    line = previous;
}
}

void LogActions::openLog(QWidget *parent, const QString &path)
{
    auto *dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    LogActions *log = nullptr;
    ConnectionSettings settings;
    QString error;
    const bool success = readCsvFile(path, error, [&](const QStringList &row, QString &reason) {
        if (!log) {
            const bool traffic = row == trafficHeaders + QStringList{"HEX"};
            if (!traffic && row != eventHeaders) {
                reason = "Expected a Traffic or Events log.";
                return false;
            }
            log = new LogActions(nullptr, traffic);
            log->setParent(dialog);
            return true;
        }
        if (row.size() != log->_view->columnCount() + int(log->_traffic)) {
            reason = "Unexpected column count.";
            return false;
        }
        Entry entry{row};
        if (log->_traffic) {
            auto hex = entry.fields.takeLast().toLatin1();
            hex.replace(" ", "");
            entry.bytes = QByteArray::fromHex(hex);
            if (entry.bytes.toHex() != hex.toLower() || entry.bytes.size() > 261) {
                reason = "Invalid HEX frame.";
                return false;
            }
            settings.serial = row[2] == "Variable" || row[2] == "Fixed" || row[2] == "ACK";
            if (settings.serial) {
                inferSerialLayout(settings, row, entry.bytes);
                entry.serial = settings.line;
            }
            entry.decoded = TrafficDecoder::decode(entry.bytes, settings);
        }
        log->display(entry);
        return true;
    });
    if (!success || !log) {
        delete dialog;
        QMessageBox::warning(parent, "Open log", success ? "Empty CSV file." : error);
        return;
    }
    dialog->setWindowTitle(log->_title + " — " + QFileInfo(path).fileName());
    auto *body = new QVBoxLayout;
    body->addWidget(log);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    auto *filters = buttons->addButton(log->_filtersAction->text(), QDialogButtonBox::ActionRole);
    connect(filters, &QPushButton::clicked, log->_filtersAction, &QAction::trigger);
    connect(log->_filtersAction, &QAction::changed, filters, [log, filters] {
        filters->setText(log->_filtersAction->text());
    });
    DialogLayout::setup(dialog, body, buttons);
    dialog->resize(1020, 560);
    dialog->show();
}
