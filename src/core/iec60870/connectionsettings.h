#pragma once

#include <QtIec101/qiec101parameters.h>

struct ConnectionSettings
{
    QString host = "127.0.0.1";
    quint16 port = 2404;
    quint16 ca = 1;
    bool serial = false;
    QIec101Parameters line;
};
