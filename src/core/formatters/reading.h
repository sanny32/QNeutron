#pragma once
#include <QtIec60870Core/qiecinformationobject.h>

#include <optional>

struct Reading
{
    QString value, status;
    std::optional<double> analog;
    std::optional<QIecDoubleState> discrete;
};
Reading reading(const QIecInformationObject &object);
QString timeTag(const QIecInformationObject &object);

enum class CommandContext { Frame, SelectBeforeOperate, Cancel, Value };
QString commandDetail(const QIecInformationObject &object, CommandContext context);
