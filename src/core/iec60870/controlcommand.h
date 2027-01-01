#pragma once

#include <QtIec60870Core/qiecinformationobject.h>
#include <optional>

struct ControlCommand
{
    enum class Type { Single, Double, Regulating, Normalized, Scaled, Floating, BitString };
    enum class Mode { Direct, SelectBeforeOperate, Select, Cancel };

    quint32 ioa = 0;
    Type type = Type::Single;
    double value = 0;
    Mode mode = Mode::SelectBeforeOperate;
    quint8 pulse = 0;
    bool timed = false;

    QIecTypeId typeId() const;
    std::optional<QIecInformationObject> object() const;
    static Type forPoint(const QString &type);
    static bool hasPulse(Type type);
};
