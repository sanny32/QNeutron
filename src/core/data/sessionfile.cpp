#include "sessionfile.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <algorithm>

namespace {
constexpr int version = 1;

QJsonObject encode(const SessionConnection &connection)
{
    const auto &s = connection.settings;
    QJsonObject entry{{"id", connection.id}, {"protocol", s.serial ? 101 : 104}, {"ca", s.ca}};
    if (!s.ca)
        entry["ca"] = QJsonValue::Null;
    if (!connection.removedStations.isEmpty()) {
        QJsonArray removed;
        auto addresses = connection.removedStations.values();
        std::sort(addresses.begin(), addresses.end());
        for (auto ca : addresses)
            removed.append(ca);
        entry["removedStations"] = removed;
    }
    if (!s.name.isEmpty())
        entry["name"] = s.name;
    if (s.serial) {
        entry["serialPort"] = s.line.portName;
        entry["baudRate"] = s.line.baudRate;
        entry["linkAddress"] = s.line.linkAddress;
    } else {
        entry["host"] = s.host;
        entry["port"] = s.port;
    }
    entry["advanced"] = s.advanced();
    QJsonArray polling;
    for (auto [ca, poll] : connection.polling.asKeyValueRange())
        polling.append(QJsonObject{{"ca", ca}, {"onConnect", poll.onConnect}, {"interval", poll.intervalSeconds}});
    if (!polling.isEmpty())
        entry["polling"] = polling;
    QJsonArray stations;
    for (auto [ca, name] : connection.stations.asKeyValueRange()) {
        if (ca == s.ca)
            entry["stationName"] = name;
        else
            stations.append(QJsonObject{{"ca", ca}, {"name", name}});
    }
    if (!stations.isEmpty())
        entry["stations"] = stations;
    QJsonArray points;
    for (auto [address, point] : connection.points.asKeyValueRange()) {
        points.append(QJsonObject{{"ca", address.first}, {"ioa", int(address.second)}, {"name", point.name},
                                  {"type", point.type}, {"unit", point.unit},
                                  {"scale", point.scale}, {"offset", point.offset},
                                  {"decimals", point.decimals},
                                  {"offText", point.offText}, {"onText", point.onText}});
    }
    entry["points"] = points;
    if (!connection.removedPoints.isEmpty()) {
        QJsonArray removed;
        auto addresses = connection.removedPoints.values();
        std::sort(addresses.begin(), addresses.end());
        for (const auto &key : addresses)
            removed.append(QJsonObject{{"ca", key.first}, {"ioa", int(key.second)}});
        entry["removedPoints"] = removed;
    }
    return entry;
}

bool decode(const QJsonObject &entry, SessionConnection &connection)
{
    auto &s = connection.settings;
    const int protocol = entry["protocol"].toInt();
    const int ca = entry["ca"].isNull() ? 0 : entry["ca"].toInt(-1);
    connection.id = entry["id"].toInt();
    if (connection.id < 1 || (!ca && !entry["ca"].isNull()) || ca < 0 || ca > 65534 || !entry["points"].isArray())
        return false;
    if (entry.contains("name") && !entry["name"].isString())
        return false;
    s.name = entry["name"].toString().trimmed();
    s.ca = ca;
    if (protocol == 101) {
        s.serial = true;
        s.line.portName = entry["serialPort"].toString().trimmed();
        s.line.baudRate = entry["baudRate"].toInt();
        const int link = entry["linkAddress"].toInt(-1);
        if (s.line.portName.isEmpty() || s.line.baudRate < 1 || s.line.baudRate > 4000000
            || link < 0 || link > 65534)
            return false;
        s.line.linkAddress = link;
    } else if (protocol == 104) {
        s.host = entry["host"].toString().trimmed();
        const int port = entry["port"].toInt();
        if (s.host.isEmpty() || port < 1 || port > 65535)
            return false;
        s.port = port;
    } else {
        return false;
    }
    if ((entry.contains("advanced") && !entry["advanced"].isObject())
        || !s.setAdvanced(entry["advanced"].toObject()))
        return false;
    if (entry.contains("stationName")) {
        if (!ca || !entry["stationName"].isString())
            return false;
        connection.stations.insert(ca, entry["stationName"].toString().trimmed());
    }
    if (entry.contains("removedStations") && !entry["removedStations"].isArray())
        return false;
    const auto removed = entry["removedStations"].toArray();
    for (const auto &value : removed) {
        const int address = value.toInt();
        if (address < 1 || address > 65534 || address == ca)
            return false;
        connection.removedStations.insert(address);
    }
    if (entry.contains("stations") && !entry["stations"].isArray())
        return false;
    const auto stations = entry["stations"].toArray();
    for (const auto &value : stations) {
        const auto station = value.toObject();
        const int address = station["ca"].toInt();
        if (!ca || address < 1 || address > s.maxCa() || address == ca || connection.stations.contains(address)
            || connection.removedStations.contains(address)
            || (station.contains("name") && !station["name"].isString()))
            return false;
        connection.stations.insert(address, station["name"].toString().trimmed());
    }
    if (entry.contains("polling") && !entry["polling"].isArray())
        return false;
    for (const auto &value : entry["polling"].toArray()) {
        const auto poll = value.toObject();
        const int address = poll["ca"].toInt();
        const int interval = poll["interval"].toInt(-1);
        if (address < 1 || address > s.maxCa() || (address != ca && !connection.stations.contains(address))
            || connection.polling.contains(address) || !poll["onConnect"].isBool() || interval < 0 || interval > 86400)
            return false;
        connection.polling.insert(address, StationPoll{poll["onConnect"].toBool(), interval});
    }
    if (entry.contains("removedPoints") && !entry["removedPoints"].isArray())
        return false;
    for (bool removed : {false, true}) {
        const auto entries = entry[removed ? "removedPoints" : "points"].toArray();
        for (const auto &value : entries) {
            const auto point = value.toObject();
            const int station = point["ca"].toInt();
            const int ioa = point["ioa"].toInt(-1);
            if (!ca || station < 1 || station > s.maxCa() || connection.removedStations.contains(station)
                || ioa < 0 || ioa > s.maxIoa())
                return false;
            const PointAddress key{station, ioa};
            if (connection.points.contains(key) || connection.removedPoints.contains(key))
                return false;
            if (removed) {
                connection.removedPoints.insert(key);
                continue;
            }
            if (!point["name"].isString() || (point.contains("type") && !point["type"].isString())
                || (point.contains("unit") && !point["unit"].isString())
                || (point.contains("offText") && !point["offText"].isString())
                || (point.contains("onText") && !point["onText"].isString())
                || (point.contains("scale") && !point["scale"].isDouble())
                || (point.contains("offset") && !point["offset"].isDouble()))
                return false;
            PointDefinition definition{point["name"].toString(), point["type"].toString(), point["unit"].toString(),
                                       point["scale"].toDouble(1), point["offset"].toDouble()};
            definition.offText = point["offText"].toString();
            definition.onText = point["onText"].toString();
            if (point.contains("decimals"))
                definition.decimals = point["decimals"].toInt(PointDefinition::MaxDecimals + 1);
            if (!definition.valid())
                return false;
            connection.points.insert(key, definition);
        }
    }
    return true;
}
}

bool SessionFile::read(const QString &path, Connections &connections, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return false;
    }
    QJsonParseError parseError;
    const auto root = QJsonDocument::fromJson(file.readAll(), &parseError).object();
    if (parseError.error != QJsonParseError::NoError) {
        error = parseError.errorString();
        return false;
    }
    if (root["format"] != "QNeutron" || root["version"].toInt() != version || !root["connections"].isArray()) {
        error = "Invalid or unsupported QNeutron session.";
        return false;
    }
    Connections loaded;
    QSet<int> ids;
    const auto entries = root["connections"].toArray();
    for (const auto &value : entries) {
        SessionConnection connection;
        if (!decode(value.toObject(), connection) || ids.contains(connection.id)) {
            error = QString("Invalid settings or duplicate addresses in connection %1.").arg(loaded.size() + 1);
            return false;
        }
        ids.insert(connection.id);
        loaded.append(std::move(connection));
    }
    connections = std::move(loaded);
    return true;
}

bool SessionFile::write(const QString &path, const Connections &connections, QString &error)
{
    QJsonArray entries;
    for (const auto &connection : connections)
        entries.append(encode(connection));
    const QJsonObject root{{"format", "QNeutron"}, {"version", version}, {"connections", entries}};
    const auto data = QJsonDocument(root).toJson();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}
