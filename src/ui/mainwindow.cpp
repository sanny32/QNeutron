#include "mainwindow.h"
#include "appicons.h"
#include "apptheme.h"
#include "style/appstyle.h"
#include "dialogs/connectiondialog.h"
#include "dialogs/commanddialog.h"
#include "formatters/reading.h"
#include "iec60870/trafficdecoder.h"
#include <QtWidgets>

namespace {
QPushButton *toolbarButton(QAction *action)
{
    auto *button = new QPushButton;
    button->setProperty(AppStyle::toolbarProperty, true);
    button->setFlat(true);
    button->setIconSize({20, 20});
    auto sync = [button, action] {
        button->setText(action->text());
        button->setIcon(action->icon());
        button->setEnabled(action->isEnabled());
    };
    QObject::connect(action, &QAction::changed, button, sync);
    QObject::connect(button, &QPushButton::clicked, action, &QAction::trigger);
    sync();
    return button;
}

QToolButton *themeButton(QMenu *view, AppTheme &theme)
{
    auto *menu = view->addMenu("Theme");
    auto *group = new QActionGroup(menu);
    auto addMode = [&](const QString &name, AppTheme::Mode mode) {
        auto *action = menu->addAction(name);
        action->setCheckable(true);
        group->addAction(action);
        action->setChecked(theme.mode() == mode);
        QObject::connect(action, &QAction::triggered, &theme, [&theme, mode] { theme.setMode(mode); });
    };
    addMode("System", AppTheme::Mode::System);
    addMode("Light", AppTheme::Mode::Light);
    addMode("Dark", AppTheme::Mode::Dark);

    auto *button = new QToolButton;
    button->setObjectName("themeButton");
    button->setProperty(AppStyle::toolbarProperty, true);
    button->setIcon(AppIcons::icon("theme"));
    button->setIconSize({20, 20});
    button->setToolTip("Color theme");
    button->setPopupMode(QToolButton::InstantPopup);
    button->setAutoRaise(true);
    button->setMenu(menu);
    return button;
}

class SectionTitle : public QLabel
{
public:
    explicit SectionTitle(const QString &name) : QLabel(name)
    {
        auto f = font();
        f.setBold(true);
        setFont(f);
        setContentsMargins(10, 5, 10, 5);
        setMinimumHeight(28);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QColor tint = palette().color(QPalette::Link);
        tint.setAlpha(window()->focusWidget() && parentWidget()->isAncestorOf(window()->focusWidget()) ? 48 : 26);
        QPainter(this).fillRect(rect(), tint);
        QLabel::paintEvent(event);
    }
};

enum PointColumn { IOA, Name, Type, Value, Quality, Cause, Timestamp };

class RowDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem item(option);
        if (index.column() == 1 && index.data(Qt::UserRole).toBool())
            item.palette.setColor(QPalette::Text, option.palette.color(QPalette::Link));
        QStyledItemDelegate::paint(painter, item, index);
        painter->fillRect(option.rect.left(), option.rect.bottom(), option.rect.width(), 1,
                          option.palette.color(QPalette::Mid));
    }
};

QFrame *section(const QString &name, QVBoxLayout *&layout)
{
    auto *frame = new QFrame;
    frame->setFrameShape(QFrame::StyledPanel);
    frame->setProperty(AppStyle::panelProperty, true);
    layout = new QVBoxLayout(frame);
    layout->setContentsMargins(1, 1, 1, 2);
    layout->setSpacing(0);
    auto *title = new SectionTitle(name);
    layout->addWidget(title);
    QObject::connect(qApp, &QApplication::focusChanged, title, [title] { title->update(); });
    return frame;
}

QString now()
{
    return QTime::currentTime().toString("HH:mm:ss.zzz");
}

QTableWidget *table(const QStringList &headers)
{
    auto *view = new QTableWidget(0, headers.size());
    view->setHorizontalHeaderLabels(headers);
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
    return view;
}

void writeRow(QTableWidget *view, int row, const QStringList &fields, int editableColumn = -1)
{
    if (row == view->rowCount())
        view->insertRow(row);
    for (int i = 0; i < fields.size(); ++i) {
        if (i == editableColumn && view->item(row, i))
            continue;
        if (!view->item(row, i)) {
            auto *cell = new QTableWidgetItem;
            if (i != editableColumn)
                cell->setFlags(cell->flags() & ~Qt::ItemIsEditable);
            view->setItem(row, i, cell);
        }
        view->item(row, i)->setText(fields[i]);
        view->item(row, i)->setToolTip(fields[i]);
    }
}

void appendLog(QTableWidget *view, const QStringList &fields)
{
    auto *scroll = view->verticalScrollBar();
    const bool follow = scroll->value() == scroll->maximum();
    if (view->rowCount() >= 2000)
        view->removeRow(0);
    writeRow(view, view->rowCount(), fields);
    if (follow)
        view->scrollToBottom();
}
}

MainWindow::MainWindow(AppTheme &theme)
    : _connection(this)
{
    setWindowTitle("QNeutron — Connections");
    resize(1280, 780);
    menuBar()->addMenu("&File")->addAction("Quit", QKeySequence::Quit, this, &QWidget::close);
    auto *menu = menuBar()->addMenu("&Connection");
    _toggle = menu->addAction(AppIcons::icon("link"), "Connect…", this, [this] {
        if (_connection.hasEndpoint()) closeConnection();
        else configure();
    });
    _interrogate = menu->addAction(AppIcons::icon("zap"),
                                    "General interrogation", this, [this] {
        if (!_connection.interrogate(selectedAddress()))
            logEvent("General interrogation rejected locally");
    });
    _interrogate->setObjectName("generalInterrogation");
    _clock = menu->addAction(AppIcons::icon("clock"), "Clock sync", this, &MainWindow::syncClock);
    _clock->setObjectName("clockSync");
    _command = menu->addAction(AppIcons::icon("command"), "Send command…", this, &MainWindow::sendCommand);
    _command->setObjectName("sendCommand");
    updateActions();

    auto *central = new QWidget;
    setCentralWidget(central);
    auto *content = new QVBoxLayout(central);
    constexpr int sideMargin = 10;
    content->setContentsMargins(4, 2, 4, 3);
    content->setSpacing(5);
    auto *bar = new QWidget;
    auto *buttons = new QHBoxLayout(bar);
    buttons->setContentsMargins(4, 1, 4, 1);
    buttons->setSpacing(4);
    buttons->addWidget(toolbarButton(_toggle));
    for (auto *action : {_interrogate, _clock, _command}) {
        auto *separator = new QFrame;
        separator->setFrameShape(QFrame::StyledPanel);
        separator->setProperty(AppStyle::separatorProperty, true);
        separator->setFixedSize(1, 22);
        buttons->addWidget(separator);
        buttons->addWidget(toolbarButton(action));
    }
    buttons->addStretch();
    auto *view = menuBar()->addMenu("&View");
    auto *showBar = view->addAction("Connection toolbar");
    showBar->setCheckable(true);
    showBar->setChecked(true);
    connect(showBar, &QAction::toggled, bar, &QWidget::setVisible);
    buttons->addWidget(themeButton(view, theme));
    content->addWidget(bar);

    auto *vertical = new QSplitter(Qt::Vertical);
    auto *top = new QSplitter(Qt::Horizontal);
    for (auto *splitter : {vertical, top}) {
        splitter->setHandleWidth(8);
        splitter->setChildrenCollapsible(false);
    }
    QVBoxLayout *connections;
    top->addWidget(section("Connections", connections));
    _tree = new QTreeWidget;
    _tree->setHeaderHidden(true);
    auto applyTreePalette = [this](bool dark) {
        QPalette colors = QApplication::palette();
        if (!dark) {
            colors.setColor(QPalette::Highlight, QColor(0xd7e6fb));
            colors.setColor(QPalette::HighlightedText, colors.color(QPalette::Text));
        }
        _tree->setPalette(colors);
    };
    applyTreePalette(theme.isDark());
    connect(&theme, &AppTheme::schemeChanged, this, applyTreePalette);
    _tree->setIconSize({18, 18});
    _tree->setIndentation(24);
    _tree->setFrameShape(QFrame::NoFrame);
    connections->addWidget(_tree);
    QVBoxLayout *layout;
    auto *panel = section("Points", layout);
    auto *filters = new QHBoxLayout;
    filters->setContentsMargins(10, 9, 10, 9);
    filters->setSpacing(10);
    _search = new QLineEdit;
    _search->setObjectName("pointSearch");
    _search->setMaximumWidth(400);
    _search->setPlaceholderText("Search points (name, IOA)…");
    _search->setClearButtonEnabled(true);
    _search->addAction(AppIcons::icon("search"), QLineEdit::LeadingPosition);
    _types = new QComboBox;
    _types->setMaximumWidth(170);
    _types->addItem("All types");
    filters->addWidget(_search, 2);
    filters->addWidget(new QLabel("Type:"));
    filters->addWidget(_types, 1);
    filters->addStretch(2);
    layout->addLayout(filters);
    _points = table({"IOA", "Name", "Type", "Value", "Quality", "COT", "Timestamp"});
    _points->setObjectName("points");
    _points->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    _points->setColumnWidth(IOA, 78);
    _points->setColumnWidth(Name, 200);
    _points->horizontalHeaderItem(Name)->setToolTip("Double-click a name to edit it for this connection");
    _points->setColumnWidth(Type, 128);
    _points->setColumnWidth(Value, 120);
    _points->setColumnWidth(Quality, 112);
    _points->setColumnWidth(Cause, 145);
    _points->setColumnWidth(Timestamp, 180);
    connect(_points, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (item->column() == Name && _points->item(item->row(), Timestamp))
            filterRow(item->row());
    });
    layout->addWidget(_points);
    top->addWidget(panel);
    top->setSizes({270, 1010});
    auto *tabs = new QTabWidget;
    tabs->setDocumentMode(true);
    auto tabFont = tabs->font();
    tabFont.setBold(true);
    tabs->tabBar()->setFont(tabFont);
    _traffic = table({"Time", "RX/TX", "Format", "ASDU", "CA", "Summary"});
    _traffic->setColumnWidth(0, 150);
    _traffic->setColumnWidth(1, 85);
    _traffic->setColumnWidth(3, 172);
    _traffic->setColumnWidth(4, 76);
    _traffic->verticalHeader()->setDefaultSectionSize(27);
    _events = table({"Time", "Event"});
    tabs->addTab(_traffic, "Traffic");
    tabs->addTab(_events, "Events");
    vertical->addWidget(top);
    auto *logs = new QFrame;
    logs->setFrameShape(QFrame::StyledPanel);
    logs->setProperty(AppStyle::panelProperty, true);
    auto *logLayout = new QVBoxLayout(logs);
    logLayout->setContentsMargins(1, 1, 1, 2);
    logLayout->addWidget(tabs);
    vertical->addWidget(logs);
    vertical->setSizes({500, 220});
    content->addWidget(vertical, 1);
    _tree->setFocus(Qt::OtherFocusReason);
    _state = new QLabel("Disconnected");
    _counts = new QLabel;
    // QStatusBar already leaves two pixels before the first widget.
    statusBar()->setContentsMargins(sideMargin - 2, 2, sideMargin, 6);
    _indicator = new QLabel;
    statusBar()->addWidget(_indicator);
    statusBar()->addWidget(_state);
    statusBar()->addWidget(_counts, 1);
    updateIndicator();
    connect(&theme, &AppTheme::schemeChanged, this, &MainWindow::updateIndicator);
    connect(_tree, &QTreeWidget::currentItemChanged, this, &MainWindow::filter);
    connect(_search, &QLineEdit::textChanged, this, &MainWindow::filter);
    connect(_types, &QComboBox::currentIndexChanged, this, &MainWindow::filter);

    connect(&_connection, &ConnectionController::busyChanged, this, &MainWindow::updateActions);
    connect(&_connection, &ConnectionController::operationEvent, this, [this](const QString &event) {
        logEvent(event);
        statusBar()->showMessage(event, 4000);
    });
    connect(&_connection, &ConnectionController::readyChanged, this, &MainWindow::setReady);
    connect(&_connection, &ConnectionController::asduReceived, this, &MainWindow::receive);
    connect(&_connection, &ConnectionController::frameTransferred, this, &MainWindow::logFrame);
    connect(&_connection, &ConnectionController::linkError, this, &MainWindow::logEvent);
    connect(&_connection, &ConnectionController::errorOccurred, this, [this](const QString &error) {
        logEvent(error);
        statusBar()->showMessage(error, 8000);
    });
    connect(&_connection, &ConnectionController::closed, this, [this] {
        _ready = false;
        updateActions();
        updateIndicator();
        _toggle->setText("Connect…");
        _state->setText("Disconnected");
        logEvent("Disconnected");
    });
}

void MainWindow::updateActions()
{
    for (auto *action : {_interrogate, _clock, _command})
        action->setEnabled(_ready && !_connection.busy());
}

QString MainWindow::targetName(quint16 ca) const
{
    return QString("%1 · CA %2").arg(_tree->topLevelItem(0)->text(0)).arg(ca);
}

void MainWindow::syncClock()
{
    const auto ca = selectedAddress();
    QDialog dialog(this);
    dialog.setWindowTitle("Clock sync");
    auto *form = new QFormLayout(&dialog);
    auto *target = new QLabel(targetName(ca));
    target->setTextFormat(Qt::PlainText);
    form->addRow("Station", target);
    auto *zone = new QComboBox;
    zone->addItems({"Local computer time", "UTC"});
    form->addRow("Set station clock to", zone);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton("Synchronize", QDialogButtonBox::AcceptRole);
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(&_connection, &ConnectionController::readyChanged, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const auto time = zone->currentIndex() == 0 ? QDateTime::currentDateTime() : QDateTime::currentDateTimeUtc();
    if (!_connection.synchronizeClock(ca, time))
        logEvent("Clock synchronization rejected locally");
}

void MainWindow::sendCommand()
{
    const auto ca = selectedAddress();
    const int row = _points->currentRow();
    const bool selected = row >= 0 && !_points->isRowHidden(row) && _points->item(row, IOA)->isSelected();
    const auto ioa = selected ? _points->item(row, IOA)->text().toUInt() : 0;
    const bool doublePoint = selected && _points->item(row, Type)->text().startsWith("M_DP_");
    CommandDialog dialog(targetName(ca), ioa, doublePoint, this);
    connect(&_connection, &ConnectionController::readyChanged, &dialog, &QDialog::reject);
    if (dialog.exec() == QDialog::Accepted && !_connection.sendCommand(ca, dialog.command()))
        logEvent("Command rejected locally");
}

void MainWindow::configure()
{
    ConnectionDialog dialog(_settings, this);
    if (dialog.exec() == QDialog::Accepted)
        openConnection(dialog.settings());
}

void MainWindow::openConnection(const ConnectionSettings &settings)
{
    closeConnection();
    _settings = settings;
    _rows.clear();
    _stations.clear();
    _points->setRowCount(0);
    _tree->clear();
    _types->clear();
    _types->addItem("All types");
    _search->clear();
    _traffic->setRowCount(0);
    _counts->clear();
    QString name = settings.serial ? "101 · " + settings.line.portName
                                   : QString("104 · %1:%2").arg(settings.host).arg(settings.port);
    auto *root = new QTreeWidgetItem(_tree, {name});
    root->setToolTip(0, name);
    root->setFlags(root->flags() & ~Qt::ItemIsSelectable);
    _tree->setCurrentItem(station(settings.ca));
    root->setExpanded(true);
    root->setSizeHint(0, QSize(220, 32));
    _toggle->setText("Disconnect");
    _state->setText("Connecting…");
    logEvent("Connecting to " + name);

    _connection.open(settings);
    updateIndicator();
}

void MainWindow::closeConnection()
{
    _connection.close();
}

void MainWindow::updateIndicator()
{
    const auto kind = _ready ? StatusKind::Good :
                      _connection.hasEndpoint() ? StatusKind::Warning : StatusKind::Inactive;
    auto icon = AppIcons::statusDot(kind);
    _indicator->setPixmap(icon.pixmap(16, 16));
    if (auto *root = _tree->topLevelItem(0))
        root->setIcon(0, icon);
}

void MainWindow::setReady(bool active)
{
    _ready = active;
    updateActions();
    updateIndicator();
    const QString peer = _settings.serial ? _settings.line.portName :
                         QString("%1:%2").arg(_settings.host).arg(_settings.port);
    _state->setText(active ? QString("Connected %1   |   %2").arg(peer, _settings.serial ? "Link active" : "STARTDT active")
                           : QString("Transfer inactive   %1").arg(peer));
    logEvent(_state->text());
}

void MainWindow::logEvent(const QString &message)
{
    appendLog(_events, {now(), message});
}

void MainWindow::logFrame(const QByteArray &frame, bool incoming)
{
    const auto stats = _connection.statistics();
    _counts->setText(QString("  |   RX %1    TX %2").arg(stats.framesReceived).arg(stats.framesSent));
    const auto decoded = TrafficDecoder::decode(frame, _settings);
    appendLog(_traffic, {now(), incoming ? "RX" : "TX", decoded.format, decoded.type,
                         decoded.ca, decoded.summary});
    const int row = _traffic->rowCount() - 1;
    _traffic->item(row, 1)->setData(Qt::UserRole, !incoming);
    if (!decoded.type.isEmpty())
        _traffic->item(row, 5)->setToolTip(decoded.summary + "\n" + QString::fromLatin1(frame.toHex(' ')));
}

QTreeWidgetItem *MainWindow::station(quint16 ca)
{
    if (!_stations.contains(ca)) {
        auto *item = new QTreeWidgetItem(_tree->topLevelItem(0), {QString("Station (CA %1)").arg(ca)});
        item->setIcon(0, AppIcons::icon("network"));
        item->setSizeHint(0, QSize(150, 30));
        item->setData(0, Qt::UserRole, ca);
        _stations.insert(ca, item);
    }
    return _stations.value(ca);
}

quint16 MainWindow::selectedAddress() const
{
    auto *item = _tree->currentItem();
    return item && item->parent() ? item->data(0, Qt::UserRole).toUInt() : _settings.ca;
}

void MainWindow::receive(const QIecAsdu &a)
{
    if (a.cause.test || a.cause.negative || !a.commonAddress || a.commonAddress == 65535)
        return;
    const auto type = QIec::toString(a.type());
    for (const auto &object : a.objects) {
        const auto point = reading(object);
        if (point.value.isEmpty())
            continue;
        station(a.commonAddress);
        if (_types->findText(type) < 0)
            _types->addItem(type);
        quint64 key = (quint64(a.commonAddress) << 32) | object.address;
        int row = _rows.value(key, _points->rowCount());
        _rows.insert(key, row);
        writeRow(_points, row, {QString::number(object.address), QString(), type, point.value, point.status,
                                QIec::toString(a.cause.value()), timeTag(object)}, Name);
        const auto kind = point.status == "Good" ? StatusKind::Good : StatusKind::Warning;
        _points->item(row, Quality)->setIcon(AppIcons::statusDot(kind));
        _points->item(row, IOA)->setData(Qt::UserRole, a.commonAddress);
        filterRow(row);
    }
}

void MainWindow::filter()
{
    for (int row = 0; row < _points->rowCount(); ++row)
        filterRow(row);
}

void MainWindow::filterRow(int row)
{
    auto *item = _points->item(row, IOA);
    const auto query = _search->text();
    const bool matches = item->text().contains(query)
        || _points->item(row, Name)->text().contains(query, Qt::CaseInsensitive);
    _points->setRowHidden(row, item->data(Qt::UserRole).toUInt() != selectedAddress() || !matches
        || (_types->currentIndex() > 0 && _points->item(row, Type)->text() != _types->currentText()));
}
