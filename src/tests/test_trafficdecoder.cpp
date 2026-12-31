#include "iec60870/trafficdecoder.h"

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
    return 0;
}
