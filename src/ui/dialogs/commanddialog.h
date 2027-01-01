#pragma once

#include "iec60870/connectioncontroller.h"
#include <QDialog>

class QSpinBox;
class QComboBox;

class CommandDialog : public QDialog
{
public:
    CommandDialog(const QString &target, quint32 ioa, bool doublePoint, QWidget *parent, int maxIoa = 0xffffff);
    ControlCommand command() const;

private:
    QSpinBox *_ioa;
    QComboBox *_type;
    QComboBox *_value;
    QComboBox *_mode;
};
