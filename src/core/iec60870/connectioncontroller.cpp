#include "connectioncontroller.h"
#include <QtIec101/qiec101master.h>
#include <QtIec104/qiec104client.h>
#include <QtIec60870Core/qiecservices.h>
#include <utility>

ConnectionController::~ConnectionController()
{
    if (_endpoint) {
        _endpoint->disconnect(this);
        _endpoint->close();
    }
}

bool ConnectionController::interrogate(quint16 address)
{
    return _endpoint && _endpoint->trySendAsdu(QIecServices::generalInterrogation(address));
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
        connect(serial, &QIec101Port::linkChanged, this, [this](quint16, bool ready) { emit readyChanged(ready); });
        connect(serial, &QIec101Port::linkError, this, [this](quint16, QString error) { emit linkError(error); });
    } else {
        _endpoint = tcp;
        connect(tcp, &QIec104Connection::dataTransferChanged, this, &ConnectionController::readyChanged);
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
    if (sender() != endpoint)
        endpoint->close();
    endpoint->deleteLater();
    emit closed();
}
