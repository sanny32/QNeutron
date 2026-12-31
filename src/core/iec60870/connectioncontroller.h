#pragma once

#include "connectionsettings.h"
#include <QtIec60870Core/qiectransportendpoint.h>
#include <QtIec60870Core/qiectransaction.h>
#include <functional>

class QIecMasterApplication;

struct ControlCommand
{
    enum class Type { Single, Double };
    enum class Mode { Direct, SelectBeforeOperate };

    quint32 ioa;
    Type type;
    bool on;
    Mode mode;
};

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
    bool synchronizeClock(quint16 address, const QDateTime &time);
    bool sendCommand(quint16 address, const ControlCommand &command);
    bool busy() const { return _pending != 0; }
    QIecTrafficStatistics statistics() const;

signals:
    void readyChanged(bool ready);
    void closed();
    void busyChanged(bool pending);
    void operationEvent(const QString &message);
    void errorOccurred(const QString &message);
    void linkError(const QString &message);
    void asduReceived(const QIecAsdu &asdu);
    void frameTransferred(const QByteArray &frame, bool incoming);

private:
    void setReady(bool active);
    bool submit(quint16 address, const std::function<QIecTransaction::Handle(QIecMasterApplication &)> &start);

    QIecMasterApplication *_master = nullptr;
    quint64 _pending = 0;
    QIecTransportEndpoint *_endpoint = nullptr;
};
