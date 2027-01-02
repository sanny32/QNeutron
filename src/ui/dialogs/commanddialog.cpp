#include "commanddialog.h"
#include "dialogs/dialoglayout.h"
#include "dialogs/decimalvalidator.h"
#include "style/appstyle.h"
#include "formatters/reading.h"
#include <QtWidgets>

namespace {
using Type = ControlCommand::Type;
using Mode = ControlCommand::Mode;

class CommandAddress final : public QSpinBox
{
public:
    CommandAddress()
    {
        lineEdit()->setPlaceholderText("Enter address");
    }

protected:
    QString textFromValue(int value) const override
    {
        return value == 0 ? QString() : QSpinBox::textFromValue(value);
    }

    QValidator::State validate(QString &text, int &pos) const override
    {
        return text.isEmpty() ? QValidator::Acceptable : QSpinBox::validate(text, pos);
    }

    int valueFromText(const QString &text) const override
    {
        return text.isEmpty() ? 0 : QSpinBox::valueFromText(text);
    }
};

QString commandName(Type type, bool timed)
{
    static const QStringList names{"Single command", "Double command", "Regulating command",
                                   "Normalized setpoint", "Scaled setpoint", "Floating-point setpoint", "Bit string"};
    ControlCommand cmd;
    cmd.type = type;
    cmd.timed = timed;
    return names.at(int(type)) + " (" + QIec::toString(cmd.typeId()) + ")";
}

}

CommandDialog::CommandDialog(const QString &target, quint32 ioa, Type initial, QWidget *parent, int maxIoa)
    : QDialog(parent)
{
    setWindowTitle("Send command");
    setMinimumWidth(420);
    auto *form = new QFormLayout;
    auto *station = new QLabel(target);
    station->setTextFormat(Qt::PlainText);
    form->addRow("Station", station);
    auto *address = new CommandAddress;
    address->setObjectName("commandIoa");
    address->setRange(0, maxIoa);
    address->setValue(ioa);
    form->addRow("Command IOA", address);
    auto *type = new QComboBox;
    type->setObjectName("commandType");
    for (int i = 0; i <= int(Type::BitString); ++i)
        type->addItem(commandName(Type(i), false));
    type->setCurrentIndex(int(initial));
    form->addRow("Type", type);
    auto *choice = new QComboBox;
    choice->setObjectName("commandChoice");
    choice->setPlaceholderText("Choose value");
    form->addRow("Value", choice);
    auto *number = new QLineEdit;
    number->setObjectName("commandValue");
    auto *decimal = new DecimalValidator(number);
    auto *integer = new QIntValidator(-32768, 32767, number);
    integer->setLocale(decimal->locale());
    auto *bits32 = new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("0[xX][0-9a-fA-F]{1,8}|[0-9]{1,10}")), number);
    form->addRow("Value", number);
    auto *pulse = new QComboBox;
    pulse->setObjectName("commandPulse");
    pulse->addItems({"Default", "Short pulse", "Long pulse", "Persistent output"});
    form->addRow("Output", pulse);
    auto *mode = new QComboBox;
    mode->setObjectName("commandMode");
    mode->addItem("Select before operate", int(Mode::SelectBeforeOperate));
    mode->addItem("Select only", int(Mode::Select));
    mode->addItem("Execute", int(Mode::Direct));
    mode->addItem("Cancel selection", int(Mode::Cancel));
    form->addRow("Mode", mode);
    auto *timed = new QCheckBox("Time tag (CP56Time2a, UTC)");
    timed->setObjectName("commandTimed");
    form->addRow(timed);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto *send = buttons->addButton("Send", QDialogButtonBox::AcceptRole);
    send->setObjectName("sendCommandButton");
    send->setProperty(AppStyle::accentProperty, "primary");
    DialogLayout::setup(this, form, buttons);

    auto candidate = [=]() -> std::optional<ControlCommand> {
        ControlCommand cmd;
        cmd.ioa = address->value();
        cmd.type = Type(type->currentIndex());
        cmd.mode = Mode(mode->currentData().toInt());
        cmd.timed = timed->isChecked();
        if (ControlCommand::hasPulse(cmd.type)) {
            if (choice->currentIndex() < 0)
                return {};
            cmd.value = choice->currentIndex();
            cmd.pulse = pulse->currentIndex();
        } else {
            if (!number->hasAcceptableInput())
                return {};
            bool ok;
            auto text = number->text().trimmed();
            if (cmd.type == Type::BitString)
                cmd.value = text.toUInt(&ok, text.startsWith("0x", Qt::CaseInsensitive) ? 16 : 10);
            else
                cmd.value = text.replace(',', '.').toDouble(&ok);
            if (!ok)
                return {};
        }
        return cmd;
    };
    auto validate = [=] {
        const auto cmd = candidate();
        send->setEnabled(cmd && cmd->object());
    };
    auto updateType = [=] {
        const auto current = Type(type->currentIndex());
        const bool discrete = ControlCommand::hasPulse(current);
        form->setRowVisible(choice, discrete);
        form->setRowVisible(pulse, discrete);
        form->setRowVisible(number, !discrete);
        choice->clear();
        if (current == Type::Regulating)
            choice->addItems({"Lower", "Higher"});
        else
            choice->addItems({"Off", "On"});
        choice->setCurrentIndex(-1);
        pulse->setCurrentIndex(0);
        number->clear();
        if (current == Type::BitString)
            number->setValidator(bits32);
        else if (current == Type::Scaled)
            number->setValidator(integer);
        else
            number->setValidator(decimal);
        switch (current) {
        case Type::Normalized: number->setPlaceholderText("-1 … 0.999969482421875"); break;
        case Type::Scaled: number->setPlaceholderText("-32768 … 32767"); break;
        case Type::Floating: number->setPlaceholderText("32-bit floating point"); break;
        case Type::BitString: number->setPlaceholderText("0 … 4294967295 or 0xFFFFFFFF"); break;
        default: break;
        }
        const bool bits = current == Type::BitString;
        mode->setCurrentIndex(mode->findData(int(bits ? Mode::Direct : Mode::SelectBeforeOperate)));
        mode->setEnabled(!bits);
        validate();
        form->activate();
        layout()->invalidate();
        adjustSize();
    };
    connect(type, &QComboBox::currentIndexChanged, this, updateType);
    connect(timed, &QCheckBox::toggled, this, [type](bool checked) {
        for (int i = 0; i < type->count(); ++i)
            type->setItemText(i, commandName(Type(i), checked));
    });
    connect(address, &QSpinBox::valueChanged, this, validate);
    connect(choice, &QComboBox::currentIndexChanged, this, validate);
    connect(number, &QLineEdit::textChanged, this, validate);
    connect(mode, &QComboBox::currentIndexChanged, this, validate);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [=] {
        const auto cmd = candidate();
        if (!cmd)
            return;
        const auto obj = cmd->object();
        if (!obj)
            return;
        auto text = QString("Send %1 to %2?\n\nCommand IOA: %3\nValue: %4\nMode: %5")
            .arg(type->currentText(), target, address->cleanText(), commandDetail(*obj, CommandContext::Value),
                 mode->currentText());
        if (ControlCommand::hasPulse(cmd->type))
            text += "\nOutput: " + pulse->currentText();
        if (cmd->timed)
            text += "\nTime tag: UTC at send time";
        QMessageBox confirm(QMessageBox::Question, "Confirm command", text,
                            QMessageBox::Yes | QMessageBox::Cancel, this);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::Cancel);
        connect(this, &QDialog::rejected, &confirm, &QMessageBox::reject);
        if (confirm.exec() == QMessageBox::Yes) {
            _command = *cmd;
            accept();
        }
    });
    updateType();
}
