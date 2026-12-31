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
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setStyle(new AppStyle);
    AppTheme theme;
    Station first, second;
    if (!first.start(true) || !second.start(false))
        return 1;
    MainWindow window(theme);
    window.show();
    auto *tree = window.findChild<QTreeWidget *>();
    auto *gi = window.findChild<QAction *>("generalInterrogation");
    auto *clock = window.findChild<QAction *>("clockSync");
    auto *toggle = window.findChild<QAction *>("toggleConnection");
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
