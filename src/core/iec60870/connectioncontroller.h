#pragma once

#include "connectionsettings.h"
#include <QtIec60870Core/qiectransportendpoint.h>

class ConnectionController : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~ConnectionController() override;
    bool hasEndpoint() const { return _endpoint != nullptr; }
    void open(const ConnectionSettings &settings);
    void close();
    bool interrogate(quint16 address);
    QIecTrafficStatistics statistics() const;

signals:
    void readyChanged(bool ready);
    void closed();
    void errorOccurred(const QString &message);
    void linkError(const QString &message);
    void asduReceived(const QIecAsdu &asdu);
    void frameTransferred(const QByteArray &frame, bool incoming);

private:
    QIecTransportEndpoint *_endpoint = nullptr;
};
