#pragma once

#include "iec60870/controlcommand.h"
#include <QDialog>

class CommandDialog : public QDialog
{
public:
    CommandDialog(const QString &target, quint32 ioa, ControlCommand::Type type, QWidget *parent, int maxIoa = 0xffffff);
    ControlCommand command() const { return _command; }

private:
    ControlCommand _command;
};
