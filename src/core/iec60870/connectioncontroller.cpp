#include "connectioncontroller.h"
#include "formatters/reading.h"
#include <QtIec101/qiec101master.h>
#include <QtIec104/qiec104client.h>
#include <QtIec60870Core/qiecmasterapplication.h>
#include <utility>

ConnectionController::ConnectionController(QObject *parent) : QObject(parent)
{
    _retry.setSingleShot(true);
    connect(&_retry, &QTimer::timeout, this, &ConnectionController::connectEndpoint);
}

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
QString describe(const QIecAsdu &a, bool autoExecute)
{
    auto text = QString("%1 · CA %2").arg(QIec::toString(a.type())).arg(a.commonAddress);
    if (!a.objects.isEmpty()) {
        const auto &object = a.objects.first();
        if (object.address)
            text += QString(" · IOA %1").arg(object.address);
        const auto context = a.cause.code == QIecCause::Deactivation ? CommandContext::Cancel
            : autoExecute ? CommandContext::SelectBeforeOperate : CommandContext::Frame;
        if (const auto detail = commandDetail(object, context); !detail.isEmpty())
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
    _canStart = false;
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
                emit operationEvent(describe(tx->request(), _autoExecute) + " · Selection confirmed");
            else if (tx->state() == QIecTransaction::State::AwaitingTermination)
                emit operationEvent(describe(tx->request(), _autoExecute) + " · Activation confirmed");
        });
        connect(manager, &QIecTransactionManager::finished, this, [this](QIecTransaction::Handle tx) {
            _pending = 0;
            auto text = describe(tx->request(), std::exchange(_autoExecute, false)) + " · " + resultText(tx->state());
            emit busyChanged(false);
            if (tx->request().type() == QIecTypeId::C_IC_NA_1 || tx->request().type() == QIecTypeId::C_CI_NA_1)
                text += QString(" · %1 objects").arg(tx->objectCount());
            emit operationEvent(text);
        });
    }
    emit readyChanged(active);
}

bool ConnectionController::submit(quint16 address,
    const std::function<QIecTransaction::Handle(QIecMasterApplication &)> &start)
{
    if (!_master || busy() || !address || address > _settings.maxCa())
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
        emit operationEvent(describe(tx->request(), _autoExecute) + " · Sent");
    }
    return true;
}

void ConnectionController::startTransfer()
{
    auto *client = qobject_cast<QIec104Client *>(_endpoint);
    if (_canStart && client && client->startTransfer()) {
        _canStart = false;
        emit transportState("Waiting for STARTDT confirmation");
    }
}

bool ConnectionController::interrogate(quint16 address, quint8 group)
{
    return group <= 16 && submit(address, [&](auto &master) {
        return master.interrogate(address, group, _settings.originator, _settings.timeoutMs);
    });
}

bool ConnectionController::interrogateCounters(quint16 address, quint8 request)
{
    return request >= 1 && request <= 5 && submit(address, [&](auto &master) {
        return master.interrogateCounters(address, QIecCounterInterrogationCommand{request},
                                          _settings.originator, _settings.timeoutMs);
    });
}

bool ConnectionController::readPoint(quint16 address, quint32 ioa)
{
    return ioa && ioa <= quint32(_settings.maxIoa()) && submit(address, [&](auto &master) {
        return master.read(address, ioa, _settings.originator, _settings.timeoutMs);
    });
}

bool ConnectionController::synchronizeClock(quint16 address, const QDateTime &time)
{
    const auto stamp = QIecCP56Time2a::fromDateTime(time);
    return stamp && submit(address, [&](auto &master) {
        return master.synchronizeClock(address, *stamp, _settings.originator, _settings.timeoutMs);
    });
}

bool ConnectionController::sendCommand(quint16 address, const ControlCommand &command)
{
    if (!_master || busy() || !address || address > _settings.maxCa() || command.ioa > quint32(_settings.maxIoa()))
        return false;
    const auto object = command.object();
    if (!object)
        return false;
    QIecAsdu request;
    request.commonAddress = address;
    request.cause.originatorAddress = _settings.originator;
    request.typeId = command.typeId();
    request.objects.append(*object);
    using Mode = ControlCommand::Mode;
    _autoExecute = command.mode == Mode::SelectBeforeOperate;
    return submit(address, [&](auto &master) -> QIecTransaction::Handle {
        switch (command.mode) {
        case Mode::SelectBeforeOperate: return master.selectAndExecute(request, _settings.timeoutMs);
        case Mode::Direct: return master.execute(request, _settings.timeoutMs);
        case Mode::Select: return master.select(request, _settings.timeoutMs);
        case Mode::Cancel: return master.cancelSelection(request, _settings.timeoutMs);
        }
        return {};
    });
}

QIecTrafficStatistics ConnectionController::statistics() const
{
    return _endpoint ? _endpoint->statistics() : QIecTrafficStatistics{};
}

void ConnectionController::open(const ConnectionSettings &settings)
{
    close();
    _settings = settings;
    connectEndpoint();
}

void ConnectionController::connectEndpoint()
{
    const auto &settings = _settings;
    auto *serial = settings.serial ? new QIec101Master(this) : nullptr;
    auto *tcp = settings.serial ? nullptr : new QIec104Client(this);
    if (serial) {
        _endpoint = serial;
        connect(serial, &QIec101Port::linkChanged, this, [this](quint16, bool ready) { setReady(ready); });
        connect(serial, &QIec101Port::linkError, this, [this](quint16, QString error) { emit linkError(error); });
    } else {
        _endpoint = tcp;
        connect(tcp, &QIec104Client::connected, this, [this] {
            _canStart = !_settings.tcp.autoStart;
            emit transportState(_canStart ? "Connected · STARTDT inactive" : "Waiting for STARTDT confirmation");
        });
        connect(tcp, &QIec104Connection::dataTransferChanged, this, &ConnectionController::setReady);
    }
    connect(_endpoint, &QIecEndpoint::closed, this, [this] {
        releaseEndpoint();
        if (!_settings.serial && _settings.autoReconnect) {
            _retry.start(_settings.reconnectMs);
            emit transportState(QString("Reconnecting in %1 ms").arg(_settings.reconnectMs));
        } else {
            emit closed();
        }
    });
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
        tcp->connectToHost(settings.host, settings.port, settings.tcp);
    }
}

void ConnectionController::close()
{
    if (!hasEndpoint())
        return;
    _retry.stop();
    if (_endpoint)
        releaseEndpoint();
    emit closed();
}

void ConnectionController::releaseEndpoint()
{
    auto *endpoint = std::exchange(_endpoint, nullptr);
    endpoint->disconnect(this);
    setReady(false);
    if (sender() != endpoint)
        endpoint->close();
    endpoint->deleteLater();
}
