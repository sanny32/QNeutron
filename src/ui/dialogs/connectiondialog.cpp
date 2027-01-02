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
    auto addField = [&](int column, const QString &label, QWidget *field, const QString &tip) {
        const int row = column == left ? leftRow++ : rightRow++;
        auto *caption = new QLabel(label);
        caption->setBuddy(field);
        caption->setToolTip(tip);
        field->setToolTip(tip);
        grid->addWidget(caption, row, column, Qt::AlignLeft | Qt::AlignVCenter);
        grid->addWidget(field, row, column + 1, Qt::AlignVCenter);
    };
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setProperty(AppStyle::accentProperty, "primary");
    DialogLayout::setup(&dialog, layout, buttons);
    auto number = [&addField](int column, QString key, QString label, int value, int min, int max, const QString &tip) {
        auto *field = new QSpinBox;
        field->setObjectName(key);
        field->setRange(min, max);
        field->setValue(value);
        addField(column, label, field, tip);
        return field;
    };
    QJsonObject data;
    if (!settings.serial) {
        const auto &tcp = settings.tcp;
        number(left, "t0", "T0 (s)", tcp.t0.count(), 1, 86400,
               "How long to wait for the TCP connection to open.");
        auto *t1 = number(left, "t1", "T1 (s)", tcp.t1.count(), 1, 86400,
               "How long to wait for the peer to acknowledge a sent frame or confirm a control request.");
        auto *t2 = number(left, "t2", "T2 (s)", tcp.t2.count(), 1, 86400,
               "Maximum delay before acknowledging received data. Must be shorter than T1.");
        number(left, "t3", "T3 (s)", tcp.t3.count(), 1, 86400,
               "After this much idle time, send a test frame to check the connection.");
        auto *k = number(left, "k", "K", tcp.k, 1, 32767,
               "Maximum number of data frames we can send before waiting for an acknowledgement.");
        auto *w = number(left, "w", "W", tcp.w, 1, 32767,
               "Acknowledge received data after this many frames or when T2 expires, whichever comes first.");
        auto *start = new QCheckBox("Automatic STARTDT");
        start->setObjectName("autoStart");
        start->setChecked(tcp.autoStart);
        start->setToolTip("Start data transfer automatically when TCP connects. Otherwise use Start data transfer manually.");
        grid->addWidget(start, rightRow++, right, 1, 2, Qt::AlignLeft | Qt::AlignVCenter);
        auto *retry = new QCheckBox("Automatic reconnect");
        retry->setObjectName("autoReconnect");
        retry->setChecked(settings.autoReconnect);
        retry->setToolTip("Try to reconnect automatically if the TCP connection fails or drops.");
        grid->addWidget(retry, rightRow++, right, 1, 2, Qt::AlignLeft | Qt::AlignVCenter);
        auto *delay = number(right, "reconnectMs", "Retry interval (ms)", settings.reconnectMs, 100, 3600000,
               "How long to wait before trying to reconnect after a disconnection.");
        grid->setColumnMinimumWidth(left + 1, delay->sizeHint().width());
        delay->setEnabled(retry->isChecked());
        QObject::connect(retry, &QCheckBox::toggled, delay, &QWidget::setEnabled);
        number(right, "originator", "Originator address", settings.originator, 0, 255,
               "Identifies the client that sent the request. Use 0 if the station does not require an ID.");
        auto check = [=] {
            ok->setEnabled(t2->value() < t1->value() && w->value() <= k->value());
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
        addField(left, "Parity", parity,
               "Error check for each serial character. Match the setting on the remote device.");
        number(left, "stopBits", "Stop bits", line.stopBits, 1, 2,
               "Number of stop bits at the end of each serial character. Match the remote device.");
        auto *balanced = new QComboBox;
        balanced->setObjectName("linkMode");
        balanced->addItems({"Unbalanced", "Balanced"});
        balanced->setCurrentIndex(line.mode == QIec101Parameters::Mode::Balanced);
        addField(left, "Link mode", balanced,
               "Unbalanced: only the master starts exchanges.\nBalanced: either side can start an exchange.");
        auto *width = number(left, "linkSize", "Link address bytes", line.linkAddressSize, 0, 2,
               "Size of the device address on the serial link. Use 0 for a balanced link without addresses.");
        auto *master = number(left, "masterAddress", "Master address", line.masterAddress, 0, 65534,
               "Local link address of this master in balanced mode.");
        auto *cot = number(left, "cotSize", "COT bytes", line.application.causeOfTransmissionSize, 1, 2,
               "Size of the cause of transmission field, which explains why data was sent.\nTwo bytes include the originator address.");
        auto *caSize = number(left, "caSize", "CA bytes", line.application.commonAddressSize, 1, 2,
               "Size of the common address that identifies a station.");
        number(left, "ioaSize", "IOA bytes", line.application.informationObjectAddressSize, 1, 3,
               "Size of the information object address that identifies a point within a station.");
        number(right, "responseMs", "Response timeout (ms)", line.responseTimeoutMs, 1, 3600000,
               "How long to wait for a reply to a serial link request before retrying.");
        number(right, "frameMs", "Frame timeout (ms)", line.frameTimeoutMs, 1, 3600000,
               "How long to wait for the rest of an incomplete serial frame before discarding it.");
        auto *poll = number(right, "pollMs", "Link poll (ms)", line.pollIntervalMs, 1, 3600000,
               "How often to ask the device for pending data in unbalanced mode.");
        number(right, "reconnectMs", "Link retry (ms)", line.reconnectMs, 1, 3600000,
               "How long to wait before trying to restore a failed serial link.");
        auto *test = number(right, "linkTestMs", "Link test (ms)", line.linkTestMs, 0, 3600000,
               "Interval between link checks in balanced mode. Set to 0 to disable these checks.");
        number(right, "retries", "Max retries", line.maxRetries, 0, 255,
               "Number of times to resend an unanswered link request before declaring the link down.");
        auto *origin = number(right, "originator", "Originator address", settings.originator, 0, 255,
               "Identifies the client that sent the request. Requires a two-byte cause of transmission field.");
        auto check = [=, &settings] {
            origin->setEnabled(cot->value() == 2);
            const bool isBalanced = balanced->currentIndex() == 1;
            width->setMinimum(isBalanced ? 0 : 1);
            master->setEnabled(isBalanced && width->value());
            test->setEnabled(isBalanced);
            poll->setEnabled(!isBalanced);
            const bool validLink = width->value() != 1
                || (settings.line.linkAddress <= 254 && (!isBalanced || master->value() <= 254));
            ok->setEnabled(validLink && (caSize->value() != 1 || settings.ca <= 254));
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
    number(right, "timeoutMs", "Command timeout (ms)", settings.timeoutMs, 1, 3600000,
           "How long to wait for the station to respond to a command, read, interrogation or clock sync.");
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
        const bool validLink = !serial || _serialDraft.line.linkAddressSize != 1 || link->value() <= 254;
        const bool validCa = !serial || !ca || ca->value() <= _serialDraft.maxCa();
        buttons->button(QDialogButtonBox::Ok)->setEnabled(validLink && validCa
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
    connect(link, &QSpinBox::valueChanged, this, refresh);
    if (ca)
        connect(ca, &QSpinBox::valueChanged, this, refresh);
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
