#include "dialogs/dialoglayout.h"
#include "style/appstyle.h"
#include "connectiondialog.h"
#include <QtWidgets>
#include <QtSerialPort/QSerialPortInfo>

namespace {
bool editAdvanced(ConnectionSettings &settings, QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(settings.serial ? "Advanced — IEC 60870-5-101" : "Advanced — IEC 60870-5-104");
    auto *layout = new QVBoxLayout;
    layout->setSizeConstraint(QLayout::SetFixedSize);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(6);
    grid->setColumnMinimumWidth(2, 8);
    layout->addLayout(grid);
    constexpr int left = 0;
    constexpr int right = 3;
    int leftRow = 0;
    int rightRow = 0;
    auto addField = [&](int column, const QString &label, QWidget *field) {
        const int row = column == left ? leftRow++ : rightRow++;
        auto *caption = new QLabel(label);
        caption->setBuddy(field);
        grid->addWidget(caption, row, column, Qt::AlignLeft | Qt::AlignVCenter);
        grid->addWidget(field, row, column + 1, Qt::AlignVCenter);
    };
    auto *warning = new QLabel;
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setProperty(AppStyle::accentProperty, "primary");
    layout->addWidget(warning);
    DialogLayout::setup(&dialog, layout, buttons);
    auto validate = [warning, ok](const QString &error) {
        warning->setText(error);
        warning->setVisible(!error.isEmpty());
        ok->setEnabled(error.isEmpty());
    };
    auto number = [&addField](int column, QString key, QString label, int value, int min, int max) {
        auto *field = new QSpinBox;
        field->setObjectName(key);
        field->setRange(min, max);
        field->setValue(value);
        addField(column, label, field);
        return field;
    };
    QJsonObject data;
    if (!settings.serial) {
        const auto &tcp = settings.tcp;
        number(left, "t0", "T0 (s)", tcp.t0.count(), 1, 86400);
        auto *t1 = number(left, "t1", "T1 (s)", tcp.t1.count(), 1, 86400);
        auto *t2 = number(left, "t2", "T2 (s)", tcp.t2.count(), 1, 86400);
        number(left, "t3", "T3 (s)", tcp.t3.count(), 1, 86400);
        auto *k = number(left, "k", "K", tcp.k, 1, 32767);
        auto *w = number(left, "w", "W", tcp.w, 1, 32767);
        auto *start = new QCheckBox("Automatic STARTDT");
        start->setObjectName("autoStart");
        start->setChecked(tcp.autoStart);
        grid->addWidget(start, rightRow++, right, 1, 2, Qt::AlignLeft | Qt::AlignVCenter);
        auto *retry = new QCheckBox("Automatic reconnect");
        retry->setObjectName("autoReconnect");
        retry->setChecked(settings.autoReconnect);
        grid->addWidget(retry, rightRow++, right, 1, 2, Qt::AlignLeft | Qt::AlignVCenter);
        auto *delay = number(right, "reconnectMs", "Retry interval (ms)", settings.reconnectMs, 100, 3600000);
        grid->setColumnMinimumWidth(left + 1, delay->sizeHint().width());
        delay->setEnabled(retry->isChecked());
        QObject::connect(retry, &QCheckBox::toggled, delay, &QWidget::setEnabled);
        number(right, "originator", "Originator address", settings.originator, 0, 255);
        auto check = [=] {
            if (t2->value() >= t1->value())
                validate("T2 must be less than T1.");
            else if (w->value() > k->value())
                validate("W must not exceed K.");
            else
                validate({});
        };
        for (auto *field : {t1, t2, k, w})
            QObject::connect(field, &QSpinBox::valueChanged, &dialog, check);
        check();
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [=, &data] {
            data["autoStart"] = start->isChecked();
            data["autoReconnect"] = retry->isChecked();
        });
    } else {
        const auto &line = settings.line;
        auto *parity = new QComboBox;
        parity->setObjectName("parity");
        parity->addItem("None", QSerialPort::NoParity);
        parity->addItem("Even", QSerialPort::EvenParity);
        parity->addItem("Odd", QSerialPort::OddParity);
        parity->setCurrentIndex(parity->findData(int(line.parity)));
        addField(left, "Parity", parity);
        number(left, "stopBits", "Stop bits", line.stopBits, 1, 2);
        auto *balanced = new QComboBox;
        balanced->setObjectName("linkMode");
        balanced->addItems({"Unbalanced", "Balanced"});
        balanced->setCurrentIndex(line.mode == QIec101Parameters::Mode::Balanced);
        addField(left, "Link mode", balanced);
        auto *width = number(left, "linkSize", "Link address bytes", line.linkAddressSize, 0, 2);
        auto *master = number(left, "masterAddress", "Master address", line.masterAddress, 0, 65534);
        auto *cot = number(left, "cotSize", "COT bytes", line.application.causeOfTransmissionSize, 1, 2);
        auto *caSize = number(left, "caSize", "CA bytes", line.application.commonAddressSize, 1, 2);
        number(left, "ioaSize", "IOA bytes", line.application.informationObjectAddressSize, 1, 3);
        number(right, "responseMs", "Response timeout (ms)", line.responseTimeoutMs, 1, 3600000);
        number(right, "frameMs", "Frame timeout (ms)", line.frameTimeoutMs, 1, 3600000);
        auto *poll = number(right, "pollMs", "Link poll (ms)", line.pollIntervalMs, 1, 3600000);
        number(right, "reconnectMs", "Link retry (ms)", line.reconnectMs, 1, 3600000);
        auto *test = number(right, "linkTestMs", "Link test (ms)", line.linkTestMs, 0, 3600000);
        number(right, "retries", "Max retries", line.maxRetries, 0, 255);
        auto *origin = number(right, "originator", "Originator address", settings.originator, 0, 255);
        auto check = [=, &settings] {
            origin->setEnabled(cot->value() == 2);
            const bool isBalanced = balanced->currentIndex() == 1;
            width->setMinimum(isBalanced ? 0 : 1);
            master->setEnabled(isBalanced && width->value());
            test->setEnabled(isBalanced);
            poll->setEnabled(!isBalanced);
            if (width->value() == 1 && (settings.line.linkAddress > 254 || (isBalanced && master->value() > 254)))
                validate("One-byte link addresses must not exceed 254.");
            else if (caSize->value() == 1 && settings.ca > 254)
                validate("One-byte common addresses must not exceed 254.");
            else
                validate({});
        };
        QObject::connect(balanced, &QComboBox::currentIndexChanged, &dialog, check);
        for (auto *field : {width, master, caSize, cot})
            QObject::connect(field, &QSpinBox::valueChanged, &dialog, check);
        check();
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [=, &data] {
            data["parity"] = parity->currentData().toInt();
            data["balanced"] = balanced->currentIndex() == 1;
        });
    }
    number(right, "timeoutMs", "Command timeout (ms)", settings.timeoutMs, 1, 3600000);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return false;

    for (auto *field : dialog.findChildren<QSpinBox *>())
        data[field->objectName()] = field->value();
    if (settings.serial && data["cotSize"].toInt() == 1)
        data["originator"] = 0;
    if (!settings.setAdvanced(data)) {
        QMessageBox::warning(parent, dialog.windowTitle(), "Invalid connection parameters.");
        return false;
    }
    return true;
}
}

ConnectionDialog::ConnectionDialog(const ConnectionSettings &initial, QWidget *parent, Mode mode)
    : QDialog(parent), _settings(initial), _tcpDraft(initial), _serialDraft(initial)
{
    _tcpDraft.serial = false;
    _serialDraft.serial = true;
    setWindowTitle(mode == Mode::Create ? "New connection" : "Edit connection");
    setMinimumWidth(420);
    auto *form = new QFormLayout;
    auto *name = new QLineEdit(initial.name);
    name->setObjectName("connectionName");
    name->setPlaceholderText("Optional");
    form->addRow("Name", name);
    QComboBox *protocol = nullptr;
    if (mode == Mode::Create) {
        protocol = new QComboBox;
        protocol->setObjectName("protocol");
        protocol->addItems({"IEC 60870-5-104", "IEC 60870-5-101"});
        protocol->setCurrentIndex(initial.serial);
        form->addRow("Protocol", protocol);
    }
    auto isSerial = [protocol, serial = initial.serial] {
        return protocol ? protocol->currentIndex() == 1 : serial;
    };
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
    auto *link = spin("Link address", initial.line.linkAddress, 65534);
    link->setObjectName("linkAddress");
    link->setMinimum(0);
    link->setValue(initial.line.linkAddress);
    QSpinBox *ca = nullptr;
    if (mode == Mode::Create) {
        ca = spin("Common address", initial.ca, 65534);
        ca->setObjectName("commonAddress");
    }
    auto *warning = new QLabel;
    form->addRow(warning);
    auto *advanced = new QPushButton("Advanced…");
    advanced->setObjectName("advanced");
    advanced->setAutoDefault(false);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setProperty(AppStyle::accentProperty, "primary");
    DialogLayout::setup(this, form, buttons, advanced);

    auto refresh = [=] {
        const bool serial = isSerial();
        form->setRowVisible(host, !serial);
        form->setRowVisible(port, !serial);
        form->setRowVisible(device, serial);
        form->setRowVisible(baud, serial);
        form->setRowVisible(link, serial);
        link->setEnabled(_serialDraft.line.linkAddressSize != 0);
        QString error;
        if (serial && _serialDraft.line.linkAddressSize == 1 && link->value() > 254)
            error = "One-byte link addresses must not exceed 254.";
        else if (serial && ca && ca->value() > _serialDraft.maxCa())
            error = "One-byte common addresses must not exceed 254.";
        warning->setText(error);
        form->setRowVisible(warning, !error.isEmpty());
        buttons->button(QDialogButtonBox::Ok)->setEnabled(error.isEmpty()
            && !(serial ? device->currentText() : host->text()).trimmed().isEmpty());
    };
    auto resizeForm = [this, form, refresh] {
        refresh();
        form->activate();
        layout()->invalidate();
        adjustSize();
    };
    if (protocol)
        connect(protocol, &QComboBox::currentIndexChanged, this, resizeForm);
    connect(link, &QSpinBox::valueChanged, this, resizeForm);
    if (ca)
        connect(ca, &QSpinBox::valueChanged, this, resizeForm);
    connect(device, &QComboBox::currentTextChanged, this, refresh);
    connect(host, &QLineEdit::textChanged, this, refresh);
    connect(advanced, &QPushButton::clicked, this, [=] {
        auto &draft = isSerial() ? _serialDraft : _tcpDraft;
        auto candidate = draft;
        candidate.line.linkAddress = link->value();
        if (ca)
            candidate.ca = ca->value();
        if (editAdvanced(candidate, this)) {
            draft = candidate;
            resizeForm();
        }
    });
    connect(buttons, &QDialogButtonBox::accepted, this, [=] {
        _settings = isSerial() ? _serialDraft : _tcpDraft;
        _settings.name = name->text().trimmed();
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
    refresh();
}
