#include "mainwindow.h"
#include "apptheme.h"
#include "connectionview.h"
#include "style/appstyle.h"
#include <QtWidgets>
#include <QtIec104/qiec104server.h>
#include <QtIec104/qiec104serversession.h>
#include <QtIec60870Core/qiecslaveapplication.h>

namespace {
struct Station
{
    QIec104Server server;
    int requests = 0;
    int clockSyncs = 0;

    bool start(bool value)
    {
        QObject::connect(&server, &QIec104Server::sessionOpened, [this, value](QIec104ServerSession *session) {
            QIecAsduValidator validator;
            validator.profile = QIecAsduValidator::Profile::Iec104;
            auto *slave = new QIecSlaveApplication(*session, 42, validator, session);
            QObject::connect(slave, &QIecSlaveApplication::interrogationRequested,
                             [this, slave, value](quint64 id, quint8, quint8) {
                ++requests;
                QIecAsdu points;
                points.typeId = QIecTypeId::M_SP_NA_1;
                points.objects.append({100, QIecSinglePoint{value, {}}, {}});
                slave->respondToInterrogation(id, {points});
            });
            QObject::connect(slave, &QIecSlaveApplication::serviceRequested, [this, slave](quint64 id, QIecAsdu a) {
                if (a.type() == QIecTypeId::C_CS_NA_1)
                    ++clockSyncs;
                slave->confirmService(id, true);
            });
        });
        server.listen(QHostAddress::LocalHost, 0);
        return server.isListening();
    }
};

template<typename Predicate>
bool waitFor(Predicate done)
{
    QDeadlineTimer deadline(2500);
    while (!done() && !deadline.hasExpired()) {
        QEventLoop loop;
        QTimer::singleShot(10, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return done();
}

int sharedConnectionTest(AppTheme &theme)
{
    int sockets = 0;
    QList<quint16> requests;
    QIec104Server server;
    QObject::connect(&server, &QIec104Server::sessionOpened, [&](QIec104ServerSession *session) {
        ++sockets;
        QObject::connect(session, &QIecEndpoint::asduReceived, [&, session](QIecAsdu a) {
            if (a.type() != QIecTypeId::C_IC_NA_1)
                return;
            requests.append(a.commonAddress);
            a.cause.code = QIecCause::ActivationConfirmation;
            session->sendAsdu(a);
            QIecAsdu data;
            data.commonAddress = a.commonAddress;
            data.typeId = QIecTypeId::M_SP_NA_1;
            data.cause.code = QIecCause::InterrogatedByStation;
            data.objects.append({100, QIecSinglePoint{a.commonAddress == 1, {}}, {}});
            session->sendAsdu(data);
            a.cause.code = QIecCause::ActivationTermination;
            session->sendAsdu(a);
        });
    });
    server.listen(QHostAddress::LocalHost, 0);
    QTemporaryDir dir;
    if (!server.isListening() || !dir.isValid())
        return 1;
    const auto path = dir.filePath("shared.qns");
    MainWindow window(theme);
    window.show();
    auto *tree = window.findChild<QTreeWidget *>();
    auto *gi = window.findChild<QAction *>("generalInterrogation");
    ConnectionSettings settings;
    settings.port = server.serverPort();
    settings.name = "Gateway";
    window.openConnection(settings);
    settings.ca = 2;
    settings.name = "Feeder";
    window.openConnection(settings);
    auto *root = tree->topLevelItem(0);
    if (tree->topLevelItemCount() != 1 || root->childCount() != 2 || tree->currentItem() != root->child(1)
        || !waitFor([&] { return gi->isEnabled(); }))
        return 2;
    auto *points = window.findChild<QTableWidget *>("points");
    gi->trigger();
    settings.ca = 1;
    settings.name.clear();
    window.openConnection(settings);
    if (!waitFor([&] { return gi->isEnabled() && points->rowCount() == 1; })
        || !points->isRowHidden(0) || root->childCount() != 2)
        return 3;
    gi->trigger();
    if (!waitFor([&] { return gi->isEnabled() && points->rowCount() == 2; })
        || sockets != 1 || requests != QList<quint16>{2, 1} || points->isRowHidden(1)
        || points->item(1, 3)->text() != "On" || points->item(0, 3)->text() != "Off")
        return 4;
    points->item(1, 1)->setText("First");
    points->item(0, 1)->setText("Second");
    if (!window.saveSession(path))
        return 5;
    settings.ca = 2;
    window.openConnection(settings);
    if (window.isWindowModified() || root->childCount() != 2 || points->isRowHidden(0))
        return 6;
    auto *addStation = window.findChild<QAction *>("addStation");
    if (!addStation || !addStation->isEnabled())
        return 13;
    QTimer::singleShot(0, [] {
        auto *dialog = QApplication::activeModalWidget();
        auto *name = dialog->findChild<QLineEdit *>("stationName");
        auto *address = dialog->findChild<QSpinBox *>("commonAddress");
        auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        if (!name->text().isEmpty() || address->value() != 3)
            qFatal("Expected an empty name and the first free station address");
        address->setValue(2);
        if (ok->isEnabled())
            qFatal("Adding a duplicate station address must be blocked");
        name->setText("  Reserve  ");
        address->setValue(5);
        if (!ok->isEnabled())
            qFatal("A free station address must be accepted");
        ok->click();
    });
    addStation->trigger();
    if (!window.isWindowModified() || root->childCount() != 3 || sockets != 1
        || tree->currentItem() != root->child(2) || tree->currentItem()->text(0) != "Reserve (CA 5)")
        return 7;
    auto *shared = window.findChild<ConnectionView *>();
    QTimer::singleShot(0, [] {
        auto *dialog = QApplication::activeModalWidget();
        dialog->findChild<QSpinBox *>("commonAddress")->setValue(4);
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    shared->editStation();
    gi->trigger();
    if (!waitFor([&] { return gi->isEnabled() && requests.last() == 4; }) || sockets != 1)
        return 15;
    window.closeConnection();
    if (!window.saveSession(path) || !window.openSession(path))
        return 8;
    root = tree->topLevelItem(0);
    if (tree->topLevelItemCount() != 1 || root->childCount() != 3 || gi->isEnabled()
        || !root->child(1)->text(0).contains("Feeder") || !root->text(0).contains("Gateway"))
        return 9;
    auto *view = window.findChild<ConnectionView *>();
    const auto saved = view->snapshot();
    if (saved.points.value({1, 100}).name != "First" || saved.points.value({2, 100}).name != "Second"
        || saved.stations.value(4) != "Reserve")
        return 10;

    QTimer::singleShot(0, [] {
        auto *dialog = QApplication::activeModalWidget();
        if (dialog->findChild<QComboBox *>("protocol") || !dialog->findChild<QLineEdit *>("host")->isVisible()
            || dialog->findChild<QComboBox *>("serialPort")->isVisible())
            qFatal("Unexpected protocol fields in TCP connection editor");
        if (dialog->findChild<QSpinBox *>("commonAddress"))
            qFatal("Multi-station connection exposes a common address");
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    window.findChild<QAction *>("editConnection")->trigger();
    if (window.isWindowModified() || view->settings().ca != saved.settings.ca || root->childCount() != 3)
        return 16;

    // Legacy files used one entry per CA, even for the same TCP endpoint.
    QString error;
    settings.ca = 1;
    SessionConnection first{1, settings, {{{1, 100}, {"One"}}}, {}};
    settings.ca = 2;
    SessionConnection second{2, settings, {{{2, 100}, {"Two"}}}, {}};
    if (!SessionFile::write(path, {first, second}, error) || !window.openSession(path)
        || tree->topLevelItemCount() != 1 || tree->topLevelItem(0)->childCount() != 2
        || window.findChild<ConnectionView *>()->snapshot().points.size() != 2)
        return 11;
    settings.ca = 3;
    settings.port = server.serverPort() == 2404 ? 2405 : 2404;
    window.addConnection(settings);
    QTimer::singleShot(0, [&] {
        auto *dialog = QApplication::activeModalWidget();
        dialog->findChild<QSpinBox *>("tcpPort")->setValue(server.serverPort());
        QTimer::singleShot(0, [] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            for (auto *button : box->buttons()) {
                if (box->buttonRole(button) == QMessageBox::AcceptRole) {
                    button->click();
                    return;
                }
            }
        });
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    window.findChild<QAction *>("editConnection")->trigger();
    if (tree->topLevelItemCount() != 1 || tree->topLevelItem(0)->childCount() != 3
        || tree->currentItem()->data(0, Qt::UserRole).toUInt() != 3)
        return 14;
    settings.serial = true;
    settings.line.portName = "TestPort";
    window.addConnection(settings);
    window.addConnection(settings);
    return tree->topLevelItemCount() == 3 && !addStation->isEnabled() ? 0 : 12;
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setStyle(new AppStyle);
    AppTheme theme;
    if (app.arguments().contains("--shared"))
        return sharedConnectionTest(theme);
    Station first, second;
    if (!first.start(true) || !second.start(false))
        return 1;
    MainWindow window(theme);
    window.show();
    auto *tree = window.findChild<QTreeWidget *>();
    auto *gi = window.findChild<QAction *>("generalInterrogation");
    auto *clock = window.findChild<QAction *>("clockSync");
    auto *toggle = window.findChild<QAction *>("toggleConnection");
    auto *edit = window.findChild<QAction *>("editConnection");
    if (!edit || edit->isEnabled())
        return 16;
    auto *remove = window.findChild<QAction *>("removeConnection");
    ConnectionSettings settings;
    settings.ca = 42;
    settings.port = first.server.serverPort();
    window.openConnection(settings);
    settings.port = second.server.serverPort();
    window.openConnection(settings);
    auto views = window.findChildren<ConnectionView *>();
    if (tree->topLevelItemCount() != 2 || views.size() != 2)
        return 2;
    auto *a = views[0];
    auto *b = views[1];
    if (!waitFor([&] { return a->canRequest() && b->canRequest(); }) || !b->isVisible())
        return 3;
    auto *pointsA = a->findChild<QTableWidget *>("points");
    auto *pointsB = b->findChild<QTableWidget *>("points");
    gi->trigger();
    if (edit->isEnabled())
        return 17;
    tree->setCurrentItem(a->root()->child(0));
    if (!gi->isEnabled() || b->canRequest() || !a->logs()->isVisible())
        return 4;
    gi->trigger();
    if (!waitFor([&] { return a->canRequest() && b->canRequest(); })
        || first.requests != 1 || second.requests != 1
        || pointsA->rowCount() != 1 || pointsB->rowCount() != 1
        || pointsA->item(0, 3)->text() != "On" || pointsB->item(0, 3)->text() != "Off")
        return 5;

    pointsA->item(0, 1)->setText("Breaker");
    a->findChild<QLineEdit *>("pointSearch")->setText("hidden");
    auto rename = [edit](const QString &name) {
        QTimer::singleShot(0, [name] {
            auto *dialog = QApplication::activeModalWidget();
            dialog->findChild<QLineEdit *>("connectionName")->setText(name);
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        edit->trigger();
    };
    rename("  Main  ");
    if (a->root()->text(0) != "Main (" + a->settings().endpoint() + ")" || !a->canRequest()
        || !pointsA->isRowHidden(0) || pointsA->item(0, 3)->text() != "On" || !b->settings().name.isEmpty())
        return 23;
    rename("   ");
    if (a->root()->text(0) != a->settings().endpoint() || !a->canRequest())
        return 24;
    tree->setCurrentItem(b->root()->child(0));
    if (!b->isVisible() || !b->logs()->isVisible() || a->logs()->isVisible()
        || !pointsB->item(0, 1)->text().isEmpty() || pointsB->isRowHidden(0))
        return 6;
    QTimer::singleShot(0, [] {
        if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
            dialog->accept();
    });
    clock->trigger();
    if (!waitFor([&] { return b->canRequest(); }) || first.clockSyncs || second.clockSyncs != 1)
        return 7;
    auto hasClock = [](ConnectionView *view) {
        return !view->logs()->findChild<QTableWidget *>("traffic")->findItems("C_CS_NA_1", Qt::MatchExactly).isEmpty();
    };
    if (hasClock(a) || !hasClock(b) || remove->isEnabled())
        return 8;
    toggle->trigger();
    if (gi->isEnabled() || !remove->isEnabled() || !a->canRequest()
        || pointsB->item(0, 4)->text() != "Stale" || pointsA->item(0, 4)->text() != "Good")
        return 9;
    toggle->trigger();
    if (!waitFor([&] { return b->canRequest(); }) || tree->topLevelItemCount() != 2)
        return 10;
    if (pointsB->item(0, 4)->text() != "Stale")
        return 14;
    gi->trigger();
    if (!waitFor([&] { return b->canRequest() && pointsB->item(0, 4)->text() == "Good"; }))
        return 15;
    Station replacement;
    if (!replacement.start(true) || !edit->isEnabled())
        return 18;
    pointsB->item(0, 1)->setText("Second");
    auto changePort = [&](bool apply) {
        QTimer::singleShot(0, [&, apply] {
            auto *dialog = QApplication::activeModalWidget();
            auto *port = dialog->findChild<QSpinBox *>("tcpPort");
            if (!port || port->value() != second.server.serverPort())
                qFatal("Expected the selected RTU's TCP port");
            port->setValue(replacement.server.serverPort());
            QTimer::singleShot(0, [apply] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (!box)
                    qFatal("Expected a disconnect prompt");
                for (auto *button : box->buttons()) {
                    if (box->buttonRole(button) == (apply ? QMessageBox::AcceptRole : QMessageBox::RejectRole)) {
                        button->click();
                        return;
                    }
                }
                qFatal("Missing disconnect prompt button");
            });
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        edit->trigger();
    };
    changePort(false);
    if (!b->canRequest() || b->settings().port != second.server.serverPort())
        return 19;
    changePort(true);
    if (b->connected() || !hasClock(b) || !a->canRequest() || b->settings().port != replacement.server.serverPort()
        || !b->root()->text(0).contains(QString::number(replacement.server.serverPort()))
        || pointsB->item(0, 1)->text() != "Second" || !pointsB->item(0, 3)->text().isEmpty())
        return 20;
    toggle->trigger();
    if (!waitFor([&] { return b->canRequest(); }))
        return 21;
    gi->trigger();
    if (!waitFor([&] { return b->canRequest() && replacement.requests == 1; })
        || pointsB->item(0, 3)->text() != "On" || second.requests != 2)
        return 22;
    toggle->trigger();
    remove->trigger();
    if (tree->topLevelItemCount() != 1 || !a->isVisible() || !pointsA->isRowHidden(0)
        || pointsA->item(0, 1)->text() != "Breaker")
        return 11;
    gi->trigger();
    if (!waitFor([&] { return first.requests == 2 && gi->isEnabled(); }) || second.requests != 2)
        return 12;
    window.closeConnection();
    remove->trigger();
    return tree->topLevelItemCount() || toggle->isEnabled() || gi->isEnabled() ? 13 : 0;
}
