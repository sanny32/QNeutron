#include "trafficdecoder.h"
#include "formatters/reading.h"
#include <QtIec60870Core/qiecasducodec.h>

TrafficDecoder::Frame TrafficDecoder::decode(const QByteArray &frame, const ConnectionSettings &settings)
{
    QString format, type, ca, summary;
    QByteArrayView data(frame);
    if (settings.serial) {
        format = frame.startsWith('\x68') ? "Variable" : frame.size() == 1 ? "ACK" : "Fixed";
        int start = 5 + settings.line.linkAddressSize;
        if (format == "Variable" && frame.size() > start + 2)
            data = data.sliced(start, frame.size() - start - 2);
        else
            data = {};
    } else if (frame.size() >= 6) {
        int control = frame.at(2);
        format = !(control & 1) ? "I" : (control & 2) ? "U" : "S";
        data = data.sliced(6);
    }
    if (!data.isEmpty()) {
        if (auto a = QIecAsduCodec().decode(data, settings.serial ? settings.line.application : QIecApplicationParameters{})) {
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
        }
    }
    if (summary.isEmpty())
        summary = QString::fromLatin1(frame.toHex(' '));
    return {format, type, ca, summary};
}
