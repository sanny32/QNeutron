#include "iec60870/connectioncontroller.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>
#include <limits>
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
    QIecAsdu received;
    const QList<ControlCommand> extended{
        {102, Type::Regulating, 1, Mode::Direct, 2},
        {103, Type::Normalized, -0.5, Mode::Direct},
        {104, Type::Scaled, -32768, Mode::Direct},
        {105, Type::Floating, 1.25, Mode::Direct},
        {106, Type::BitString, 0xffffffffu, Mode::Direct},
        {107, Type::Single, 1, Mode::Direct, 1, true},
        {108, Type::Double, 0, Mode::Direct, 3, true},
        {109, Type::Regulating, 0, Mode::SelectBeforeOperate, 1, true},
        {110, Type::Normalized, 0.25, Mode::SelectBeforeOperate, 0, true},
        {111, Type::Scaled, 32767, Mode::Direct, 0, true},
        {112, Type::Floating, -3.25, Mode::Direct, 0, true},
        {113, Type::BitString, 0x80000001u, Mode::Direct, 0, true}
    };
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
        for (const auto &cmd : extended) {
            const auto type = QIecTypeId(cmd.ioa < 107 ? cmd.ioa - 102 + 47 : cmd.ioa - 107 + 58);
            commands->configure(cmd.ioa, type, cmd.mode == Mode::Direct ? Policy::Direct : Policy::SelectBeforeOperate);
        }
        QObject::connect(commands, &QIecCommandHandler::commandRequested, [&, commands](quint64 id, QIecAsdu a) {
            const auto &obj = a.objects.first();
            const auto *sc = std::get_if<QIecSingleCommand>(&obj.payload);
            const auto *dc = std::get_if<QIecDoubleCommand>(&obj.payload);
            received = a;
            const bool valid = obj.address >= 102 || (obj.address == 100 && sc && sc->value && !sc->select)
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
    auto manual = dual;
    manual.mode = Mode::Select;
    if (!client.sendCommand(42, manual) || !wait() || executions != 2 || !events.last().contains("Select, value=Off"))
        return 9;
    manual.mode = Mode::Cancel;
    if (!client.sendCommand(42, manual) || !wait() || executions != 2
        || !events.last().contains("Cancel selection") || !events.last().contains("Completed"))
        return 10;
    manual.mode = Mode::Direct;
    if (!client.sendCommand(42, manual) || !wait() || executions != 2 || !events.last().contains("Rejected"))
        return 11;
    manual.mode = Mode::Select;
    if (!client.sendCommand(42, manual) || !wait() || executions != 2)
        return 12;
    manual.mode = Mode::Direct;
    if (!client.sendCommand(42, manual) || !wait() || executions != 3 || !events.last().contains("Completed"))
        return 13;
    for (const auto &cmd : extended) {
        const int before = executions;
        if (!client.sendCommand(42, cmd) || !wait() || executions != before + 1
            || !events.last().contains("Completed") || !events.last().contains("value="))
            qFatal("Command IOA %u failed: %s", cmd.ioa, qPrintable(events.last()));
        const auto &obj = received.objects.first();
        const auto *stamp = std::get_if<QIecCP56Time2a>(&obj.timestamp);
        if (obj.address != cmd.ioa || bool(stamp) != cmd.timed
            || (stamp && qAbs(stamp->toDateTime().msecsTo(QDateTime::currentDateTimeUtc())) > 5000))
            return 14;
        const auto &p = obj.payload;
        switch (cmd.type) {
        case Type::Single:
            if (std::get<QIecSingleCommand>(p).qualifier != 1) return 15;
            break;
        case Type::Double:
            if (std::get<QIecDoubleCommand>(p).qualifier != 3) return 16;
            break;
        case Type::Regulating: {
            auto rc = std::get<QIecRegulatingCommand>(p);
            if (rc.qualifier != cmd.pulse || (rc.direction == QIecRegulatingCommand::Direction::Higher) != bool(cmd.value))
                return 17;
            break;
        }
        case Type::Normalized:
            if (std::get<QIecNormalizedSetpoint>(p).rawValue != cmd.value * 32768) return 18;
            break;
        case Type::Scaled:
            if (std::get<QIecScaledSetpoint>(p).value != cmd.value) return 19;
            break;
        case Type::Floating:
            if (std::get<QIecFloatSetpoint>(p).value != cmd.value) return 20;
            break;
        case Type::BitString:
            if (std::get<QIecBitStringCommand>(p).value != cmd.value) return 21;
            break;
        }
    }
    const QList<ControlCommand> invalid{
        {1, Type::Single, 2}, {1, Type::Double, 1, Mode::Direct, 4},
        {1, Type::Scaled, 0.5}, {1, Type::Scaled, 32768}, {1, Type::Normalized, 1},
        {1, Type::Floating, std::numeric_limits<double>::infinity()},
        {1, Type::BitString, 1, Mode::Select}, {1, Type::BitString, -1, Mode::Direct},
        {1, Type::BitString, 4294967296.0, Mode::Direct}
    };
    for (const auto &cmd : invalid)
        if (client.sendCommand(42, cmd))
            return 22;
    if (!client.sendCommand(42, dual))
        return 7;
    client.close();
    return client.busy() || client.hasEndpoint() || !events.last().contains("Cancelled") ? 8 : 0;
}
