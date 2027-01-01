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
    auto describe = [context](bool select, const QString &value, quint8 pulse = 0) {
        if (context == CommandContext::Value)
            return value;
        const auto label = context == CommandContext::Cancel ? "Cancel selection"
            : select ? (context == CommandContext::SelectBeforeOperate ? "Select before operate" : "Select")
                     : "Execute";
        auto text = QString("%1, value=%2").arg(label, value);
        if (pulse)
            text += QString(", QU=%1").arg(pulse);
        return text;
    };
    const auto &p = object.payload;
    if (auto sc = std::get_if<QIecSingleCommand>(&p))
        return describe(sc->select, sc->value ? "On" : "Off", sc->qualifier);
    if (auto dc = std::get_if<QIecDoubleCommand>(&p))
        return describe(dc->select, dc->value == QIecDoubleCommandState::On ? "On" : "Off", dc->qualifier);
    if (auto rc = std::get_if<QIecRegulatingCommand>(&p))
        return describe(rc->select, rc->direction == QIecRegulatingCommand::Direction::Higher ? "Higher" : "Lower", rc->qualifier);
    if (auto n = std::get_if<QIecNormalizedSetpoint>(&p))
        return describe(n->select, QString::number(n->rawValue / 32768.0, 'g', 16));
    if (auto s = std::get_if<QIecScaledSetpoint>(&p))
        return describe(s->select, QString::number(s->value));
    if (auto f = std::get_if<QIecFloatSetpoint>(&p))
        return describe(f->select, QString::number(f->value, 'g', 9));
    if (auto bits = std::get_if<QIecBitStringCommand>(&p))
        return describe(false, QString("0x%1").arg(bits->value, 8, 16, QChar('0')));
    return {};
}
