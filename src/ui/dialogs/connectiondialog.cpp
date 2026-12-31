#include "style/appstyle.h"
#include "connectiondialog.h"
#include <QtWidgets>
#include <QtSerialPort/QSerialPortInfo>

ConnectionDialog::ConnectionDialog(const ConnectionSettings &initial, QWidget *parent,
                                   bool showCommonAddress)
    : QDialog(parent), _settings(initial)
{
    setWindowTitle("New connection");
    auto *form = new QFormLayout(this);
    auto *name = new QLineEdit(initial.name);
    name->setObjectName("connectionName");
    name->setPlaceholderText("Optional");
    form->addRow("Name", name);
    auto *protocol = new QComboBox;
    protocol->setObjectName("protocol");
    protocol->addItems({"IEC 60870-5-104", "IEC 60870-5-101"});
    form->addRow("Protocol", protocol);
    auto *host = new QLineEdit(initial.host);
    host->setObjectName("host");
    form->addRow("Host", host);
    auto spin = [&](QString label, int value, int max) {
        auto *box = new QSpinBox;
        box->setRange(1, max);
        box->setValue(value);
        form->addRow(label, box);
        return box;
    };
    auto *port = spin("TCP port", initial.port, 65535);
    port->setObjectName("tcpPort");
    auto *device = new QComboBox;
    device->setObjectName("serialPort");
    device->setEditable(true);
    for (const auto &info : QSerialPortInfo::availablePorts())
        device->addItem(info.portName());
    if (!initial.line.portName.isEmpty())
        device->setCurrentText(initial.line.portName);
    form->addRow("Serial port", device);
    auto *baud = spin("Baud rate", initial.line.baudRate, 4000000);
    baud->setObjectName("baudRate");
    auto *link = spin("Link address", initial.line.linkAddress, 254);
    link->setObjectName("linkAddress");
    link->setMinimum(0);
    link->setValue(initial.line.linkAddress);
    QSpinBox *ca = nullptr;
    if (showCommonAddress) {
        ca = spin("Common address", initial.ca, 65534);
        ca->setObjectName("commonAddress");
        if (!initial.ca) {
            ca->setMinimum(0);
            ca->setSpecialValueText("No station");
            ca->setValue(0);
        }
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setProperty(AppStyle::accentProperty, "primary");
    form->addRow(buttons);
    auto refresh = [=] {
        bool serial = protocol->currentIndex() == 1;
        form->setRowVisible(host, !serial);
        form->setRowVisible(port, !serial);
        form->setRowVisible(device, serial);
        form->setRowVisible(baud, serial);
        form->setRowVisible(link, serial);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(
            !(serial ? device->currentText() : host->text()).trimmed().isEmpty());
    };
    connect(protocol, &QComboBox::currentIndexChanged, this, [this, refresh] {
        refresh();
        adjustSize();
    });
    connect(device, &QComboBox::currentTextChanged, this, refresh);
    connect(host, &QLineEdit::textChanged, this, refresh);
    connect(buttons, &QDialogButtonBox::accepted, this, [this, name, protocol, host, port, device, baud, link, ca] {
        _settings.name = name->text().trimmed();
        _settings.serial = protocol->currentIndex() == 1;
        _settings.host = host->text().trimmed();
        _settings.port = port->value();
        _settings.line.portName = device->currentText().trimmed();
        _settings.line.baudRate = baud->value();
        _settings.line.linkAddress = link->value();
        if (ca)
            _settings.ca = ca->value();
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    protocol->setCurrentIndex(initial.serial);
    refresh();
}
