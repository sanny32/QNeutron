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
    QList<TrafficDecoder::Field> fields;
    const auto custom = TrafficDecoder::decode(QByteArray::fromHex("680a0a685390016401062a0000249d16"), settings, &fields);
    if (custom.typeId != 100 || custom.cot != 6 || custom.addresses != QList<quint32>{0}
        || fields.size() != 4 || fields[0].name != "FT1.2" || fields[0].size != 7
        || fields[1].offset != 7 || fields[1].size != 7 || fields[2].offset != 14
        || fields[1].children.last().children.first().size != 2
        || fields[1].children.last().children.last().offset != 13)
        return 13;
    TrafficDecoder::decode(QByteArray::fromHex("104001004116"), settings, &fields);
    if (fields.size() != 3 || fields[0].children.last().value != "1" || fields[1].value != "41 (OK)")
        return 14;
    TrafficDecoder::decode(QByteArray::fromHex("e5"), settings, &fields);
    if (fields.size() != 1 || fields.first().value != "ACK")
        return 15;
    TrafficDecoder::decode(QByteArray::fromHex("680407000000"), {}, &fields);
    if (fields.size() != 1 || fields.first().children.last().value != "STARTDT act")
        return 16;
    TrafficDecoder::decode(QByteArray::fromHex("680401000600"), {}, &fields);
    if (fields.first().value != "S" || fields.first().children.last().value != "3")
        return 17;
    TrafficDecoder::decode(QByteArray::fromHex("6810000002000b0103000100e90300341280"), {}, &fields);
    if (fields.size() != 2 || fields[1].children.last().children.size() != 3)
        return 18;
    const auto parts = fields[1].children.last().children;
    if (parts[1].offset != 15 || parts[1].size != 2 || parts[1].value != "4660"
        || parts[2].offset != 17 || parts[2].size != 1 || parts[2].value != "Invalid")
        return 19;
    TrafficDecoder::decode(QByteArray::fromHex("6804"), {}, &fields);
    if (fields.size() != 1 || fields.first().name != "Raw frame")
        return 20;
    return 0;
}
