#include "trafficdecoder.h"
#include "formatters/reading.h"
#include <QMap>
#include <QtIec60870Core/qiecasducodec.h>

namespace {
using TrafficDecoder::Field;

QString hex(QByteArrayView bytes)
{
    return QString::fromLatin1(bytes.toByteArray().toHex(' ').toUpper());
}

QList<Field> linkFields(QByteArrayView bytes, bool serial, const QString &format, int header)
{
    const int size = int(bytes.size());
    auto byte = [&](int pos) { return quint8(bytes[pos]); };
    auto word = [&](int pos) { return byte(pos) | (byte(pos + 1) << 8); };
    if (serial && size == 1)
        return {{"FT1.2", byte(0) == 0xe5 ? "ACK" : hex(bytes), 0, 1}};
    const bool variable = format == "Variable";
    if (size < header + (serial ? 2 : 0))
        return {{"Raw frame", hex(bytes), 0, size}};
    Field link{serial ? "FT1.2" : "APCI", format, 0, header};
    auto &items = link.children;
    items.append({"Start", hex(bytes.first(1)), 0, 1});
    if (!serial || variable)
        items.append({"Length", QString::number(byte(1)), 1, 1});
    if (!serial) {
        if (format == "U") {
            static const QMap<int, QString> functions{
                {7, "STARTDT act"}, {11, "STARTDT con"}, {19, "STOPDT act"},
                {35, "STOPDT con"}, {67, "TESTFR act"}, {131, "TESTFR con"}};
            items.append({"Function", functions.value(byte(2), hex(bytes.sliced(2, 4))), 2, 4});
        } else {
            if (format == "I")
                items.append({"N(S)", QString::number(word(2) >> 1), 2, 2});
            else
                items.append({"Control", hex(bytes.sliced(2, 2)), 2, 2});
            items.append({"N(R)", QString::number(word(4) >> 1), 4, 2});
        }
        return {link};
    }
    if (variable) {
        items.append({"Repeated length", QString::number(byte(2)), 2, 1});
        items.append({"Repeated start", hex(bytes.sliced(3, 1)), 3, 1});
    }
    const int pos = variable ? 4 : 1;
    const int control = byte(pos);
    const auto flags = control & 64 ? "FCB=%1, FCV=%2" : "ACD=%1, DFC=%2";
    items.append({"Control", QString("DIR=%1, PRM=%2, ").arg(control >> 7).arg((control >> 6) & 1)
                  + QString::fromLatin1(flags).arg((control >> 5) & 1).arg((control >> 4) & 1)
                  + QString(", FC=%1").arg(control & 15), pos, 1});
    const int width = header - pos - 1;
    if (width)
        items.append({"Link address", QString::number(width == 2 ? word(pos + 1) : byte(pos + 1)), pos + 1, width});
    quint8 sum = 0;
    for (int i = pos; i < size - 2; ++i)
        sum += byte(i);
    return {link, {"Checksum", hex(bytes.sliced(size - 2, 1)) + (sum == byte(size - 2) ? " (OK)" : " (invalid)"), size - 2, 1},
            {"End", hex(bytes.last(1)), size - 1, 1}};
}

Field asduFields(const QIecAsdu &a, const QIecApplicationParameters &params, QByteArrayView data, int start)
{
    const int ca = 2 + params.causeOfTransmissionSize;
    const int header = ca + params.commonAddressSize;
    Field asdu{"ASDU", QIec::toString(a.type()), start, int(data.size())};
    auto &items = asdu.children;
    items.append({"Type ID", QString("%1 (%2)").arg(a.typeId).arg(asdu.value), start, 1});
    items.append({"VSQ", QString("SQ=%1, count=%2").arg(a.sequence).arg(a.objects.size()), start + 1, 1});
    items.append({"COT", QString("%1 (%2), P/N=%3, T=%4").arg(a.cause.code).arg(QIec::toString(a.cause.value()))
                  .arg(a.cause.negative).arg(a.cause.test), start + 2, 1});
    if (ca == 4)
        items.append({"Originator", QString::number(quint8(data[3])), start + 3, 1});
    items.append({"CA", QString::number(a.commonAddress), start + ca, params.commonAddressSize});
    int pos = header;
    for (const auto &obj : a.objects) {
        // Ask the codec for the payload length, including variable-length file segments.
        QIecAsdu single = a;
        single.sequence = false;
        single.objects = {obj};
        const auto encoded = QIecAsduCodec().encode(single, params);
        const int address = a.sequence && pos != header ? 0 : params.informationObjectAddressSize;
        const int length = encoded ? int(encoded->size()) - header - params.informationObjectAddressSize : -1;
        const int stamp = std::holds_alternative<QIecCP56Time2a>(obj.timestamp) ? 7
                        : std::holds_alternative<QIecCP24Time2a>(obj.timestamp) ? 3 : 0;
        if (length < stamp || pos + address + length > data.size()) {
            items.append({"Data", hex(data.sliced(pos)), start + pos, int(data.size()) - pos});
            break;
        }
        Field object{"Information object", QString("IOA=%1").arg(obj.address), start + pos, address + length};
        if (address)
            object.children.append({"IOA", QString::number(obj.address), start + pos, address});
        pos += address;
        const auto point = reading(obj);
        const int payload = length - stamp;
        // SIQ and DIQ pack quality and state into the same octet. M_ME_ND_1 omits QDS.
        const bool quality = !point.status.isEmpty() && a.typeId != 21;
        const int valueSize = payload - int(quality && payload > 1);
        if (auto gi = std::get_if<QIecInterrogationCommand>(&obj.payload)) {
            object.children.append({"QOI", QString::number(gi->qualifier), start + pos, 1});
        } else if (auto ci = std::get_if<QIecCounterInterrogationCommand>(&obj.payload)) {
            object.children.append({"QCC", QString("RQT=%1, FRZ=%2").arg(ci->request).arg(int(ci->freeze)), start + pos, 1});
        } else if (valueSize > 0) {
            auto value = point.value;
            if (value.isEmpty()) {
                const auto context = a.cause.code == QIecCause::Deactivation || a.cause.code == QIecCause::DeactivationConfirmation
                    ? CommandContext::Cancel : CommandContext::Frame;
                value = commandDetail(obj, context);
            }
            if (value.isEmpty())
                value = hex(data.sliced(pos, valueSize));
            object.children.append({"Value", value, start + pos, valueSize});
        }
        if (quality)
            object.children.append({"Quality", point.status, start + pos + payload - 1, 1});
        pos += length;
        if (stamp)
            object.children.append({stamp == 7 ? "CP56Time2a" : "CP24Time2a", timeTag(obj), start + pos - stamp, stamp});
        items.append(object);
    }
    return asdu;
}
}

TrafficDecoder::Frame TrafficDecoder::decode(const QByteArray &frame, const ConnectionSettings &settings, QList<Field> *fields)
{
    Frame result;
    auto &format = result.format;
    auto &type = result.type;
    auto &ca = result.ca;
    auto &summary = result.summary;
    const auto params = settings.serial ? settings.line.application : QIecApplicationParameters{};
    int start = 6;
    QByteArrayView data(frame);
    if (settings.serial) {
        format = frame.startsWith('\x68') ? "Variable" : frame.size() == 1 ? "ACK" : "Fixed";
        start = (format == "Variable" ? 5 : 2) + settings.line.linkAddressSize;
        if (format == "Variable" && frame.size() > start + 2)
            data = data.sliced(start, frame.size() - start - 2);
        else
            data = {};
    } else if (frame.size() >= 6) {
        int control = frame.at(2);
        format = !(control & 1) ? "I" : (control & 2) ? "U" : "S";
        data = format == "I" ? data.sliced(6) : QByteArrayView{};
    } else {
        data = {};
    }
    if (fields)
        *fields = linkFields(frame, settings.serial, format, start);
    if (!data.isEmpty()) {
        if (auto a = QIecAsduCodec().decode(data, params)) {
            if (fields)
                fields->insert(1, asduFields(*a, params, data, start));
            result.typeId = a->typeId;
            result.cot = a->cause.code;
            for (const auto &obj : a->objects)
                result.addresses.append(obj.address);
            type = QIec::toString(a->type());
            ca = QString::number(a->commonAddress);
            summary = QString("COT=%1 (%2)").arg(a->cause.code).arg(QIec::toString(a->cause.value()));
            if (a->cause.negative) summary += " (negative)";
            if (a->cause.test) summary += " (test)";
            if (!a->objects.isEmpty()) {
                const auto &first = a->objects.first();
                const auto context = a->cause.code == QIecCause::Deactivation || a->cause.code == QIecCause::DeactivationConfirmation
                    ? CommandContext::Cancel : CommandContext::Frame;
                QString detail = QString("IOA=%1").arg(first.address);
                if (auto gi = std::get_if<QIecInterrogationCommand>(&first.payload))
                    detail = gi->qualifier == 20 ? QStringLiteral("General interrogation (QOI=20)")
                        : QString("Group %1 (QOI=%2)").arg(gi->qualifier - 20).arg(gi->qualifier);
                else if (auto ci = std::get_if<QIecCounterInterrogationCommand>(&first.payload))
                    detail = QString("Counter interrogation (RQT=%1, FRZ=%2)").arg(ci->request).arg(int(ci->freeze));
                else if (const auto command = commandDetail(first, context); !command.isEmpty())
                    detail += ", " + command;
                else if (const auto point = reading(first); !point.value.isEmpty())
                    detail += ", value=" + point.value;
                if (a->objects.size() > 1)
                    detail += QString(", count=%1").arg(a->objects.size());
                summary.prepend(detail + ", ");
            }
        } else if (fields) {
            fields->insert(1, Field{"ASDU", hex(data), start, int(data.size())});
        }
    }
    if (summary.isEmpty())
        summary = QString::fromLatin1(frame.toHex(' '));
    return result;
}
