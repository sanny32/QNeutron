#pragma once

#include <QtIec101/qiec101parameters.h>

struct ConnectionSettings
{
    QString host = "127.0.0.1";
    quint16 port = 2404;
    quint16 ca = 1;
    bool serial = false;
    QIec101Parameters line;

    // Ignore values retained by the dialog for the inactive protocol.
    bool matches(const ConnectionSettings &other) const
    {
        if (serial != other.serial || ca != other.ca)
            return false;
        if (!serial)
            return host == other.host && port == other.port;
        return line.portName == other.line.portName && line.baudRate == other.line.baudRate
            && line.linkAddress == other.line.linkAddress;
    }
};
