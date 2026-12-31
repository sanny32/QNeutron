#include "iec60870/connectioncontroller.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>
#include <QtIec104/qiec104server.h>
#include <QtIec104/qiec104serversession.h>
#include <QtIec60870Core/qiecslaveapplication.h>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    using Type = ControlCommand::Type;
    using Mode = ControlCommand::Mode;
    const ControlCommand single{100, Type::Single, true, Mode::Direct};
    const ControlCommand dual{101, Type::Double, false, Mode::SelectBeforeOperate};
    const auto time = QDateTime::fromString("2026-03-01T10:11:12.123Z", Qt::ISODateWithMs);
    QIec104Server server;
    bool clockReceived = false;
    int executions = 0;
    QObject::connect(&server, &QIec104Server::sessionOpened, [&](QIec104ServerSession *session) {
        QIecAsduValidator validator;
        validator.profile = QIecAsduValidator::Profile::Iec104;
        auto *slave = new QIecSlaveApplication(*session, 42, validator, session);
        QObject::connect(slave, &QIecSlaveApplication::serviceRequested, [&, slave](quint64 id, QIecAsdu a) {
            const auto *stamp = std::get_if<QIecCP56Time2a>(&a.objects.first().timestamp);
            clockReceived = a.type() == QIecTypeId::C_CS_NA_1 && stamp && stamp->toDateTime() == time;
            slave->confirmService(id, clockReceived);
        });
        auto *commands = slave->commands();
        using Policy = QIecCommandHandler::Mode;
        commands->configure(100, QIecTypeId::C_SC_NA_1, Policy::Direct);
        commands->configure(101, QIecTypeId::C_DC_NA_1, Policy::SelectBeforeOperate);
        QObject::connect(commands, &QIecCommandHandler::commandRequested, [&, commands](quint64 id, QIecAsdu a) {
            const auto &obj = a.objects.first();
            const auto *sc = std::get_if<QIecSingleCommand>(&obj.payload);
            const auto *dc = std::get_if<QIecDoubleCommand>(&obj.payload);
            const bool valid = (obj.address == 100 && sc && sc->value && !sc->select)
                || (obj.address == 101 && dc && dc->value == QIecDoubleCommandState::Off && !dc->select);
            commands->confirm(id, valid);
            if (valid) {
                ++executions;
                commands->complete(id);
            }
        });
    });
    server.listen(QHostAddress::LocalHost, 0);
    ConnectionController client;
    if (!server.isListening() || client.sendCommand(42, single))
        return 1;
    QStringList events;
    QEventLoop loop;
    QObject::connect(&client, &ConnectionController::operationEvent, [&](const QString &event) {
        events.append(event);
        if (!client.busy())
            loop.quit();
    });
    QObject::connect(&client, &ConnectionController::readyChanged, &loop, &QEventLoop::quit);
    auto wait = [&] {
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        timer.start(2000);
        loop.exec();
        return timer.isActive() && !client.busy();
    };
    ConnectionSettings settings;
    settings.ca = 42;
    settings.port = server.serverPort();
    client.open(settings);
    if (!wait() || client.sendCommand(0, single) || client.sendCommand(65535, single)
        || client.sendCommand(42, {0, Type::Single, true, Mode::Direct}))
        return 2;
    if (!client.synchronizeClock(42, time) || !client.busy() || client.sendCommand(42, single)
        || !wait() || !clockReceived || !events.last().contains("Completed"))
        return 3;
    if (!client.sendCommand(42, single) || !wait() || executions != 1 || !events.last().contains("Completed"))
        return 4;
    if (!client.sendCommand(42, dual) || !wait() || executions != 2 || !events.last().contains("Completed")
        || !events.last().contains("Select before operate, value=Off")
        || events.filter("Selection confirmed").size() != 1
        || events.filter("Activation confirmed").size() != 2)
        return 5;
    if (!client.sendCommand(42, {100, Type::Single, false, Mode::Direct})
        || !wait() || executions != 2 || !events.last().contains("Rejected"))
        return 6;
    if (!client.sendCommand(42, dual))
        return 7;
    client.close();
    return client.busy() || client.hasEndpoint() || !events.last().contains("Cancelled") ? 8 : 0;
}
