#include "connectioncontroller.h"
#include "formatters/reading.h"
#include <QtIec101/qiec101master.h>
#include <QtIec104/qiec104client.h>
#include <QtIec60870Core/qiecmasterapplication.h>
#include <utility>

ConnectionController::~ConnectionController()
{
    if (_endpoint) {
        if (_master)
            _master->transactions()->disconnect(this);
        _endpoint->disconnect(this);
        _endpoint->close();
    }
}

namespace {
QString describe(const QIecAsdu &a)
{
    auto text = QString("%1 · CA %2").arg(QIec::toString(a.type())).arg(a.commonAddress);
    if (!a.objects.isEmpty()) {
        const auto &object = a.objects.first();
        if (object.address)
            text += QString(" · IOA %1").arg(object.address);
        if (const auto detail = commandDetail(object, CommandContext::Operation); !detail.isEmpty())
            text += " · " + detail;
    }
    return text;
}

QString resultText(QIecTransaction::State state)
{
    using State = QIecTransaction::State;
    switch (state) {
    case State::Completed: return "Completed";
    case State::Rejected: return "Rejected by station";
    case State::TimedOut: return "Timed out";
    case State::Disconnected: return "Disconnected";
    case State::Cancelled: return "Cancelled locally";
    default: return "Pending";
    }
}
}

void ConnectionController::setReady(bool active)
{
    if (!active) {
        if (auto *master = std::exchange(_master, nullptr)) {
            if (_pending)
                master->transactions()->cancel(_pending);
            master->transactions()->disconnect(this);
            master->deleteLater();
        }
    } else if (!_master) {
        QIecAsduValidator validator;
        if (auto *serial = qobject_cast<QIec101Master *>(_endpoint))
            validator = serial->validator();
        else
            validator.profile = QIecAsduValidator::Profile::Iec104;
        _master = new QIecMasterApplication(*_endpoint, validator, _endpoint);
        auto *manager = _master->transactions();
        connect(manager, &QIecTransactionManager::confirmed, this, [this](QIecTransaction::Handle tx) {
            if (tx->state() == QIecTransaction::State::Selected)
                emit operationEvent(describe(tx->request()) + " · Selection confirmed");
            else if (tx->state() == QIecTransaction::State::AwaitingTermination)
                emit operationEvent(describe(tx->request()) + " · Activation confirmed");
        });
        connect(manager, &QIecTransactionManager::finished, this, [this](QIecTransaction::Handle tx) {
            _pending = 0;
            emit busyChanged(false);
            auto text = describe(tx->request()) + " · " + resultText(tx->state());
            if (tx->request().type() == QIecTypeId::C_IC_NA_1)
                text += QString(" · %1 objects").arg(tx->objectCount());
            emit operationEvent(text);
        });
    }
    emit readyChanged(active);
}

bool ConnectionController::submit(quint16 address,
    const std::function<QIecTransaction::Handle(QIecMasterApplication &)> &start)
{
    if (!_master || busy() || !address || address == 65535)
        return false;
    auto *master = _master;
    auto tx = start(*master);
    if (!tx) {
        emit errorOccurred(master->transactions()->errorString());
        return false;
    }
    if (!tx->isFinished() && master == _master) {
        _pending = tx->id();
        emit busyChanged(true);
        emit operationEvent(describe(tx->request()) + " · Sent");
    }
    return true;
}

bool ConnectionController::interrogate(quint16 address)
{
    return submit(address, [address](auto &master) { return master.interrogate(address); });
}

bool ConnectionController::synchronizeClock(quint16 address, const QDateTime &time)
{
    const auto stamp = QIecCP56Time2a::fromDateTime(time);
    return stamp && submit(address, [&](auto &master) { return master.synchronizeClock(address, *stamp); });
}

bool ConnectionController::sendCommand(quint16 address, const ControlCommand &command)
{
    if (!command.ioa || command.ioa > 0xffffff)
        return false;
    QIecAsdu request;
    request.commonAddress = address;
    if (command.type == ControlCommand::Type::Single) {
        request.typeId = QIecTypeId::C_SC_NA_1;
        request.objects.append({command.ioa, QIecSingleCommand{command.on}, {}});
    } else {
        request.typeId = QIecTypeId::C_DC_NA_1;
        const auto state = command.on ? QIecDoubleCommandState::On : QIecDoubleCommandState::Off;
        request.objects.append({command.ioa, QIecDoubleCommand{state}, {}});
    }
    return submit(address, [&](auto &master) {
        return command.mode == ControlCommand::Mode::SelectBeforeOperate
            ? master.selectAndExecute(request) : master.execute(request);
    });
}

QIecTrafficStatistics ConnectionController::statistics() const
{
    return _endpoint ? _endpoint->statistics() : QIecTrafficStatistics{};
}

void ConnectionController::open(const ConnectionSettings &settings)
{
    close();
    auto *serial = settings.serial ? new QIec101Master(this) : nullptr;
    auto *tcp = settings.serial ? nullptr : new QIec104Client(this);
    if (serial) {
        _endpoint = serial;
        connect(serial, &QIec101Port::linkChanged, this, [this](quint16, bool ready) { setReady(ready); });
        connect(serial, &QIec101Port::linkError, this, [this](quint16, QString error) { emit linkError(error); });
    } else {
        _endpoint = tcp;
        connect(tcp, &QIec104Connection::dataTransferChanged, this, &ConnectionController::setReady);
    }
    connect(_endpoint, &QIecEndpoint::closed, this, &ConnectionController::close);
    connect(_endpoint, &QIecEndpoint::errorOccurred, this, &ConnectionController::errorOccurred);
    connect(_endpoint, &QIecEndpoint::asduReceived, this, &ConnectionController::asduReceived);
    connect(_endpoint, &QIecTransportEndpoint::frameReceived, this,
            [this](const QByteArray &frame) { emit frameTransferred(frame, true); });
    connect(_endpoint, &QIecTransportEndpoint::frameSent, this,
            [this](const QByteArray &frame) { emit frameTransferred(frame, false); });
    if (serial) {
        serial->open(settings.line);
        if (!serial->isOpen())
            close();
    } else {
        tcp->connectToHost(settings.host, settings.port);
    }
}

void ConnectionController::close()
{
    if (!_endpoint)
        return;
    auto *endpoint = std::exchange(_endpoint, nullptr);
    endpoint->disconnect(this);
    setReady(false);
    if (sender() != endpoint)
        endpoint->close();
    endpoint->deleteLater();
    emit closed();
}
