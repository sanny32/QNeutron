#pragma once

#include <QtIec101/qiec101parameters.h>
#include <QHostAddress>

struct ConnectionSettings
{
    QString host = "127.0.0.1";
    quint16 port = 2404;
    quint16 ca = 1;
    bool serial = false;
    QIec101Parameters line;
    QString name;

    QString endpoint() const
    {
        return serial ? line.portName : QString("%1:%2").arg(host).arg(port);
    }

    QString displayName() const
    {
        return name.isEmpty() ? endpoint() : QString("%1 (%2)").arg(name, endpoint());
    }

    bool sharesTcpEndpoint(const ConnectionSettings &other) const
    {
        if (serial || other.serial || port != other.port)
            return false;
        const auto left = host.trimmed();
        const auto right = other.host.trimmed();
        const QHostAddress ip(left);
        if (!ip.isNull()) {
            const QHostAddress peer(right);
            return ip == peer && ip.scopeId() == peer.scopeId();
        }
        return left.compare(right, Qt::CaseInsensitive) == 0;
    }

    // Ignore values retained by the dialog for the inactive protocol.
    bool sameConnectionParameters(const ConnectionSettings &other) const
    {
        if (serial != other.serial || ca != other.ca)
            return false;
        if (!serial)
            return sharesTcpEndpoint(other);
        return line.portName == other.line.portName && line.baudRate == other.line.baudRate
            && line.linkAddress == other.line.linkAddress;
    }
};
