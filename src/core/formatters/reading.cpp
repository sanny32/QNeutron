#include "reading.h"

static QString quality(const QIecQuality &q)
{
    QStringList flags;
    if (q.invalid) flags << "Invalid";
    if (q.notTopical) flags << "Not topical";
    if (q.substituted) flags << "Substituted";
    if (q.blocked) flags << "Blocked";
    if (q.overflow) flags << "Overflow";
    return flags.isEmpty() ? "Good" : flags.join(", ");
}

QString timeTag(const QIecInformationObject &object)
{
    if (auto t = std::get_if<QIecCP56Time2a>(&object.timestamp))
        return t->isValid() ? t->toDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz") : "Invalid";
    if (auto t = std::get_if<QIecCP24Time2a>(&object.timestamp))
        return t->isValid() ? t->toTime(0).toString("mm:ss.zzz") : "Invalid";
    return QTime::currentTime().toString("HH:mm:ss.zzz") + " (RX)";
}

Reading reading(const QIecInformationObject &object)
{
    return std::visit([](const auto &p) -> Reading {
        using T = std::decay_t<decltype(p)>;
        if constexpr (std::is_same_v<T, QIecSinglePoint>)
            return {p.value ? "On" : "Off", quality(p.quality), {},
                    p.value ? QIecDoubleState::On : QIecDoubleState::Off};
        else if constexpr (std::is_same_v<T, QIecDoublePoint>) {
            static const QStringList states{"Intermediate", "Off", "On", "Indeterminate"};
            return {states.value(int(p.value)), quality(p.quality), {}, p.value};
        } else if constexpr (std::is_same_v<T, QIecNormalizedValue>)
            return {QString::number(p.rawValue / 32768.0), quality(p.quality), p.rawValue / 32768.0};
        else if constexpr (std::is_same_v<T, QIecScaledValue> || std::is_same_v<T, QIecFloatValue>)
            return {QString::number(p.value), quality(p.quality), double(p.value)};
        else if constexpr (std::is_same_v<T, QIecBitString>)
            return {QString::number(p.value), quality(p.quality)};
        else if constexpr (std::is_same_v<T, QIecStepPosition>)
            return {QString::number(p.value) + (p.transient ? " (moving)" : ""), quality(p.quality)};
        else if constexpr (std::is_same_v<T, QIecIntegratedTotal>)
            return {QString::number(p.value), p.invalid ? "Invalid" : "Good"};
        else
            return {};
    }, object.payload);
}

QString commandDetail(const QIecInformationObject &object, CommandContext context)
{
    if (std::holds_alternative<QIecClockSynchronizationCommand>(object.payload))
        return "Clock sync " + timeTag(object);
    auto describe = [context](bool select, bool on) {
        const auto label = context == CommandContext::Operation
            ? (select ? "Select before operate" : "Direct execute")
            : (select ? "Select" : "Execute");
        return QString("%1, value=%2").arg(label, on ? "On" : "Off");
    };
    if (auto sc = std::get_if<QIecSingleCommand>(&object.payload))
        return describe(sc->select, sc->value);
    if (auto dc = std::get_if<QIecDoubleCommand>(&object.payload))
        return describe(dc->select, dc->value == QIecDoubleCommandState::On);
    return {};
}
