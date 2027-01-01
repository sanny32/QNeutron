#include "controlcommand.h"
#include <QDateTime>
#include <cmath>
#include <limits>

ControlCommand::Type ControlCommand::forPoint(const QString &type)
{
    if (type.startsWith("M_DP_"))
        return Type::Double;
    if (type.startsWith("M_ST_"))
        return Type::Regulating;
    if (type.startsWith("M_BO_"))
        return Type::BitString;
    if (type == "M_ME_NB_1" || type == "M_ME_TB_1" || type == "M_ME_TE_1")
        return Type::Scaled;
    if (type == "M_ME_NC_1" || type == "M_ME_TC_1" || type == "M_ME_TF_1")
        return Type::Floating;
    if (type.startsWith("M_ME_"))
        return Type::Normalized;
    return Type::Single;
}

bool ControlCommand::hasPulse(Type type)
{
    return type == Type::Single || type == Type::Double || type == Type::Regulating;
}

QIecTypeId ControlCommand::typeId() const
{
    using namespace QIec;
    switch (type) {
    case Type::Single: return timed ? C_SC_TA_1 : C_SC_NA_1;
    case Type::Double: return timed ? C_DC_TA_1 : C_DC_NA_1;
    case Type::Regulating: return timed ? C_RC_TA_1 : C_RC_NA_1;
    case Type::Normalized: return timed ? C_SE_TA_1 : C_SE_NA_1;
    case Type::Scaled: return timed ? C_SE_TB_1 : C_SE_NB_1;
    case Type::Floating: return timed ? C_SE_TC_1 : C_SE_NC_1;
    case Type::BitString: return timed ? C_BO_TA_1 : C_BO_NA_1;
    }
    Q_UNREACHABLE();
}

std::optional<QIecInformationObject> ControlCommand::object() const
{
    if (!ioa || ioa > 0xffffff || !std::isfinite(value))
        return {};
    if (hasPulse(type) ? (pulse > 3 || (value != 0 && value != 1)) : pulse != 0)
        return {};

    QIecInformationObject obj;
    obj.address = ioa;
    using Direction = QIecRegulatingCommand::Direction;
    switch (type) {
    case Type::Single:
        obj.payload = QIecSingleCommand{value == 1, false, pulse};
        break;
    case Type::Double:
        obj.payload = QIecDoubleCommand{value == 1 ? QIecDoubleCommandState::On : QIecDoubleCommandState::Off, false, pulse};
        break;
    case Type::Regulating:
        obj.payload = QIecRegulatingCommand{value == 1 ? Direction::Higher : Direction::Lower, false, pulse};
        break;
    case Type::Normalized:
        if (value < -1 || value > 32767.0 / 32768)
            return {};
        obj.payload = QIecNormalizedSetpoint{qint16(std::round(value * 32768))};
        break;
    case Type::Scaled:
        if (value < -32768 || value > 32767 || std::trunc(value) != value)
            return {};
        obj.payload = QIecScaledSetpoint{qint16(value)};
        break;
    case Type::Floating:
        if (std::abs(value) > std::numeric_limits<float>::max() || (value != 0 && float(value) == 0))
            return {};
        obj.payload = QIecFloatSetpoint{float(value)};
        break;
    case Type::BitString:
        if (mode != Mode::Direct || value < 0 || value > 0xffffffffu || std::trunc(value) != value)
            return {};
        obj.payload = QIecBitStringCommand{quint32(value)};
        break;
    default:
        return {};
    }
    if (timed) {
        const auto stamp = QIecCP56Time2a::fromDateTime(QDateTime::currentDateTimeUtc());
        if (!stamp)
            return {};
        obj.timestamp = *stamp;
    }
    return obj;
}
