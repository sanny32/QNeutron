#include "mainwindow.h"
#include "iec60870/connectioncontroller.h"
#include "dialogs/connectiondialog.h"
#include <QClipboard>
#include <QCheckBox>
#include "dialogs/commanddialog.h"
#include <QFileDialog>
#include <QMessageBox>
#include <QInputDialog>
#include <QPlainTextEdit>
#include <QDialogButtonBox>
#include <QSpinBox>
#include <QPushButton>
#include <QPainter>
#include <QStyleOptionButton>
#include <QStyleOptionViewItem>
#include <QComboBox>
#include <QApplication>
#include <QTableWidget>
#include <QTabBar>
#include <QHelpEvent>
#include <QToolTip>
#include <QTreeWidget>
#include <QLineEdit>
#include <QLayout>
#include "apptheme.h"
#include "style/appstyle.h"
#include "style/apppalette.h"
#include <QAction>
#include <QMenu>
#include <QToolButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QtIec104/qiec104server.h>
#include <QtIec104/qiec104serversession.h>
#include <QtIec60870Core/qiecslaveapplication.h>

///
/// \brief Checks the primary action independently of the current pointer position.
///
static bool primaryButtonMatches(QPushButton *button, QStyle::State state, QColor background)
{
    QStyleOptionButton option;
    option.initFrom(button);
    option.state = QStyle::State_Enabled | state;
    option.text = button->text();
    QImage image(button->size(), QImage::Format_RGB32);
    image.fill(Qt::black);
    QPainter painter(&image);
    button->style()->drawControl(QStyle::CE_PushButton, &option, &painter, button);
    painter.end();
    if (image.pixelColor(image.width() / 4, image.height() / 4) != background
        || image.pixelColor(image.width() / 4, image.height() * 3 / 4) != background)
        return false;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = image.width() / 4; x < image.width() * 3 / 4; ++x) {
            const auto pixel = image.pixelColor(x, y);
            if (pixel.red() > 235 && pixel.green() > 235 && pixel.blue() > 235)
                return true;
        }
    }
    return false;
}

static bool testCommandDialog()
{
    using Type = ControlCommand::Type;
    using Mode = ControlCommand::Mode;
    if (ControlCommand::forPoint("M_ME_TF_1") != Type::Floating || ControlCommand::forPoint("M_ME_TE_1") != Type::Scaled
        || ControlCommand::forPoint("M_ST_TB_1") != Type::Regulating || ControlCommand::forPoint("M_BO_NA_1") != Type::BitString
        || ControlCommand::forPoint("M_ME_TD_1") != Type::Normalized || ControlCommand::forPoint("M_DP_TB_1") != Type::Double)
        return false;
    CommandDialog dialog("Test station", 0, Type::Regulating, nullptr);
    dialog.show();
    auto *type = dialog.findChild<QComboBox *>("commandType");
    auto *choice = dialog.findChild<QComboBox *>("commandChoice");
    auto *mode = dialog.findChild<QComboBox *>("commandMode");
    auto *pulse = dialog.findChild<QComboBox *>("commandPulse");
    auto *timed = dialog.findChild<QCheckBox *>("commandTimed");
    auto *number = dialog.findChild<QLineEdit *>("commandValue");
    auto *send = dialog.findChild<QPushButton *>("sendCommandButton");
    if (type->count() != 7 || mode->count() != 4 || send->isEnabled() || !pulse->isVisible())
        return false;
    auto *address = dialog.findChild<QSpinBox *>("commandIoa");
    auto *editor = address->findChild<QLineEdit *>();
    if (!editor->text().isEmpty() || editor->placeholderText() != "Enter address")
        return false;
    if (choice->currentIndex() != -1 || choice->count() != 2 || choice->placeholderText() != "Choose value")
        return false;
    choice->setCurrentIndex(1);
    if (send->isEnabled())
        return false;
    editor->insert("123");
    if (address->value() != 123 || !send->isEnabled())
        return false;
    editor->selectAll();
    editor->backspace();
    if (!editor->text().isEmpty() || address->value() != 0 || send->isEnabled())
        return false;
    address->stepUp();
    if (editor->text() != "1")
        return false;
    address->setValue(123);
    type->setCurrentIndex(int(Type::Single));
    if (send->isEnabled() || choice->currentIndex() != -1 || choice->itemText(0) != "Off")
        return false;
    choice->setCurrentIndex(0);
    if (!send->isEnabled())
        return false;
    type->setCurrentIndex(int(Type::Regulating));
    choice->setCurrentIndex(1);
    pulse->setCurrentIndex(2);
    timed->click();
    if (!type->currentText().contains("C_RC_TA_1") || choice->currentText() != "Higher" || !send->isEnabled())
        return false;
    QTimer::singleShot(0, [] {
        auto *confirm = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!confirm || !confirm->text().contains("Long pulse") || !confirm->text().contains("Higher")
            || confirm->defaultButton() != confirm->button(QMessageBox::Cancel))
            qFatal("Missing command confirmation");
        confirm->reject();
    });
    send->click();
    if (!dialog.isVisible())
        return false;
    type->setCurrentIndex(int(Type::Normalized));
    number->setText("1");
    if (send->isEnabled() || pulse->isVisible() || !number->isVisible())
        return false;
    number->setText("-0,5");
    if (!send->isEnabled())
        return false;
    type->setCurrentIndex(int(Type::BitString));
    number->setText("0x100000000");
    if (send->isEnabled() || mode->isEnabled() || mode->currentData().toInt() != int(Mode::Direct))
        return false;
    number->setText("0xFFFFFFFF");
    if (!send->isEnabled())
        return false;
    QTimer::singleShot(0, [] {
        auto *confirm = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!confirm || !confirm->text().contains("0xffffffff") || !confirm->text().contains("C_BO_TA_1"))
            qFatal("Incorrect bit string confirmation");
        confirm->button(QMessageBox::Yes)->click();
    });
    send->click();
    const auto cmd = dialog.command();
    return dialog.result() == QDialog::Accepted && cmd.timed && cmd.ioa == 123 && cmd.value == 0xffffffffu
        && cmd.type == Type::BitString && cmd.mode == Mode::Direct && cmd.pulse == 0;
}

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    QTemporaryDir settingsDir;
    if (!settingsDir.isValid())
        return 7;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    app.setOrganizationName("QNeutronTests");
    app.setStyle(new AppStyle);
    AppTheme theme;
    theme.applySavedMode();
    MainWindow window(theme);
    auto *gi = window.findChild<QAction *>("generalInterrogation");
    auto *clock = window.findChild<QAction *>("clockSync");
    auto *command = window.findChild<QAction *>("sendCommand");
    if (!clock || !command || clock->isEnabled() || command->isEnabled())
        return 24;
    auto *table = window.findChild<QTableWidget *>("points");
    if (!gi || !table || table->rowCount() || gi->isEnabled())
        return 5;
    if (app.arguments().contains("--offline")) {
        window.show();
        app.processEvents();
        auto *button = window.findChild<QToolButton *>("themeButton");
        if (!button || button->icon().isNull() || !button->menu() || button->menu()->actions().size() != 3)
            return 8;
        auto *controller = window.findChild<ConnectionController *>();
        auto *tree = window.findChild<QTreeWidget *>();
        auto *search = window.findChild<QLineEdit *>("pointSearch");
        if (!controller || !tree || !search)
            return 12;
        if (window.focusWidget() != tree)
            return 19;
        auto *connectButton = window.findChild<QPushButton *>();
        if (!connectButton)
            return 20;
        auto renderButton = [connectButton](QStyle::State state) {
            QStyleOptionButton option;
            option.initFrom(connectButton);
            option.state = QStyle::State_Enabled | state;
            option.features = QStyleOptionButton::Flat;
            option.icon = connectButton->icon();
            option.iconSize = connectButton->iconSize();
            option.text = connectButton->text();
            QImage image(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            connectButton->style()->drawControl(QStyle::CE_PushButton, &option, &painter, connectButton);
            painter.end();
            return image;
        };
        const auto idle = renderButton(QStyle::State_None);
        const auto hover = renderButton(QStyle::State_MouseOver);
        if (renderButton(QStyle::State_HasFocus) != idle || idle == hover
            || renderButton(QStyle::State_Sunken) == hover)
            return 21;
        window.addConnection({});
        auto *root = tree->topLevelItem(0);
        QIecAsdu sample;
        sample.commonAddress = 1;
        sample.typeId = QIecTypeId::M_SP_NA_1;
        sample.cause.code = QIecCause::Spontaneous;
        sample.objects.append({1001, QIecSinglePoint{true, {}}, {}});
        sample.objects.append({1002, QIecSinglePoint{false, {}}, {}});
        controller->asduReceived(sample);
        if (table->rowCount() != 2 || !(table->item(0, 1)->flags() & Qt::ItemIsEditable))
            return 13;
        table->item(0, 1)->setText("Local mode");
        controller->asduReceived(sample);
        search->setText("LOCAL");
        if (table->isRowHidden(0) || !table->isRowHidden(1) || table->item(0, 1)->text() != "Local mode")
            return 14;
        search->clear();
        controller->frameTransferred(QByteArray::fromHex("680e0000000064010600010000000014"), false);
        controller->frameTransferred(QByteArray::fromHex("680e00000200010103000100e9030001"), true);
        auto showTip = [](QTableWidget *view, int column, QPoint pos = {}) {
            const auto index = view->model()->index(0, column);
            if (pos.isNull())
                pos = view->visualRect(index).center();
            QHelpEvent event(QEvent::ToolTip, pos, view->viewport()->mapToGlobal(pos));
            QStyleOptionViewItem option;
            option.initFrom(view);
            return view->itemDelegate()->helpEvent(&event, view, option, index);
        };
        auto *traffic = window.findChild<QTableWidget *>("traffic");
        if (!traffic || showTip(traffic, 1) || showTip(table, 1))
            return 30;
        if (!showTip(table, 2) || !QToolTip::text().contains("Single point")
            || !QToolTip::text().contains("No timestamp") || showTip(table, 2, QPoint(1, 1)))
            return 54;
        table->scrollToItem(table->item(0, 5));
        if (!showTip(table, 4) || !QToolTip::text().contains("Good —")
            || !showTip(table, 5) || !QToolTip::text().contains("Spontaneous (COT 3)"))
            return 55;
        table->scrollToItem(table->item(0, 0));
        traffic->selectAll();
        traffic->findChild<QAction *>("copyHex")->trigger();
        const QString firstFrame = "68 0E 00 00 00 00 64 01 06 00 01 00 00 00 00 14";
        if (app.clipboard()->text() != firstFrame + "\n68 0E 00 00 02 00 01 01 03 00 01 00 E9 03 00 01")
            return 33;
        traffic->findChild<QAction *>("copyRows")->trigger();
        const auto lines = app.clipboard()->text().split('\n');
        if (lines.size() != 2 || !lines[0].contains("\tTX\t") || !lines[1].contains("\tRX\t"))
            return 34;
        bool inspected = false;
        QTimer::singleShot(0, [&] {
            auto *dialog = qobject_cast<QDialog *>(app.activeModalWidget());
            inspected = dialog->findChild<QPlainTextEdit *>()->toPlainText() == firstFrame;
            dialog->reject();
        });
        traffic->cellDoubleClicked(0, 1);
        if (!inspected)
            return 35;
        auto *events = window.findChild<QTableWidget *>("events");
        controller->linkError("Test event");
        const int eventCount = events->rowCount();
        events->selectRow(eventCount - 1);
        events->findChild<QAction *>("copyRows")->trigger();
        if (!app.clipboard()->text().endsWith("\tTest event") || events->findChild<QAction *>("copyHex"))
            return 36;
        auto chooseCsv = [&](QTableWidget *log, const QString &action) {
            const auto path = settingsDir.filePath(log->objectName() + action);
            QTimer::singleShot(0, [path] {
                auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                if (!dialog || dialog->acceptMode() != QFileDialog::AcceptSave)
                    qFatal("Expected a save dialog");
                dialog->selectFile(path);
                static_cast<QDialog *>(dialog)->accept();
            });
            log->findChild<QAction *>(action)->trigger();
            return path + ".csv";
        };
        auto readCsv = [](const QString &path) {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly))
                qFatal("Could not read exported log");
            return QString::fromUtf8(file.readAll());
        };
        traffic->selectRow(1);
        const auto frames = readCsv(chooseCsv(traffic, "saveLog"));
        if (!frames.startsWith("Time,RX/TX,Format,ASDU,CA,Summary,HEX\r\n")
            || !frames.contains("," + firstFrame + "\r\n")
            || !frames.endsWith(",68 0E 00 00 02 00 01 01 03 00 01 00 E9 03 00 01\r\n"))
            return 38;
        controller->linkError("Ошибка, \"порт\"\nНедоступен");
        const auto messages = readCsv(chooseCsv(events, "saveLog"));
        if (!messages.startsWith("Time,Event\r\n") || !messages.contains(",Test event\r\n")
            || !messages.endsWith(",\"Ошибка, \"\"порт\"\"\nНедоступен\"\r\n"))
            return 39;
        const auto trafficPath = chooseCsv(traffic, "recordLog");
        const auto eventsPath = chooseCsv(events, "recordLog");
        auto *recordTraffic = traffic->findChild<QAction *>("recordLog");
        auto *recordEvents = events->findChild<QAction *>("recordLog");
        if (recordTraffic->text() != "Stop recording" || recordEvents->text() != "Stop recording"
            || readCsv(trafficPath) != "Time,RX/TX,Format,ASDU,CA,Summary,HEX\r\n"
            || readCsv(eventsPath) != "Time,Event\r\n")
            return 40;
        QTimer::singleShot(0, [] {
            auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            prompt->button(QMessageBox::Yes)->click();
        });
        traffic->findChild<QAction *>("clearLog")->trigger();
        if (traffic->rowCount() || events->rowCount() != eventCount + 1
            || traffic->findChild<QAction *>("saveLog")->isEnabled())
            return 37;
        controller->frameTransferred(QByteArray::fromHex("680407000000"), false);
        controller->linkError("First event");
        const auto recorded = readCsv(trafficPath);
        if (!recorded.endsWith(",68 04 07 00 00 00\r\n") || !readCsv(eventsPath).contains(",First event\r\n"))
            return 41;
        recordTraffic->trigger();
        controller->frameTransferred(QByteArray::fromHex("68040b000000"), true);
        controller->linkError("Second event");
        recordEvents->trigger();
        controller->linkError("After stop");
        if (readCsv(trafficPath) != recorded || !readCsv(eventsPath).endsWith(",Second event\r\n"))
            return 42;
        const int nameWidth = table->columnWidth(1);
        table->setColumnWidth(1, 45);
        if (!showTip(table, 1) || QToolTip::text() != "Local mode")
            return 31;
        const QPoint blank(table->columnViewportPosition(1) + 5, table->rowViewportPosition(1) + table->rowHeight(1) + 5);
        if (table->indexAt(blank).isValid() || showTip(table, 1, blank)
            || showTip(table, 1, table->visualItemRect(table->item(0, 2)).center()))
            return 53;
        table->setColumnWidth(1, nameWidth);
        if (showTip(table, 1))
            return 32;
        controller->readyChanged(true);
        tree->setCurrentItem(root->child(0));
        if (!gi->isEnabled() || table->item(0, 4)->icon().isNull())
            return 15;
        table->selectRow(0);
        for (auto *action : {clock, command}) {
            if (!action->isEnabled() || action->icon().isNull())
                return 25;
            bool valid = false;
            QTimer::singleShot(0, [&] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog)
                    return;
                auto *ioa = dialog->findChild<QSpinBox *>();
                valid = action == clock ? dialog->windowTitle() == "Clock sync"
                                        : ioa && ioa->value() == table->item(0, 0)->text().toInt();
                dialog->reject();
            });
            action->trigger();
            if (!valid)
                return 26;
        }
        if (!testCommandDialog())
            return 55;
        table->item(1, 1)->setText("Interlock active");
        const auto actions = button->menu()->actions();
        for (int i : {2, 1, 0}) {
            actions[i]->trigger();
            app.processEvents();
            if (!actions[i]->isChecked() || theme.mode() != AppTheme::Mode(i))
                return 9;
            if (i && AppPalette::isDark(table->palette()) != (i == 2))
                return 10;
            for (auto *grid : window.findChildren<QTableWidget *>()) {
                for (auto group : {QPalette::Active, QPalette::Inactive}) {
                    for (auto role : {QPalette::Highlight, QPalette::HighlightedText}) {
                        if (grid->palette().color(group, role) != tree->palette().color(group, role))
                            return 50;
                    }
                }
            }
            auto *filter = window.findChild<QComboBox *>("pointQuality");
            if (!filter || filter->count() < 2)
                return 57;
            filter->showPopup();
            auto *list = filter->view();
            list->setCurrentIndex(list->model()->index(1, 0));
            app.processEvents();
            const auto popup = list->viewport()->grab().toImage();
            const auto selected = list->visualRect(list->currentIndex()).intersected(list->viewport()->rect());
            const auto point = QPoint(selected.right() - 8, selected.center().y()) * popup.devicePixelRatio();
            filter->hidePopup();
            if (!popup.valid(point) || popup.pixelColor(point) != table->palette().color(QPalette::Highlight)
                || list->palette().highlightedText() != table->palette().highlightedText())
                return 58;
            const bool dark = AppPalette::isDark(tree->palette());
            QMenu context(&window);
            context.addAction("Group interrogation...");
            auto *action = context.addAction("Counter interrogation...");
            context.addAction("Read point...");
            context.ensurePolished();
            context.adjustSize();
            context.setActiveAction(action);
            const auto menuImage = context.grab().toImage();
            const auto row = context.actionGeometry(action);
            const int itemY = qRound(row.center().y() * menuImage.devicePixelRatio());
            const int adjacentY = qRound(context.actionGeometry(context.actions().first()).center().y()
                                         * menuImage.devicePixelRatio());
            for (int x : {0, menuImage.width() - 1}) {
                if (menuImage.pixelColor(x, itemY) != menuImage.pixelColor(x, adjacentY))
                    return 61;
            }
            const auto samplePoint = QPoint(row.right() - 8, row.center().y()) * menuImage.devicePixelRatio();
            if (menuImage.pixelColor(samplePoint) != table->palette().color(QPalette::Highlight)
                || context.palette().highlightedText() != table->palette().highlightedText())
                return 56;
            for (int y : {row.top(), row.bottom()}) {
                const auto edge = QPoint(row.center().x(), y) * menuImage.devicePixelRatio();
                if (menuImage.pixelColor(edge) != menuImage.pixelColor(samplePoint))
                    return 59;
            }
            if (tree->palette().color(QPalette::Highlight) != QColor(dark ? 0x57351f : 0xfff0e0)
                || tree->palette().highlightedText() != tree->palette().text()
                || app.palette().color(QPalette::Accent) != QColor(dark ? 0xff8c26 : 0xf58220))
                return 51;
            auto *tabs = window.findChild<QTabBar *>();
            for (int active : {1, 0}) {
                tabs->setCurrentIndex(active);
                const auto image = tabs->grab().toImage();
                auto sample = [&](int index, int offset) {
                    const auto rect = tabs->tabRect(index);
                    return image.pixelColor(QPoint(rect.center().x(), rect.bottom() - offset) * image.devicePixelRatio());
                };
                if (sample(active, 0) != tabs->palette().color(QPalette::Accent)
                    || sample(1 - active, 0) != tabs->palette().color(QPalette::Mid)
                    || sample(active, 3) != tabs->palette().color(QPalette::Window)
                    || sample(1 - active, 3) != tabs->palette().color(QPalette::Base))
                    return 43;
            }
            auto renderRow = [root](QAbstractItemView *view, QStyle::State state) {
                QStyleOptionViewItem option;
                option.initFrom(view);
                option.state = QStyle::State_Enabled | QStyle::State_Active | state;
                option.rect = QRect(0, 0, 260, 32);
                option.features = QStyleOptionViewItem::HasDisplay | QStyleOptionViewItem::HasDecoration;
                option.text = root->text(0);
                option.icon = root->icon(0);
                option.decorationSize = view->iconSize();
                QImage image(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
                image.fill(option.palette.base().color());
                QPainter painter(&image);
                view->style()->drawControl(QStyle::CE_ItemViewItem, &option, &painter, view);
                return image;
            };
            const auto focus = QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange;
            for (QAbstractItemView *view : QList<QAbstractItemView *>{tree, events, traffic, table, list}) {
                if (renderRow(view, focus) != renderRow(view, QStyle::State_None)
                    || renderRow(view, focus | QStyle::State_Selected) != renderRow(view, QStyle::State_Selected))
                    return 29;
            }
            if (i) {
                ConnectionDialog dialog({}, &window);
                if (!dialog.findChild<QSpinBox *>("commonAddress"))
                    qFatal("New connection requires a common address");
                dialog.show();
                app.processEvents();
                auto hasButtonBar = [](QDialog &target) {
                    const auto *buttons = target.findChild<QDialogButtonBox *>();
                    if (!buttons)
                        return false;
                    const auto image = target.grab().toImage();
                    const auto y = buttons->mapTo(&target, buttons->rect().center()).y();
                    const bool dark = AppPalette::isDark(target.palette());
                    const auto background = dark ? target.palette().color(QPalette::Base) : QColor(0xf8f9fb);
                    const int top = buttons->mapTo(&target, QPoint()).y() - 10;
                    return image.pixelColor(2, 2) == background
                        && image.pixelColor(2, qRound((top - 1) * image.devicePixelRatio())) == (dark ? background : QColor(0xe1e4e8))
                        && image.pixelColor(2, qRound(y * image.devicePixelRatio())) == target.palette().color(QPalette::Window)
                        && image.pixelColor(image.width() - 3, image.height() - 3) == target.palette().color(QPalette::Window);
                };
                auto *footer = dialog.findChild<QWidget *>("footer");
                if (!footer || footer->width() != dialog.width() || !hasButtonBar(dialog)
                    || !footer->findChild<QPushButton *>("advanced"))
                    return 44;
                auto *content = dialog.findChild<QWidget *>("contentArea");
                const auto bodyMargins = content->layout()->contentsMargins();
                const auto footerMargins = footer->layout()->contentsMargins();
                if (bodyMargins.left() != footerMargins.left() || bodyMargins.right() != footerMargins.right())
                    return 52;
                QInputDialog input(&window);
                input.setLabelText("Group");
                input.show();
                app.processEvents();
                if (!hasButtonBar(input))
                    return 45;
                input.close();
                QMessageBox message(QMessageBox::Question, "Confirm", "Continue?", QMessageBox::Yes | QMessageBox::No, &window);
                message.show();
                app.processEvents();
                if (!hasButtonBar(message))
                    return 46;
                message.close();
                auto *box = dialog.findChild<QDialogButtonBox *>();
                if (box->y() != 10 || footer->height() != box->height() + 20)
                    return 48;
                auto *ok = box->button(QDialogButtonBox::Ok);
                auto *host = dialog.findChild<QLineEdit *>("host");
                if (!AppPalette::isDark(dialog.palette()) && host->palette().color(QPalette::Base) != Qt::white)
                    return 47;
                host->setFocus();
                host->selectAll();
                app.processEvents();
                for (auto *edit : dialog.findChildren<QLineEdit *>()) {
                    if (edit->palette().highlight() != table->palette().highlight()
                        || edit->palette().highlightedText() != table->palette().highlightedText())
                        return 60;
                }
                if (!primaryButtonMatches(ok, QStyle::State_None, QColor(0xc45100))
                    || !primaryButtonMatches(ok, QStyle::State_MouseOver, QColor(0xd95c00))
                    || !primaryButtonMatches(ok, QStyle::State_Sunken | QStyle::State_MouseOver, QColor(0xa64500)))
                    return 16;
                host->clear();
                if (ok->isEnabled())
                    return 17;
                auto *protocol = dialog.findChild<QComboBox *>("protocol");
                const auto tcpSize = dialog.size();
                protocol->setCurrentIndex(1);
                app.processEvents();
                if (host->isVisible() || dialog.height() <= tcpSize.height())
                    return 18;
                protocol->setCurrentIndex(0);
                app.processEvents();
                if (!host->isVisible() || dialog.size() != tcpSize)
                    return 28;
            }
            AppTheme restored;
            restored.applySavedMode();
            if (restored.mode() != theme.mode())
                return 11;
        }
        return window.isVisible() && table->isVisible() ? 0 : 6;
    }
    QIec104Server server;
    QObject::connect(&server, &QIec104Server::errorOccurred, [](const QString &error) {
        qWarning() << error;
    });
    QObject::connect(&server, &QIec104Server::sessionOpened, [](QIec104ServerSession *session) {
        QIecAsduValidator validator;
        validator.profile = QIecAsduValidator::Profile::Iec104;
        auto *slave = new QIecSlaveApplication(*session, 42, validator, session);
        QObject::connect(slave, &QIecSlaveApplication::interrogationRequested,
                         [slave](quint64 id, quint8, quint8) {
            QIecAsdu points;
            points.typeId = QIecTypeId::M_SP_NA_1;
            points.objects.append({100, QIecSinglePoint{true, {}}, {}});
            points.objects.append({101, QIecSinglePoint{false, {}}, {}});
            if (!slave->respondToInterrogation(id, {points}))
                QCoreApplication::exit(2);
        });
    });
    server.listen(QHostAddress::LocalHost, 0);
    if (!server.isListening())
        return 1;
    ConnectionSettings settings;
    settings.ca = 42;
    settings.port = server.serverPort();
    bool sent = false;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] {
        if (!sent && gi->isEnabled()) {
            sent = true;
            gi->trigger();
            if (clock->isEnabled() || command->isEnabled())
                app.exit(27);
        }
        if (table->rowCount() == 2) {
            bool ok = !table->isRowHidden(0) && table->item(0, 0)->text() == "100"
                && table->item(0, 3)->text() == "On" && table->item(1, 3)->text() == "Off";
            window.closeConnection();
            app.exit(ok && !gi->isEnabled() && !clock->isEnabled() && !command->isEnabled() ? 0 : 3);
        }
    });
    poll.start(20);
    window.openConnection(settings);
    QTimer::singleShot(5000, [] { QCoreApplication::exit(4); });
    return app.exec();
}
