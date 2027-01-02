#include "mainwindow.h"
#include "logactions.h"
#include "appicons.h"
#include "apptheme.h"
#include "style/apppalette.h"
#include "style/appstyle.h"
#include "style/itemdelegate.h"
#include "dialogs/connectiondialog.h"
#include "connectionview.h"
#include <QtWidgets>
#include <utility>

namespace {
QTreeWidgetItem *defaultItem(QTreeWidgetItem *root)
{
    return root->childCount() ? root->child(0) : root;
}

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
        QLinearGradient background(0, 0, width(), 0);
        background.setColorAt(0, AppPalette::isDark(palette()) ? QColor(0x343434) : QColor(0xe3e6ea));
        background.setColorAt(1, palette().color(QPalette::Window));
        QPainter(this).fillRect(rect(), background);
        QLabel::paintEvent(event);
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
    layout->addWidget(new SectionTitle(name));
    return frame;
}

}

MainWindow::MainWindow(AppTheme &theme)
{
    setSessionPath({});
    resize(1280, 780);
    auto *file = menuBar()->addMenu("&File");
    file->addAction("New session", this, [this] {
        if (confirmClose())
            replaceSession({}, {});
    });
    file->addAction("Open session…", QKeySequence::Open, this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, "Open session", _sessionPath,
                                                       "QNeutron sessions (*.qns)");
        if (!path.isEmpty())
            openSession(path);
    });
    file->addAction("Save session", QKeySequence::Save, this, [this] { save(false); });
    file->addAction("Save session as…", QKeySequence::SaveAs, this, [this] { save(true); });
    file->addSeparator();
    file->addAction("Open log…", this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, "Open log", {}, "CSV files (*.csv)");
        if (!path.isEmpty())
            LogActions::openLog(this, path);
    });
    file->addSeparator();
    file->addAction("Quit", QKeySequence::Quit, this, &QWidget::close);
    auto *menu = menuBar()->addMenu("&Connection");
    auto *add = menu->addAction(AppIcons::icon("add"), "New connection…", this, &MainWindow::configure);
    add->setShortcut(QKeySequence::New);
    _addStation = menu->addAction("Add station…", this, [this] { _current->addStation(); });
    _addStation->setObjectName("addStation");
    _toggle = menu->addAction(AppIcons::icon("link"), "Connect", this, [this] {
        if (_current->connected())
            closeConnection();
        else
            _current->open();
    });
    _toggle->setObjectName("toggleConnection");
    _startTransfer = menu->addAction("Start data transfer", this, [this] { _current->startTransfer(); });
    _startTransfer->setObjectName("startTransfer");
    _edit = menu->addAction("Edit connection…", this, &MainWindow::editConnection);
    _edit->setObjectName("editConnection");
    _remove = menu->addAction("Remove connection", this, &MainWindow::removeConnection);
    _remove->setObjectName("removeConnection");
    menu->addSeparator();
    _interrogate = menu->addAction(AppIcons::icon("zap"), "General interrogation", this,
                                    [this] { _current->interrogate(); });
    _interrogate->setObjectName("generalInterrogation");
    _allStations = menu->addAction("Interrogate all stations", this, [this] { _current->interrogateAll(); });
    _allStations->setObjectName("interrogateAll");
    auto request = [this, menu](QString title, QString name, ConnectionView::Request type) {
        auto *action = menu->addAction(title, this, [this, type] { _current->request(type); });
        action->setObjectName(name);
        return action;
    };
    _group = request("Group interrogation…", "groupInterrogation", ConnectionView::Request::Group);
    _counters = request("Counter interrogation…", "counterInterrogation", ConnectionView::Request::Counters);
    _read = request("Read point…", "readPoint", ConnectionView::Request::Read);
    menu->addSeparator();
    _clock = menu->addAction(AppIcons::icon("clock"), "Clock sync", this, [this] { _current->syncClock(); });
    _clock->setObjectName("clockSync");
    _command = menu->addAction(AppIcons::icon("command"), "Send command…", this, [this] { _current->sendCommand(); });
    _command->setObjectName("sendCommand");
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
    buttons->addWidget(toolbarButton(add));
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
    view->addSeparator();
    _showTraffic = view->addAction("Traffic log", this, [this] { _current->trafficLog()->openWindow(); });
    _showTraffic->setObjectName("showTrafficLog");
    _showEvents = view->addAction("Events log", this, [this] { _current->eventsLog()->openWindow(); });
    _showEvents->setObjectName("showEventsLog");
    view->addSeparator();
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
    _tree->setItemDelegate(new ItemDelegate(_tree));
    _tree->setIconSize({18, 18});
    _tree->setIndentation(24);
    _tree->setFrameShape(QFrame::NoFrame);
    connections->addWidget(_tree);
    QVBoxLayout *layout;
    auto *panel = section("Points", layout);
    _points = new QStackedWidget;
    layout->addWidget(_points);
    top->addWidget(panel);
    top->setSizes({290, 990});
    _tree->setExpandsOnDoubleClick(false);
    connect(_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        _tree->setCurrentItem(item);
        if (item->parent())
            _current->editStation();
        else
            editConnection();
    });
    _tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(_tree, &QTreeWidget::customContextMenuRequested, this, [this, add](const QPoint &pos) {
        QMenu context(this);
        context.addAction(add);
        if (auto *item = _tree->itemAt(pos)) {
            _tree->setCurrentItem(item);
            if (_addStation->isEnabled())
                context.addAction(_addStation);
            if (item->parent()) {
                context.addSeparator();
                context.addActions({_interrogate, _group, _counters, _read});
                context.addSeparator();
                auto *edit = context.addAction("Edit station…", _current, &ConnectionView::editStation);
                auto *remove = context.addAction("Remove station…", _current, &ConnectionView::removeStation);
                edit->setEnabled(!_current->busy());
                remove->setEnabled(!_current->busy());
            } else {
                context.addAction(_toggle);
                if (_startTransfer->isEnabled())
                    context.addAction(_startTransfer);
                context.addAction(_allStations);
                context.addAction(_edit);
                context.addAction(_remove);
            }
        }
        context.exec(_tree->viewport()->mapToGlobal(pos));
    });
    _logs = new QStackedWidget;
    vertical->addWidget(top);
    auto *logs = new QFrame;
    logs->setFrameShape(QFrame::StyledPanel);
    logs->setProperty(AppStyle::panelProperty, true);
    auto *logLayout = new QVBoxLayout(logs);
    logLayout->setContentsMargins(1, 1, 1, 2);
    logLayout->addWidget(_logs);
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
    _current = createView();
    updateStatus();
    connect(_tree, &QTreeWidget::currentItemChanged, this, &MainWindow::selectItem);
    connect(&theme, &AppTheme::schemeChanged, this, [this] {
        for (auto *view : std::as_const(_views))
            view->updateIcon();
        updateStatus();
    });
}

ConnectionView *MainWindow::createView()
{
    auto *view = new ConnectionView;
    _points->addWidget(view);
    _logs->addWidget(view->logs());
    connect(view, &ConnectionView::configurationChanged, this, [this] { setWindowModified(true); });
    connect(view, &ConnectionView::statusChanged, this, [this, view] {
        if (_current == view)
            updateStatus();
    });
    connect(view, &ConnectionView::countsChanged, this, [this, view] {
        if (_current == view)
            _counts->setText(view->counts());
    });
    connect(view, &ConnectionView::message, this, [this, view](const QString &text) {
        if (_current == view)
            statusBar()->showMessage(text, 4000);
    });
    return view;
}

void MainWindow::configure()
{
    auto initial = _current->settings();
    initial.name.clear();
    if (!initial.ca)
        initial.ca = 1;
    ConnectionDialog dialog(initial, this);
    if (dialog.exec() == QDialog::Accepted)
        openConnection(dialog.settings());
}

void MainWindow::editConnection()
{
    auto *view = _current;
    if (!view->root() || view->busy())
        return;

    ConnectionDialog dialog(view->settings(), this, ConnectionDialog::Mode::Edit);
    if (dialog.exec() != QDialog::Accepted)
        return;
    auto settings = dialog.settings();
    // The first station may have been discovered while the dialog was open.
    settings.ca = view->settings().ca;
    if (settings.serial) {
        const auto snapshot = view->snapshot();
        for (const auto &key : snapshot.points.keys() + snapshot.removedPoints.values()) {
            if (key.first > settings.maxCa() || key.second > quint32(settings.maxIoa())) {
                QMessageBox::warning(this, "Edit connection", "A saved point exceeds the selected CA or IOA size.");
                return;
            }
        }
        for (int i = 0; i < view->root()->childCount(); ++i) {
            if (view->root()->child(i)->data(0, Qt::UserRole).toInt() > settings.maxCa()) {
                QMessageBox::warning(this, "Edit connection", "A station exceeds the selected CA size.");
                return;
            }
        }
    }
    if (view->settings().sameConnectionParameters(settings)) {
        if (view->settings().name != settings.name) {
            view->setConnectionName(settings.name);
            setWindowModified(true);
        }
        return;
    }

    auto *target = sharedConnection(settings);
    if (target && target != view) {
        QMessageBox prompt(QMessageBox::Question, "Merge connections",
                           "Move the stations to " + target->root()->text(0) + "?",
                           QMessageBox::Cancel, this);
        prompt.setTextFormat(Qt::PlainText);
        prompt.setInformativeText("The original connection will be closed and removed, including its logs. "
                                  "Existing point settings on the destination take precedence.");
        auto *merge = prompt.addButton("Merge", QMessageBox::AcceptRole);
        prompt.setDefaultButton(QMessageBox::Cancel);
        prompt.exec();
        if (prompt.clickedButton() != merge)
            return;
        auto entry = view->snapshot();
        entry.settings = settings;
        view->closeConnection();
        removeConnection();
        appendConnection(entry);
        return;
    }

    if (view->connected()) {
        QMessageBox prompt(QMessageBox::Question, "Edit connection",
                           "Disconnect " + view->root()->text(0) + " and apply these settings?",
                           QMessageBox::Cancel, this);
        prompt.setTextFormat(Qt::PlainText);
        prompt.setInformativeText("Use Connect to start the connection with the new settings.");
        auto *apply = prompt.addButton("Disconnect and apply", QMessageBox::AcceptRole);
        prompt.setDefaultButton(QMessageBox::Cancel);
        prompt.exec();
        if (prompt.clickedButton() != apply)
            return;
        view->closeConnection();
    }
    view->applySettings(settings);
    _tree->setCurrentItem(defaultItem(view->root()));
    statusBar()->clearMessage();
    setWindowModified(true);
}

ConnectionView *MainWindow::sharedConnection(const ConnectionSettings &settings) const
{
    for (auto *view : _views)
        if (view->settings().sharesTcpEndpoint(settings))
            return view;
    return nullptr;
}

void MainWindow::addConnection(const ConnectionSettings &settings)
{
    int id = 1;
    while (_ids.contains(id))
        ++id;
    appendConnection({id, settings, {}, {}, {}});
}

void MainWindow::appendConnection(const SessionConnection &entry)
{
    if (auto *existing = sharedConnection(entry.settings)) {
        auto *item = existing->mergeStations(entry);
        _tree->setCurrentItem(item);
        _tree->scrollToItem(item);
        return;
    }
    auto *view = _views.isEmpty() ? _current : createView();
    _ids.insert(entry.id);
    auto *root = new QTreeWidgetItem(_tree);
    root->setSizeHint(0, QSize(220, 32));
    _views.insert(root, view);
    view->attach(root, entry);
    _tree->setCurrentItem(defaultItem(root));
    _tree->scrollToItem(defaultItem(root));
    setWindowModified(true);
}

void MainWindow::openConnection(const ConnectionSettings &settings)
{
    addConnection(settings);
    if (!_current->connected())
        _current->open();
}

void MainWindow::closeConnection()
{
    _current->closeConnection();
}

void MainWindow::selectItem(QTreeWidgetItem *item)
{
    if (!item)
        return;
    auto *root = item->parent() ? item->parent() : item;
    auto *view = _views.value(root);
    if (!view)
        return;
    _current = view;
    _points->setCurrentWidget(_current);
    _logs->setCurrentWidget(_current->logs());
    _current->selectStation(item == root ? _current->settings().ca : item->data(0, Qt::UserRole).toUInt());
    statusBar()->clearMessage();
    updateStatus();
}

void MainWindow::removeConnection()
{
    auto *view = _current;
    if (!view->root() || view->connected())
        return;
    const int index = _tree->indexOfTopLevelItem(view->root());
    setWindowModified(true);
    _ids.remove(view->id());
    _views.remove(view->root());
    {
        const QSignalBlocker blocker(_tree);
        delete _tree->takeTopLevelItem(index);
    }
    _points->removeWidget(view);
    _logs->removeWidget(view->logs());
    view->logs()->deleteLater();
    view->deleteLater();
    if (_views.isEmpty()) {
        _current = createView();
        statusBar()->clearMessage();
        updateStatus();
    } else {
        auto *next = _tree->topLevelItem(qMin(index, _tree->topLevelItemCount() - 1));
        if (_tree->currentItem() == defaultItem(next))
            selectItem(defaultItem(next));
        else
            _tree->setCurrentItem(defaultItem(next));
    }
}

void MainWindow::updateStatus()
{
    _addStation->setEnabled(_current->root() && (!_current->settings().serial || !_current->settings().ca));
    _toggle->setText(_current->connected() ? "Disconnect" : "Connect");
    _toggle->setEnabled(_current->root());
    _showTraffic->setEnabled(_current->root());
    _showEvents->setEnabled(_current->root());
    _edit->setEnabled(_current->root() && !_current->busy());
    _remove->setEnabled(_current->root() && !_current->connected());
    _startTransfer->setEnabled(_current->canStartTransfer());
    for (auto *action : {_interrogate, _group, _counters, _read, _allStations, _clock, _command})
        action->setEnabled(_current->canRequest());
    const auto icon = _current->root() ? _current->root()->icon(0) : AppIcons::statusDot(StatusKind::Inactive);
    _indicator->setPixmap(icon.pixmap(16, 16));
    _state->setText(_current->state());
    _counts->setText(_current->counts());
}

void MainWindow::setSessionPath(const QString &path)
{
    _sessionPath = path;
    const auto title = path.isEmpty() ? QStringLiteral("Connections") : QFileInfo(path).fileName();
    setWindowTitle("QNeutron — " + title + "[*]");
    setWindowModified(false);
}

bool MainWindow::save(bool saveAs)
{
    if (!saveAs && !_sessionPath.isEmpty())
        return saveSession(_sessionPath);

    QFileDialog dialog(this, "Save session", _sessionPath, "QNeutron sessions (*.qns)");
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix("qns");
    return dialog.exec() == QDialog::Accepted && saveSession(dialog.selectedFiles().first());
}

bool MainWindow::saveSession(const QString &path)
{
    SessionFile::Connections entries;
    for (int i = 0; i < _tree->topLevelItemCount(); ++i)
        entries.append(_views.value(_tree->topLevelItem(i))->snapshot());
    QString error;
    if (!SessionFile::write(path, entries, error)) {
        QMessageBox::warning(this, "Cannot save session", error);
        return false;
    }
    setSessionPath(path);
    return true;
}

bool MainWindow::openSession(const QString &path)
{
    SessionFile::Connections entries;
    QString error;
    auto read = [&] {
        if (SessionFile::read(path, entries, error))
            return true;
        QMessageBox::warning(this, "Cannot open session", error);
        return false;
    };
    const bool modified = isWindowModified();
    if (!read() || !confirmClose())
        return false;
    // Save or Save As may have just replaced the file we validated.
    if (modified && !isWindowModified() && QFileInfo(_sessionPath) == QFileInfo(path) && !read())
        return false;
    replaceSession(path, entries);
    return true;
}

bool MainWindow::confirmClose()
{
    bool connected = false;
    for (auto *view : std::as_const(_views))
        connected |= view->connected();
    if (!isWindowModified() && !connected)
        return true;
    QMessageBox prompt(QMessageBox::Question, "Close session",
                       isWindowModified() ? "Save changes to the current session?" : "Close the current session?",
                       QMessageBox::Cancel, this);
#ifdef Q_OS_MACOS
    // Use the embedded artwork even when macOS still resolves an older bundle icon.
    prompt.setIconPixmap(QIcon(QStringLiteral(":/icons/QNeutron.png")).pixmap(QSize(64, 64), devicePixelRatioF()));
#endif
    if (connected)
        prompt.setInformativeText("All active connections in this session will be disconnected.");
    if (isWindowModified()) {
        prompt.addButton(QMessageBox::Save);
        prompt.addButton(QMessageBox::Discard);
        prompt.setDefaultButton(QMessageBox::Save);
    } else {
        prompt.addButton(QMessageBox::Close);
        prompt.setDefaultButton(QMessageBox::Cancel);
    }
    const int choice = prompt.exec();
    if (choice == QMessageBox::Save)
        return save(false);
    return choice == QMessageBox::Discard || choice == QMessageBox::Close;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!confirmClose()) {
        event->ignore();
        return;
    }
    for (auto *view : std::as_const(_views))
        view->closeConnection();
    event->accept();
}

void MainWindow::replaceSession(const QString &path, const SessionFile::Connections &entries)
{
    for (auto *view : std::as_const(_views))
        view->closeConnection();
    _views.clear();
    _ids.clear();
    _tree->clear();
    _current = nullptr;
    while (_points->count()) {
        delete _logs->widget(0);
        delete _points->widget(0);
    }
    _current = createView();
    for (const auto &entry : entries)
        appendConnection(entry);
    if (!entries.isEmpty())
        _tree->setCurrentItem(defaultItem(_tree->topLevelItem(0)));
    statusBar()->clearMessage();
    setSessionPath(path);
    updateStatus();
}
