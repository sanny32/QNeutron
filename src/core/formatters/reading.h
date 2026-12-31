#pragma once
#include <QtIec60870Core/qiecinformationobject.h>

struct Reading { QString value, status; };
Reading reading(const QIecInformationObject &object);
QString timeTag(const QIecInformationObject &object);

enum class CommandContext { Frame, Operation };
QString commandDetail(const QIecInformationObject &object, CommandContext context);
