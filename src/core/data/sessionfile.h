#pragma once

#include "iec60870/connectionsettings.h"
#include <QMap>

struct SessionConnection
{
    int id = 0;
    ConnectionSettings settings;
    QMap<QPair<quint16, quint32>, QString> names;
};

namespace SessionFile {
using Connections = QList<SessionConnection>;

bool read(const QString &path, Connections &connections, QString &error);
bool write(const QString &path, const Connections &connections, QString &error);
}
