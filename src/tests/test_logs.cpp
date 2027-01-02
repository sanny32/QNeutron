#include "logactions.h"
#include "apptheme.h"
#include "mainwindow.h"
#include "style/appstyle.h"
#include <QtWidgets>

namespace {
void choose(QTableWidget *table, const QString &action, const QString &path)
{
    QTimer::singleShot(0, [path] {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            qFatal("Expected file chooser");
        dialog->selectFile(path);
        static_cast<QDialog *>(dialog)->accept();
    });
    table->findChild<QAction *>(action)->trigger();
}

void filters(QWidget *page, const QMap<QString, QString> &values, bool reset = false, bool accept = true)
{
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            qFatal("Expected filter dialog");
        if (reset)
            dialog->findChild<QPushButton *>("resetLogFilters")->click();
        for (auto [key, value] : values.asKeyValueRange()) {
            if (auto *input = dialog->findChild<QLineEdit *>(key))
                input->setText(value);
            else
                dialog->findChild<QComboBox *>(key)->setCurrentText(value);
        }
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        buttons->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
    });
    page->findChild<QAction *>("logFilters")->trigger();
}

QByteArray read(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Cannot open log");
    return file.readAll();
}
}

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    QTemporaryDir dir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    app.setOrganizationName("QNeutronTests");
    app.setStyle(new AppStyle);
    {
        AppTheme theme;
        MainWindow mainWindow(theme);
        mainWindow.show();
        auto *trafficAction = mainWindow.findChild<QAction *>("showTrafficLog");
        auto *eventsAction = mainWindow.findChild<QAction *>("showEventsLog");
        if (!trafficAction || !eventsAction || trafficAction->isEnabled() || eventsAction->isEnabled())
            return 36;
        ConnectionSettings settings;
        settings.name = "First";
        mainWindow.addConnection(settings);
        if (!trafficAction->isEnabled() || !eventsAction->isEnabled())
            return 37;
        eventsAction->trigger();
        eventsAction->trigger();
        auto *events = mainWindow.findChild<QTableView *>("eventsWindow");
        if (!events || !events->isVisible() || !events->window()->windowTitle().contains("First")
            || mainWindow.findChildren<QDialog *>("logWindow").size() != 1)
            return 38;
        settings.name = "Second";
        ++settings.port;
        mainWindow.addConnection(settings);
        trafficAction->trigger();
        auto *traffic = mainWindow.findChild<QTableView *>("trafficWindow");
        if (!traffic || !traffic->isVisible() || !traffic->window()->windowTitle().contains("Second"))
            return 39;
    }
    QTabWidget tabs;
    tabs.setDocumentMode(true);
    tabs.setWindowTitle("Station A");
    auto *log = new LogActions(&tabs, true);
    auto *events = new LogActions(&tabs, false);
    tabs.show();
    auto *table = log->findChild<QTableWidget *>("traffic");
    const auto seq = QByteArray::fromHex("680f00000200018203000100e903000100");
    const auto start = QByteArray::fromHex("680407000000");
    log->appendFrame("first", true, seq, {});
    log->appendFrame("second", false, start, {});
    auto *more = log->findChild<QAction *>("logFilters");
    auto *corner = tabs.findChild<QToolButton *>("openLogWindow");
    if (!corner || corner->icon().isNull() || log->findChild<QLineEdit *>() || log->findChild<QComboBox *>())
        return 16;
    for (int width : {440, 1280}) {
        tabs.resize(width, 200);
        app.processEvents();
        if (table->geometry() != log->rect() || tabs.width() > width || !corner->isVisible())
            return 17;
    }
    tabs.resize(520, 200);
    app.processEvents();
    corner->setAttribute(Qt::WA_UnderMouse);
    const int top = corner->mapTo(&tabs, QPoint()).y();
    const int bottom = table->mapTo(&tabs, QPoint()).y() - top - corner->height();
    if (top < 3 || bottom < 3 || qAbs(top - bottom) > 2)
        return 33;
    corner->setAttribute(Qt::WA_UnderMouse, false);
    corner->click();
    app.processEvents();
    auto *window = log->findChild<QDialog *>("logWindow");
    if (!window || window->isModal() || !window->isVisible() || !window->windowTitle().contains("Station A"))
        return 18;
    auto *toolbar = window->findChild<QToolBar *>("logToolbar");
    auto aligned = [](QDialog *dialog) {
        auto *bar = dialog->findChild<QToolBar *>("logToolbar");
        auto *search = dialog->findChild<QLineEdit *>("logSearch");
        auto *separator = dialog->findChild<QFrame *>("logSeparator");
        auto *table = dialog->findChild<QTableView *>();
        return bar && search && separator && table && separator->isVisible()
            && separator->height() == 1 && separator->width() == table->width()
            && separator->y() > bar->geometry().bottom() && separator->y() + 1 == table->y()
            && search->isVisible() && search->x() > bar->geometry().right()
            && qAbs(search->geometry().center().y() - bar->geometry().center().y()) <= 1
            && !dialog->findChild<QPushButton *>("resetLogFilters");
    };
    window->resize(760, 340);
    app.processEvents();
    auto *funnel = window->findChild<QToolButton *>("trafficFilters");
    auto *popup = window->findChild<QFrame *>("trafficFilterPopup");
    auto *search = window->findChild<QLineEdit *>("logSearch");
    auto *ioa = window->findChild<QLineEdit *>("logIoa");
    if (!aligned(window) || !funnel || !funnel->isVisible() || funnel->icon().isNull()
        || !popup || popup->isVisible() || ioa->isVisible() || window->width() > 760)
        return 29;
    const auto normal = funnel->icon().cacheKey();
    for (auto name : {"pauseLog", "recordLog", "saveLog", "clearLog", "logSettings"}) {
        auto *button = toolbar->findChild<QToolButton *>(name);
        if (!button || !button->isVisible() || button->icon().isNull() || !button->defaultAction()
            || button->toolButtonStyle() != Qt::ToolButtonIconOnly || button->toolTip().isEmpty())
            return 30;
    }
    corner->click();
    auto *expanded = window->findChild<QTableView *>("trafficWindow");
    if (!expanded || expanded->model() != table->model() || log->findChildren<QDialog *>("logWindow").size() != 1)
        return 22;
    funnel->click();
    app.processEvents();
    if (!popup->isVisible() || !ioa->isVisible())
        return 35;
    ioa->setText("1002");
    popup->close();
    if (search->text() != "ioa:1002" || funnel->icon().cacheKey() == normal)
        return 40;
    search->setText("first ca:1 ioa:1002 cot:3 type:1");
    if (window->findChild<QLineEdit *>("logCa")->text() != "1"
        || window->findChild<QLineEdit *>("logCot")->text() != "3"
        || window->findChild<QLineEdit *>("logAsdu")->text() != "1")
        return 41;
    if (expanded->isRowHidden(0))
        return 42;
    search->setText("ioa:999");
    if (!expanded->isRowHidden(0) || ioa->text() != "999")
        return 43;
    search->setText("ioa:1002");
    if (expanded->isRowHidden(0) || !expanded->isRowHidden(1) || table->isRowHidden(1))
        return 23;
    log->appendFrame("third", false, start, {});
    if (!expanded->isRowHidden(2) || table->isRowHidden(2))
        return 27;
    search->clear();
    if (!ioa->text().isEmpty() || funnel->icon().cacheKey() != normal)
        return 44;
    if (expanded->isRowHidden(2))
        return 28;
    table->removeRow(2);
    tabs.setCurrentWidget(events);
    app.processEvents();
    corner->click();
    auto *eventWindow = events->findChild<QDialog *>("logWindow");
    if (!eventWindow || !eventWindow->findChild<QTableView *>("eventsWindow") || eventWindow->findChild<QComboBox *>())
        return 24;
    app.processEvents();
    if (!aligned(eventWindow) || eventWindow->findChild<QToolButton *>("trafficFilters"))
        return 34;
    auto *pauseButton = eventWindow->findChild<QToolButton *>("pauseLog");
    const auto pauseIcon = pauseButton->icon().cacheKey();
    pauseButton->click();
    if (pauseButton->icon().cacheKey() == pauseIcon || pauseButton->toolTip() != "Resume")
        return 31;
    events->append({"00:00", "Paused"});
    if (events->findChild<QTableWidget *>()->rowCount() || !tabs.tabText(1).contains("Paused"))
        return 25;
    pauseButton->click();
    if (events->findChild<QTableWidget *>()->rowCount() != 1)
        return 26;
    events->findChild<QTableWidget *>()->setRowCount(0);
    eventWindow->close();
    window->close();
    app.sendPostedEvents(nullptr, QEvent::DeferredDelete);
    tabs.setCurrentWidget(log);
    const QMap<QString, QString> values{{"logIoa", "1002"}, {"logAsdu", "1"}, {"logCa", "1"},
                                        {"logCot", "3"}, {"logSearch", "e9 03"},
                                        {"logDirection", "RX"}, {"logFormat", "I"}};
    filters(log, values);
    filters(log, {}, true, false);
    if (table->isRowHidden(0) || !table->isRowHidden(1) || more->text() != "Filters (7)…")
        return 1;
    for (auto name : {"logIoa", "logCa", "logCot", "logAsdu", "logSearch"}) {
        filters(log, {{name, "17"}});
        if (!table->isRowHidden(0))
            return 2;
        filters(log, {{name, values.value(name)}});
    }
    filters(log, {{"logAsdu", "m_sp"}});
    tabs.resize(440, 200);
    app.processEvents();
    if (log->findChild<QLineEdit *>())
        return 19;
    const auto saved = dir.filePath("traffic.csv");
    choose(table, "saveLog", saved);
    if (read(saved).contains("second") || !read(saved).contains("first"))
        return 3;
    QWidget parent;
    LogActions::openLog(&parent, saved);
    auto *archive = parent.findChild<QTableWidget *>("traffic");
    if (!archive || archive->rowCount() != 1 || archive->findChild<QAction *>("recordLog"))
        return 4;
    filters(archive, {{"logIoa", "1002"}});
    if (archive->isRowHidden(0))
        return 5;
    bool highlighted = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(app.activeModalWidget());
        auto *tree = dialog->findChild<QTreeWidget *>();
        const auto items = tree->findItems("IOA", Qt::MatchExactly | Qt::MatchRecursive);
        if (items.size() == 1) {
            tree->setCurrentItem(items.first());
            auto marks = dialog->findChild<QPlainTextEdit *>()->extraSelections();
            highlighted = marks.size() == 1 && marks.first().cursor.selectedText() == "E9 03 00";
        }
        dialog->reject();
    });
    archive->cellDoubleClicked(0, 0);
    if (!highlighted)
        return 6;

    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(app.activeModalWidget());
        dialog->findChild<QSpinBox *>("logRows")->setValue(2);
        dialog->findChild<QSpinBox *>("logRotate")->setValue(1);
        dialog->accept();
    });
    table->findChild<QAction *>("logSettings")->trigger();
    QFile occupied(dir.filePath("live_001.csv"));
    if (!occupied.open(QIODevice::WriteOnly))
        return 7;
    occupied.write("existing");
    occupied.close();
    auto *record = table->findChild<QAction *>("recordLog");
    const auto recordIcon = record->icon().cacheKey();
    choose(table, "recordLog", dir.filePath("live.csv"));
    if (record->icon().cacheKey() == recordIcon || record->icon().isNull())
        return 32;
    auto *pause = log->findChild<QAction *>("pauseLog");
    pause->trigger();
    for (int i = 0; i < 20; ++i)
        log->appendFrame(QString::number(i), i % 2, seq, {});
    if (table->item(0, 0)->text() != "first" || read(occupied.fileName()) != "existing"
        || !QFileInfo::exists(dir.filePath("live_002.csv")))
        return 8;
    pause->trigger();
    if (table->rowCount() != 2 || table->item(0, 0)->text() != "18" || table->item(1, 0)->text() != "19"
        || !table->isRowHidden(0) || table->isRowHidden(1))
        return 9;
    table->findChild<QAction *>("recordLog")->trigger();
    bool stillFiltered = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(app.activeModalWidget());
        dialog->findChild<QPushButton *>("resetLogFilters")->click();
        log->appendFrame("during edit", false, start, {});
        stillFiltered = table->isRowHidden(1);
        dialog->reject();
    });
    more->trigger();
    if (!stillFiltered || !table->isRowHidden(1))
        return 21;
    filters(log, {}, true);
    if (table->isRowHidden(1) || more->text() != "Filters…")
        return 20;
    int count = 0;
    for (auto name : QDir(dir.path()).entryList({"live*.csv"}, QDir::Files)) {
        if (name == "live_001.csv")
            continue;
        const auto data = read(dir.filePath(name));
        if (data.size() > 1024 || !QString::fromUtf8(data).startsWith("Time,RX/TX,Format,ASDU,CA,Summary,HEX"))
            return 10;
        count += data.count("\r\n") - 1;
    }
    if (count != 20)
        return 11;
    const QString message = "Ошибка, \"порт\"\nНедоступен";
    events->append({"12:00", message});
    events->append({"12:01", "Connected"});
    filters(events, {{"logSearch", "ошибка"}});
    auto *eventTable = events->findChild<QTableWidget *>();
    if (!eventTable->isRowHidden(1) || eventTable->isRowHidden(0))
        return 12;
    const auto eventFile = dir.filePath("events.csv");
    choose(eventTable, "saveLog", eventFile);
    LogActions::openLog(&parent, eventFile);
    auto *loaded = parent.findChild<QTableWidget *>("events");
    if (!loaded || loaded->rowCount() != 1 || loaded->item(0, 1)->text() != message)
        return 13;
    QTabWidget serialTabs;
    auto *serial = new LogActions(&serialTabs, true);
    ConnectionSettings line;
    line.serial = true;
    line.line.linkAddressSize = 2;
    line.line.application = {1, 1, 2};
    serial->appendFrame("101", true, QByteArray::fromHex("680a0a685301002d01082a0102813816"), line);
    const auto serialFile = dir.filePath("serial.csv");
    choose(serial->findChild<QTableWidget *>(), "saveLog", serialFile);
    QWidget serialParent;
    LogActions::openLog(&serialParent, serialFile);
    filters(&serialParent, {{"logIoa", "513"}, {"logCot", "8"}});
    auto *serialTable = serialParent.findChild<QTableWidget *>();
    if (serialTable->rowCount() != 1 || serialTable->isRowHidden(0))
        return 15;
    bool rejected = false;
    QTimer::singleShot(0, [&] {
        if (auto *box = qobject_cast<QMessageBox *>(app.activeModalWidget())) {
            rejected = true;
            box->accept();
        }
    });
    LogActions::openLog(&parent, occupied.fileName());
    return rejected ? 0 : 14;
}
