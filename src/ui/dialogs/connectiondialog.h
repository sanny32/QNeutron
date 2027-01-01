#pragma once

#include "iec60870/connectionsettings.h"
#include <QDialog>

class ConnectionDialog : public QDialog
{
public:
    enum class Mode { Create, Edit };

    explicit ConnectionDialog(const ConnectionSettings &initial, QWidget *parent = nullptr,
                              Mode mode = Mode::Create);
    ConnectionSettings settings() const { return _settings; }

private:
    ConnectionSettings _settings;
    ConnectionSettings _tcpDraft;
    ConnectionSettings _serialDraft;
};
