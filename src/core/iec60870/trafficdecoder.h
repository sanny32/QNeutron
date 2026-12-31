#pragma once

#include "connectionsettings.h"

namespace TrafficDecoder {
struct Frame
{
    QString format, type, ca, summary;
};

Frame decode(const QByteArray &frame, const ConnectionSettings &settings);
}
