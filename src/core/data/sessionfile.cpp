#include "sessionfile.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>

namespace {
constexpr int version = 1;

QJsonObject encode(const SessionConnection &connection)
{
    const auto &s = connection.settings;
    QJsonObject entry{{"id", connection.id}, {"protocol", s.serial ? 101 : 104}, {"ca", s.ca}};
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
    QJsonArray stations;
    for (auto [ca, name] : connection.stations.asKeyValueRange())
        stations.append(QJsonObject{{"ca", ca}, {"name", name}});
    if (!stations.isEmpty())
        entry["stations"] = stations;
    QJsonArray names;
    for (auto [address, name] : connection.names.asKeyValueRange())
        names.append(QJsonObject{{"ca", address.first}, {"ioa", int(address.second)}, {"name", name}});
    entry["points"] = names;
    return entry;
}

bool decode(const QJsonObject &entry, SessionConnection &connection)
{
    auto &s = connection.settings;
    const int protocol = entry["protocol"].toInt();
    const int ca = entry["ca"].toInt();
    connection.id = entry["id"].toInt();
    if (connection.id < 1 || ca < 1 || ca > 65534 || !entry["points"].isArray())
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
            || link < 0 || link > 254)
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
    if (entry.contains("stations") && !entry["stations"].isArray())
        return false;
    const auto stations = entry["stations"].toArray();
    for (const auto &value : stations) {
        const auto station = value.toObject();
        const int address = station["ca"].toInt();
        if (address < 1 || address > 65534 || address == ca || connection.stations.contains(address)
            || (station.contains("name") && !station["name"].isString()))
            return false;
        connection.stations.insert(address, station["name"].toString().trimmed());
    }
    const auto points = entry["points"].toArray();
    for (const auto &value : points) {
        const auto point = value.toObject();
        const int station = point["ca"].toInt();
        const int ioa = point["ioa"].toInt(-1);
        const auto name = point["name"].toString();
        if (station < 1 || station > 65534 || ioa < 0 || ioa > 0xffffff || name.isEmpty())
            return false;
        const auto key = qMakePair(quint16(station), quint32(ioa));
        if (connection.names.contains(key))
            return false;
        connection.names.insert(key, name);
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
