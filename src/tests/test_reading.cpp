#include "formatters/reading.h"
#include <QtIec60870Core/qiecasducodec.h>
#include <QtIec60870Core/qiecservices.h>

int main()
{
    QIecAsduCodec codec;
    auto request = codec.encode(QIecServices::generalInterrogation(42), {});
    if (!request || request->toHex() != "640106002a0000000014")
        return 1;
    auto response = codec.decode(QByteArray::fromHex("010214002a006400000165000080"), {});
    if (!response || response->commonAddress != 42 || response->objects.size() != 2)
        return 2;
    auto first = reading(response->objects.first());
    auto last = reading(response->objects.last());
    if (first.value != "On" || first.status != "Good" || last.value != "Off" || last.status != "Invalid")
        return 3;
    QIecInformationObject object;
    object.payload = QIecNormalizedValue{-16384, {}};
    object.timestamp = *QIecCP24Time2a::fromTime(QTime(12, 34, 56, 789));
    if (reading(object).value != "-0.5" || timeTag(object) != "34:56.789")
        return 4;
    return 0;
}
