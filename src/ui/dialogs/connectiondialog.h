#pragma once

#include "iec60870/connectionsettings.h"
#include <QDialog>

class ConnectionDialog : public QDialog
{
public:
    explicit ConnectionDialog(const ConnectionSettings &initial, QWidget *parent = nullptr,
                              bool showCommonAddress = true);
    ConnectionSettings settings() const { return _settings; }

private:
    ConnectionSettings _settings;
};
