#include "connectionsettings.h"

QJsonObject ConnectionSettings::advanced() const
{
    QJsonObject data{{"originator", originator}, {"timeoutMs", timeoutMs}};
    if (serial) {
        data["parity"] = int(line.parity);
        data["stopBits"] = int(line.stopBits);
        data["balanced"] = line.mode == QIec101Parameters::Mode::Balanced;
        data["linkSize"] = line.linkAddressSize;
        data["masterAddress"] = line.masterAddress;
        data["responseMs"] = line.responseTimeoutMs;
        data["frameMs"] = line.frameTimeoutMs;
        data["pollMs"] = line.pollIntervalMs;
        data["reconnectMs"] = line.reconnectMs;
        data["linkTestMs"] = line.linkTestMs;
        data["retries"] = line.maxRetries;
        data["cotSize"] = line.application.causeOfTransmissionSize;
        data["caSize"] = line.application.commonAddressSize;
        data["ioaSize"] = line.application.informationObjectAddressSize;
    } else {
        data["t0"] = int(tcp.t0.count());
        data["t1"] = int(tcp.t1.count());
        data["t2"] = int(tcp.t2.count());
        data["t3"] = int(tcp.t3.count());
        data["k"] = tcp.k;
        data["w"] = tcp.w;
        data["autoStart"] = tcp.autoStart;
        data["autoReconnect"] = autoReconnect;
        data["reconnectMs"] = reconnectMs;
    }
    return data;
}

bool ConnectionSettings::setAdvanced(const QJsonObject &data)
{
    const auto defaults = advanced();
    bool valid = true;
    auto number = [&](const QString &key, int min, int max) {
        const int value = data.contains(key) ? data[key].toInt(-1) : defaults[key].toInt();
        if (value < min || value > max)
            valid = false;
        return value;
    };
    auto flag = [&](const QString &key) {
        if (data.contains(key) && !data[key].isBool())
            valid = false;
        return data[key].toBool(defaults[key].toBool());
    };
    originator = number("originator", 0, 255);
    timeoutMs = number("timeoutMs", 1, 3600000);
    if (!serial) {
        using std::chrono::seconds;
        tcp.t0 = seconds(number("t0", 1, 86400));
        tcp.t1 = seconds(number("t1", 1, 86400));
        tcp.t2 = seconds(number("t2", 1, 86400));
        tcp.t3 = seconds(number("t3", 1, 86400));
        tcp.k = number("k", 1, 32767);
        tcp.w = number("w", 1, 32767);
        tcp.autoStart = flag("autoStart");
        autoReconnect = flag("autoReconnect");
        reconnectMs = number("reconnectMs", 100, 3600000);
        return valid && tcp.isValid() && tcp.w <= tcp.k;
    }
    const int parity = number("parity", 0, 3);
    if (parity != QSerialPort::NoParity && parity != QSerialPort::OddParity && parity != QSerialPort::EvenParity)
        return false;
    line.parity = QSerialPort::Parity(parity);
    line.stopBits = QSerialPort::StopBits(number("stopBits", 1, 2));
    line.mode = flag("balanced") ? QIec101Parameters::Mode::Balanced : QIec101Parameters::Mode::Unbalanced;
    line.linkAddressSize = number("linkSize", 0, 2);
    line.masterAddress = number("masterAddress", 0, 65534);
    line.responseTimeoutMs = number("responseMs", 1, 3600000);
    line.frameTimeoutMs = number("frameMs", 1, 3600000);
    line.pollIntervalMs = number("pollMs", 1, 3600000);
    line.reconnectMs = number("reconnectMs", 1, 3600000);
    line.linkTestMs = number("linkTestMs", 0, 3600000);
    line.maxRetries = number("retries", 0, 255);
    line.application.causeOfTransmissionSize = number("cotSize", 1, 2);
    line.application.commonAddressSize = number("caSize", 1, 2);
    line.application.informationObjectAddressSize = number("ioaSize", 1, 3);
    return valid && line.isValid() && ca <= maxCa() && (line.application.causeOfTransmissionSize == 2 || !originator);
}
