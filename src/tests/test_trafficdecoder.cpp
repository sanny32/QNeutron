#include "iec60870/trafficdecoder.h"
#include "iec60870/controlcommand.h"
#include <QtIec60870Core/qiecasducodec.h>

int main()
{
    ConnectionSettings settings;
    const auto tcp = TrafficDecoder::decode(QByteArray::fromHex("680e00000000640106002a0000000014"), settings);
    if (tcp.format != "I" || tcp.type != "C_IC_NA_1" || tcp.ca != "42")
        return 1;

    if (!tcp.summary.contains("General interrogation (QOI=20)"))
        return 4;
    const auto point = TrafficDecoder::decode(QByteArray::fromHex("680e00000200010103000100e9030001"), settings);
    if (point.summary != "IOA=1001, value=On, COT=3 (Spontaneous)")
        return 5;

    const auto select = TrafficDecoder::decode(QByteArray::fromHex("680e000000002d0106000100e9030081"), settings);
    const auto execute = TrafficDecoder::decode(QByteArray::fromHex("680e000000002e0106000100e9030001"), settings);
    if (!select.summary.contains("IOA=1001, Select, value=On")
        || !execute.summary.contains("IOA=1001, Execute, value=Off"))
        return 6;

    settings.serial = true;
    const auto serial = TrafficDecoder::decode(QByteArray::fromHex("680c0c685301640106002a0000000014fd16"), settings);
    if (serial.format != "Variable" || serial.type != tcp.type || serial.ca != tcp.ca)
        return 2;
    const auto ack = TrafficDecoder::decode(QByteArray::fromHex("e5"), settings);
    if (ack.format != "ACK" || !ack.type.isEmpty())
        return 3;
    settings.line.linkAddressSize = 2;
    settings.line.application.causeOfTransmissionSize = 1;
    settings.line.application.commonAddressSize = 1;
    settings.line.application.informationObjectAddressSize = 2;
    const auto group = TrafficDecoder::decode(QByteArray::fromHex("680a0a685390016401062a0000249d16"), settings);
    if (group.ca != "42" || !group.summary.contains("Group 16 (QOI=36)"))
        return 7;
    const auto counters = TrafficDecoder::decode(QByteArray::fromHex("680a0a685390016501062a0000057f16"), settings);
    if (counters.ca != "42" || !counters.summary.contains("RQT=5, FRZ=0"))
        return 8;
    const QList<ControlCommand> commands{
        {513, ControlCommand::Type::Single, 1, ControlCommand::Mode::Direct, 1},
        {513, ControlCommand::Type::Double, 0, ControlCommand::Mode::Direct, 2},
        {513, ControlCommand::Type::Regulating, 0, ControlCommand::Mode::Direct, 3},
        {513, ControlCommand::Type::Normalized, -0.5},
        {513, ControlCommand::Type::Scaled, -123},
        {513, ControlCommand::Type::Floating, 1.25},
        {513, ControlCommand::Type::BitString, 0x80000001u, ControlCommand::Mode::Direct}
    };
    for (auto cmd : commands) {
        for (bool timed : {false, true}) {
            cmd.timed = timed;
            QIecAsdu a;
            a.typeId = cmd.typeId();
            a.commonAddress = 42;
            a.cause.code = QIecCause::Activation;
            const auto obj = cmd.object();
            if (!obj)
                return 9;
            a.objects.append(*obj);
            const auto bytes = QIecAsduCodec().encode(a, settings.line.application);
            if (!bytes)
                return 10;
            QByteArray body = QByteArray::fromHex("530100") + *bytes;
            quint8 checksum = 0;
            for (auto byte : body)
                checksum += quint8(byte);
            QByteArray frame = QByteArray::fromHex("68000068");
            frame[1] = frame[2] = char(body.size());
            frame.append(body).append(char(checksum)).append(char(0x16));
            const auto decoded = TrafficDecoder::decode(frame, settings);
            if (decoded.type != QIec::toString(cmd.typeId()) || decoded.ca != "42"
                || !decoded.summary.contains("IOA=513, Execute, value="))
                return 11;
        }
    }
    const auto cancel = TrafficDecoder::decode(QByteArray::fromHex("680a0a685301002d01082a0102813816"), settings);
    if (!cancel.summary.contains("Cancel selection, value=On"))
        return 12;
    return 0;
}
