#pragma once

#include "connectionsettings.h"

namespace TrafficDecoder {
struct Field
{
    QString name, value;
    int offset, size;
    QList<Field> children;
};

struct Frame
{
    QString format, type, ca, summary;
    int typeId = -1;
    int cot = -1;
    QList<quint32> addresses;
};

Frame decode(const QByteArray &frame, const ConnectionSettings &settings, QList<Field> *fields = nullptr);
}
