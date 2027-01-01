#pragma once

#include "iec60870/connectionsettings.h"
#include "point.h"
#include <QMap>
#include <QSet>

struct StationPoll
{
    bool onConnect = false;
    int intervalSeconds = 0;
    bool enabled() const { return onConnect || intervalSeconds > 0; }
};

struct SessionConnection
{
    int id = 0;
    ConnectionSettings settings;
    QMap<PointAddress, PointDefinition> points;
    // Secondary CAs and optional names for any configured station.
    QMap<quint16, QString> stations;
    QSet<quint16> removedStations;
    QMap<quint16, StationPoll> polling;
    QSet<PointAddress> removedPoints;
};

namespace SessionFile {
using Connections = QList<SessionConnection>;

bool read(const QString &path, Connections &connections, QString &error);
bool write(const QString &path, const Connections &connections, QString &error);
}
