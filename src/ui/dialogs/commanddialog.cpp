#include "dialogs/dialoglayout.h"
#include "commanddialog.h"
#include "style/appstyle.h"
#include <QtWidgets>

CommandDialog::CommandDialog(const QString &target, quint32 ioa, bool doublePoint, QWidget *parent, int maxIoa)
    : QDialog(parent)
{
    setWindowTitle("Send command");
    auto *form = new QFormLayout;
    auto *station = new QLabel(target);
    station->setTextFormat(Qt::PlainText);
    form->addRow("Station", station);
    _ioa = new QSpinBox;
    _ioa->setRange(0, maxIoa);
    _ioa->setSpecialValueText("Enter address");
    _ioa->setValue(ioa);
    form->addRow("Command IOA", _ioa);
    _type = new QComboBox;
    _type->addItems({"Single command (C_SC_NA_1)", "Double command (C_DC_NA_1)"});
    _type->setCurrentIndex(doublePoint ? 1 : 0);
    form->addRow("Type", _type);
    _value = new QComboBox;
    _value->addItems({"Choose value", "Off", "On"});
    form->addRow("Value", _value);
    _mode = new QComboBox;
    _mode->addItems({"Select before operate", "Direct execute"});
    form->addRow("Mode", _mode);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto *send = buttons->addButton("Send", QDialogButtonBox::AcceptRole);
    send->setProperty(AppStyle::accentProperty, "primary");
    send->setEnabled(false);
    DialogLayout::setup(this, form, buttons);
    auto validate = [this, send] {
        send->setEnabled(_ioa->value() > 0 && _value->currentIndex() > 0);
    };
    connect(_ioa, &QSpinBox::valueChanged, this, validate);
    connect(_value, &QComboBox::currentIndexChanged, this, validate);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this, target] {
        const auto text = QString("Send %1 to %2?\n\nCommand IOA: %3\nValue: %4\nMode: %5")
            .arg(_type->currentText(), target, _ioa->cleanText(), _value->currentText(), _mode->currentText());
        QMessageBox confirm(QMessageBox::Question, "Confirm command", text,
                            QMessageBox::Yes | QMessageBox::Cancel, this);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::Cancel);
        connect(this, &QDialog::rejected, &confirm, &QMessageBox::reject);
        if (confirm.exec() == QMessageBox::Yes)
            accept();
    });
}

ControlCommand CommandDialog::command() const
{
    return {quint32(_ioa->value()),
            _type->currentIndex() == 0 ? ControlCommand::Type::Single : ControlCommand::Type::Double,
            _value->currentIndex() == 2,
            _mode->currentIndex() == 0 ? ControlCommand::Mode::SelectBeforeOperate : ControlCommand::Mode::Direct};
}
