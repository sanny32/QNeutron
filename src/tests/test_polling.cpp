#include "connectionview.h"
#include "dialogs/connectiondialog.h"
#include "mainwindow.h"
#include "apptheme.h"
#include "style/appstyle.h"
#include <QtWidgets>
#include <QtIec104/qiec104server.h>
#include <QtIec104/qiec104serversession.h>

namespace {
template<typename Predicate>
bool waitFor(Predicate done, int ms = 2500)
{
    QDeadlineTimer deadline(ms);
    while (!done() && !deadline.hasExpired()) {
        QEventLoop loop;
        QTimer::singleShot(10, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return done();
}

bool settingsTest(const QString &path)
{
    ConnectionDialog dialog({});
    dialog.show();
    auto *advanced = dialog.findChild<QPushButton *>("advanced");
    auto *ok = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
    if (!advanced || dialog.findChild<QSpinBox *>("t1"))
        return false;
    auto edit = [&](auto check, QDialogButtonBox::StandardButton result) {
        QTimer::singleShot(0, [&] {
            auto *panel = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!panel || panel->parentWidget() != &dialog)
                qFatal("Missing advanced settings dialog");
            for (auto *label : panel->findChildren<QLabel *>()) {
                if (label->buddy() && (label->toolTip().isEmpty() || label->toolTip() != label->buddy()->toolTip()))
                    qFatal("Missing advanced field tooltip");
            }
            for (auto *box : panel->findChildren<QCheckBox *>())
                if (box->toolTip().isEmpty())
                    qFatal("Missing advanced checkbox tooltip");
            auto spin = [panel](QString name) { return panel->findChild<QSpinBox *>(name); };
            auto *buttons = panel->findChild<QDialogButtonBox *>();
            auto aligned = [panel](QString left, QString right) {
                const auto a = panel->findChild<QWidget *>(left)->geometry().center().y();
                const auto b = panel->findChild<QWidget *>(right)->geometry().center().y();
                return qAbs(a - b) <= 1;
            };
            if (spin("t0")) {
                if (!aligned("t0", "autoStart") || !aligned("t1", "autoReconnect")
                    || !aligned("t2", "reconnectMs") || !aligned("t3", "originator") || !aligned("k", "timeoutMs"))
                    qFatal("Misaligned IEC 104 settings");
            } else if (!aligned("parity", "responseMs") || !aligned("linkMode", "pollMs")
                       || !aligned("ioaSize", "timeoutMs")) {
                qFatal("Misaligned IEC 101 settings");
            }
            check(panel, spin, buttons->button(QDialogButtonBox::Ok));
            if (!buttons->button(result)->isEnabled())
                qFatal("Cannot close advanced settings");
            buttons->button(result)->click();
        });
        advanced->click();
    };
    const auto size = dialog.size();
    edit([](QDialog *, auto spin, QPushButton *apply) {
        spin("t2")->setValue(15);
        if (apply->isEnabled() || spin("linkSize"))
            qFatal("Invalid TCP settings");
        spin("t1")->setValue(20);
        spin("w")->setValue(15);
        if (apply->isEnabled())
            qFatal("W must not exceed K");
        spin("k")->setValue(18);
    }, QDialogButtonBox::Ok);
    if (dialog.size() != size || dialog.result())
        return false;
    edit([](QDialog *, auto spin, QPushButton *) {
        if (spin("k")->value() != 18)
            qFatal("TCP draft was lost");
        spin("k")->setValue(30);
    }, QDialogButtonBox::Cancel);
    auto *protocol = dialog.findChild<QComboBox *>("protocol");
    protocol->setCurrentIndex(1);
    dialog.findChild<QComboBox *>("serialPort")->setCurrentText("TestPort");
    dialog.findChild<QSpinBox *>("linkAddress")->setValue(400);
    if (ok->isEnabled())
        return false;
    edit([](QDialog *panel, auto spin, QPushButton *apply) {
        if (spin("t1") || apply->isEnabled())
            qFatal("Expected one-byte link address validation");
        panel->findChild<QComboBox *>("linkMode")->setCurrentIndex(1);
        spin("linkSize")->setValue(2);
        spin("masterAddress")->setValue(333);
        spin("caSize")->setValue(1);
        spin("ioaSize")->setValue(2);
        spin("cotSize")->setValue(1);
        if (spin("originator")->isEnabled())
            qFatal("Unexpected originator for one-byte COT");
        spin("stopBits")->setValue(2);
        spin("responseMs")->setValue(1500);
        spin("retries")->setValue(4);
    }, QDialogButtonBox::Ok);
    protocol->setCurrentIndex(0);
    edit([](QDialog *, auto spin, QPushButton *) {
        if (spin("k")->value() != 18)
            qFatal("Cancel changed TCP settings");
    }, QDialogButtonBox::Cancel);
    protocol->setCurrentIndex(1);
    ok->click();
    const auto s = dialog.settings();
    if (!dialog.result() || !s.serial || s.line.linkAddress != 400 || s.line.masterAddress != 333
        || s.line.parity != QSerialPort::EvenParity || s.line.mode != QIec101Parameters::Mode::Balanced || s.line.stopBits != QSerialPort::TwoStop
        || s.line.responseTimeoutMs != 1500 || s.line.maxRetries != 4 || s.maxIoa() != 65535 || s.maxCa() != 254)
        return false;
    SessionFile::Connections loaded;
    QString error;
    if (!SessionFile::write(path, {{1, s}}, error) || !SessionFile::read(path, loaded, error)
        || !s.sameConnectionParameters(loaded.first().settings))
        return false;
    auto bad = s;
    bad.ca = 255;
    if (!SessionFile::write(path, {{1, bad}}, error) || SessionFile::read(path, loaded, error))
        return false;
    bad = {};
    bad.tcp.t2 = bad.tcp.t1;
    return SessionFile::write(path, {{1, bad}}, error) && !SessionFile::read(path, loaded, error);
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setStyle(new AppStyle);
    QTemporaryDir dir;
    const auto path = dir.filePath("polling.qns");
    if (!dir.isValid() || !settingsTest(path))
        return 1;
    QIec104Server server;
    QList<QIecAsdu> requests;
    QPointer<QIec104ServerSession> peer;
    int sessions = 0;
    bool ignore = false;
    QObject::connect(&server, &QIec104Server::sessionOpened, [&](QIec104ServerSession *session) {
        ++sessions;
        peer = session;
        QObject::connect(session, &QIecEndpoint::asduReceived, [&, session](QIecAsdu a) {
            requests.append(a);
            if (ignore)
                return;
            if (a.type() == QIecTypeId::C_RD_NA_1) {
                a.typeId = QIecTypeId::M_SP_NA_1;
                a.cause.code = QIecCause::Request;
                a.objects.first().payload = QIecSinglePoint{true, {}};
            } else {
                a.cause.code = QIecCause::ActivationConfirmation;
                session->sendAsdu(a);
                a.cause.code = QIecCause::ActivationTermination;
            }
            session->sendAsdu(a);
        });
    });
    server.listen(QHostAddress::LocalHost, 0);
    if (!server.isListening())
        return 2;
    ConnectionSettings settings;
    settings.port = server.serverPort();
    settings.originator = 17;
    settings.timeoutMs = 400;
    settings.autoReconnect = true;
    settings.reconnectMs = 150;
    settings.tcp.autoStart = false;
    SessionConnection entry{1, settings};
    entry.stations.insert(2, "Second");
    entry.polling.insert(1, {true, 0});
    entry.polling.insert(2, {true, 1});
    QString error;
    AppTheme theme;
    MainWindow window(theme);
    if (!SessionFile::write(path, {entry}, error) || !window.openSession(path))
        return 3;
    auto *view = window.findChild<ConnectionView *>();
    auto *client = view->findChild<ConnectionController *>();
    auto action = [&](QString name) { return window.findChild<QAction *>(name); };
    action("toggleConnection")->trigger();
    if (!waitFor([&] { return action("startTransfer")->isEnabled(); }) || view->canRequest() || !requests.isEmpty())
        return 4;
    action("startTransfer")->trigger();
    auto received = [&](int count) {
        return waitFor([&] { return requests.size() >= count && view->canRequest(); });
    };
    if (!received(2) || requests[0].commonAddress != 1 || requests[1].commonAddress != 2
        || requests[0].cause.originatorAddress != 17 || sessions != 1)
        return 5;
    if (!received(3) || requests[2].commonAddress != 2)
        return 6;
    auto *tree = window.findChild<QTreeWidget *>();
    tree->setCurrentItem(view->root()->child(1));
    QTimer::singleShot(0, [] {
        auto *dialog = QApplication::activeModalWidget();
        dialog->findChild<QSpinBox *>("pollSeconds")->setValue(0);
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    view->editStation();
    tree->setCurrentItem(view->root()->child(0));
    action("interrogateAll")->trigger();
    if (!received(5) || requests[3].commonAddress != 1 || requests[4].commonAddress != 2)
        return 7;
    auto select = [&](QString name, int value) {
        QTimer::singleShot(0, [value] {
            auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                qFatal("Expected request dialog");
            if (dialog->inputMode() == QInputDialog::IntInput)
                dialog->setIntValue(value);
            else
                dialog->setTextValue(QString::number(value));
            dialog->accept();
        });
        action(name)->trigger();
    };
    select("groupInterrogation", 16);
    if (!received(6) || std::get<QIecInterrogationCommand>(requests[5].objects.first().payload).qualifier != 36)
        return 8;
    select("counterInterrogation", 3);
    if (!received(7) || std::get<QIecCounterInterrogationCommand>(requests[6].objects.first().payload).request != 3)
        return 9;
    select("readPoint", 1234);
    if (!received(8) || requests[7].objects.first().address != 1234 || requests[7].cause.originatorAddress != 17
        || view->findChild<QTableWidget *>("points")->rowCount() != 1)
        return 10;
    if (client->interrogate(1, 17) || client->interrogateCounters(1, 6) || client->readPoint(1, 0))
        return 11;
    ignore = true;
    QString result;
    QObject::connect(client, &ConnectionController::operationEvent, [&](QString text) { result = text; });
    if (!client->interrogate(1) || !waitFor([&] { return result.contains("Timed out"); }, 900))
        return 12;
    ignore = false;
    peer->close();
    if (!waitFor([&] { return sessions == 2 && client->canStartTransfer(); }))
        return 13;
    const int count = requests.size();
    client->startTransfer();
    if (!received(count + 2))
        return 14;
    peer->close();
    if (!waitFor([&] { return view->state().contains("Reconnecting"); }))
        return 15;
    window.closeConnection();
    if (waitFor([&] { return sessions > 2; }, 350) || view->connected())
        return 16;
    return 0;
}
