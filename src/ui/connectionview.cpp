#include "dialogs/dialoglayout.h"
#include "connectionview.h"
#include "appicons.h"
#include "logactions.h"
#include "style/itemdelegate.h"
#include "style/appstyle.h"
#include "dialogs/commanddialog.h"
#include "formatters/reading.h"
#include "iec60870/trafficdecoder.h"
#include <QtWidgets>

namespace {
enum PointColumn { IOA, Name, Type, Value, Quality, Cause, Timestamp };

class RowDelegate : public ItemDelegate
{
public:
    using ItemDelegate::ItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem item(option);
        if (index.column() == 1 && index.data(Qt::UserRole).toBool())
            item.palette.setColor(QPalette::Text, option.palette.color(QPalette::Link));
        ItemDelegate::paint(painter, item, index);
        painter->fillRect(option.rect.left(), option.rect.bottom(), option.rect.width(), 1,
                          option.palette.color(QPalette::Mid));
    }
};

QString now()
{
    return QTime::currentTime().toString("HH:mm:ss.zzz");
}

QTableWidget *table(const QStringList &headers)
{
    auto *view = new QTableWidget(0, headers.size());
    view->setHorizontalHeaderLabels(headers);
    view->setFrameShape(QFrame::NoFrame);
    view->setShowGrid(false);
    view->setItemDelegate(new RowDelegate(view));
    view->setIconSize({14, 14});
    auto font = view->font();
    font.setBold(true);
    view->horizontalHeader()->setFont(font);
    view->horizontalHeader()->setHighlightSections(false);
    view->verticalHeader()->hide();
    view->verticalHeader()->setMinimumSectionSize(20);
    view->verticalHeader()->setDefaultSectionSize(24);
    view->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    view->horizontalHeader()->setStretchLastSection(true);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setWordWrap(false);
    return view;
}

void writeRow(QTableWidget *view, int row, const QStringList &fields, int editableColumn = -1)
{
    if (row == view->rowCount())
        view->insertRow(row);
    for (int i = 0; i < fields.size(); ++i) {
        if (i == editableColumn && view->item(row, i))
            continue;
        if (!view->item(row, i)) {
            auto *cell = new QTableWidgetItem;
            if (i != editableColumn)
                cell->setFlags(cell->flags() & ~Qt::ItemIsEditable);
            view->setItem(row, i, cell);
        }
        view->item(row, i)->setText(fields[i]);
    }
}

void appendLog(QTableWidget *view, const QStringList &fields)
{
    auto *scroll = view->verticalScrollBar();
    const bool follow = scroll->value() == scroll->maximum();
    if (view->rowCount() >= 2000)
        view->removeRow(0);
    writeRow(view, view->rowCount(), fields);
    if (follow)
        view->scrollToBottom();
}
}

ConnectionView::ConnectionView()
    : _connection(this)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *filters = new QHBoxLayout;
    filters->setContentsMargins(10, 9, 10, 9);
    filters->setSpacing(10);
    _search = new QLineEdit;
    _search->setObjectName("pointSearch");
    _search->setMaximumWidth(400);
    _search->setPlaceholderText("Search points (name, IOA)…");
    _search->setClearButtonEnabled(true);
    _search->addAction(AppIcons::icon("search"), QLineEdit::LeadingPosition);
    _types = new QComboBox;
    _types->setMaximumWidth(170);
    _types->addItem("All types");
    filters->addWidget(_search, 2);
    filters->addWidget(new QLabel("Type:"));
    filters->addWidget(_types, 1);
    filters->addStretch(2);
    layout->addLayout(filters);
    _points = table({"IOA", "Name", "Type", "Value", "Quality", "COT", "Timestamp"});
    _points->setObjectName("points");
    _points->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    _points->setColumnWidth(IOA, 78);
    _points->setColumnWidth(Name, 200);
    _points->setColumnWidth(Type, 128);
    _points->setColumnWidth(Value, 120);
    _points->setColumnWidth(Quality, 112);
    _points->setColumnWidth(Cause, 145);
    _points->setColumnWidth(Timestamp, 180);
    connect(_points, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (item->column() == Name && _points->item(item->row(), Timestamp)) {
            filterRow(item->row());
            emit configurationChanged();
        }
    });
    layout->addWidget(_points);
    _logs = new QTabWidget(this);
    _logs->setDocumentMode(true);
    auto tabFont = _logs->font();
    tabFont.setBold(true);
    _logs->tabBar()->setFont(tabFont);
    _traffic = table({"Time", "RX/TX", "Format", "ASDU", "CA", "Summary"});
    _traffic->setColumnWidth(0, 150);
    _traffic->setColumnWidth(1, 85);
    _traffic->setColumnWidth(3, 172);
    _traffic->setColumnWidth(4, 76);
    _traffic->verticalHeader()->setDefaultSectionSize(27);
    _events = table({"Time", "Event"});
    _logs->addTab(_traffic, "Traffic");
    _logs->addTab(_events, "Events");
    _traffic->setObjectName("traffic");
    _events->setObjectName("events");
    _trafficActions = new LogActions(_traffic, _logs, true);
    _eventActions = new LogActions(_events, _logs, false);
    connect(_search, &QLineEdit::textChanged, this, &ConnectionView::filter);
    connect(_types, &QComboBox::currentIndexChanged, this, &ConnectionView::filter);

    connect(&_connection, &ConnectionController::busyChanged, this, [this](bool busy) {
        if (!busy) {
            _runningPoll = 0;
            QTimer::singleShot(0, this, &ConnectionView::dispatchPoll);
        }
        emit statusChanged();
    });
    connect(&_connection, &ConnectionController::transportState, this, [this](const QString &state) {
        _state = state + " · " + _settings.endpoint();
        logEvent(_state);
        updateIcon();
    });
    connect(&_connection, &ConnectionController::operationEvent, this, &ConnectionView::message);
    connect(&_connection, &ConnectionController::errorOccurred, this, &ConnectionView::message);
    connect(this, &ConnectionView::message, this, &ConnectionView::logEvent);
    connect(&_connection, &ConnectionController::readyChanged, this, &ConnectionView::setReady);
    connect(&_connection, &ConnectionController::asduReceived, this, &ConnectionView::receive);
    connect(&_connection, &ConnectionController::frameTransferred, this, &ConnectionView::logFrame);
    connect(&_connection, &ConnectionController::linkError, this, &ConnectionView::logEvent);
    connect(&_connection, &ConnectionController::closed, this, [this] {
        _ready = false;
        _state = "Disconnected";
        logEvent(_state);
        updateIcon();
    });
}

void ConnectionView::attach(QTreeWidgetItem *root, const SessionConnection &connection)
{
    _root = root;
    _id = connection.id;
    _settings = connection.settings;
    _root->setText(0, _settings.displayName());
    _ca = _settings.ca;
    qDeleteAll(_timers);
    _timers.clear();
    _polling.clear();
    _queue.clear();
    _configuredStations.clear();
    _removedStations.clear();
    mergeStations(connection);
    updateIcon();
}

QTreeWidgetItem *ConnectionView::mergeStations(const SessionConnection &entry)
{
    for (auto ca : entry.removedStations)
        if (!_stations.contains(ca))
            _removedStations.insert(ca);

    auto add = [this](quint16 ca, const QString &name) {
        if (!ca)
            return _root;
        const bool first = !_settings.ca;
        if (first)
            _settings.ca = ca;
        auto *item = station(ca);
        if (first || (ca != _settings.ca && !_configuredStations.contains(ca))
            || (!name.isEmpty() && _configuredStations.value(ca).isEmpty())) {
            setStationName(ca, name);
            emit configurationChanged();
        }
        return item;
    };
    const auto primary = entry.settings.ca;
    auto alias = entry.stations.value(primary);
    if (alias.isEmpty() && primary != _settings.ca && entry.settings.name != _settings.name)
        alias = entry.settings.name;
    auto *selected = add(primary, alias);
    for (auto [ca, name] : entry.stations.asKeyValueRange())
        if (ca != primary)
            add(ca, name);

    for (auto [ca, poll] : entry.polling.asKeyValueRange()) {
        if (!_polling.contains(ca)) {
            configurePoll(ca, poll);
            emit configurationChanged();
        }
    }
    const QSignalBlocker blocker(_points);
    for (auto [address, name] : entry.names.asKeyValueRange()) {
        const auto [ca, ioa] = address;
        const int row = pointRow(ca, ioa);
        auto *cell = _points->item(row, Name);
        if (cell->text().isEmpty())
            cell->setText(name);
        else if (cell->text() != name)
            logEvent(QString("Kept existing name for CA %1, IOA %2").arg(ca).arg(ioa));
        filterRow(row);
    }
    _root->setExpanded(true);
    return selected;
}

void ConnectionView::setConnectionName(const QString &name)
{
    _settings.name = name;
    _root->setText(0, _settings.displayName());
}

void ConnectionView::applySettings(const ConnectionSettings &settings)
{
    Q_ASSERT(!connected());
    auto entry = snapshot();
    entry.settings = settings;
    const auto previous = targetName(_settings.ca);

    // Keep names at their original CA/IOA, never reuse live values for a new endpoint.
    _points->setRowCount(0);
    _rows.clear();
    _types->clear();
    _types->addItem("All types");
    _search->clear();
    _counts.clear();
    _stations.clear();
    qDeleteAll(_root->takeChildren());
    attach(_root, entry);
    const auto change = QString("Settings changed: %1 → %2").arg(previous, targetName(_ca));
    logEvent(change);
    if (_traffic->rowCount()) {
        appendLog(_traffic, {now(), {}, {}, {}, {}, change});
        _trafficActions->recordLastRow();
    }
}

SessionConnection ConnectionView::snapshot() const
{
    SessionConnection result{_id, _settings, {}, _configuredStations, _removedStations, _polling};
    for (int row = 0; row < _points->rowCount(); ++row) {
        const auto name = _points->item(row, Name)->text();
        if (!name.isEmpty()) {
            const auto *cell = _points->item(row, IOA);
            result.names.insert({cell->data(Qt::UserRole).value<quint16>(), cell->text().toUInt()}, name);
        }
    }
    return result;
}

void ConnectionView::open()
{
    _counts.clear();
    _state = "Connecting…";
    logEvent("Connecting to " + _root->text(0));
    _connection.open(_settings);
    updateIcon();
}

void ConnectionView::selectStation(quint16 ca)
{
    if (_ca == ca)
        return;
    _ca = ca;
    _points->clearSelection();
    filter();
}

int ConnectionView::nextStationAddress() const
{
    int ca = 1;
    while (ca < _settings.maxCa() && _stations.contains(ca))
        ++ca;
    return ca;
}

void ConnectionView::setStationName(quint16 ca, const QString &name)
{
    if (name.isEmpty() && ca == _settings.ca)
        _configuredStations.remove(ca);
    else
        _configuredStations.insert(ca, name);
    const auto label = name.isEmpty() ? QStringLiteral("Station") : name;
    _stations.value(ca)->setText(0, QString("%1 (CA %2)").arg(label).arg(ca));
}

void ConnectionView::clearStationPoints(quint16 ca, quint16 newCa)
{
    const QSignalBlocker blocker(_points);
    _points->clearSelection();
    for (int row = _points->rowCount() - 1; row >= 0; --row) {
        auto *cell = _points->item(row, IOA);
        if (cell->data(Qt::UserRole).toUInt() != ca)
            continue;
        if (!newCa || _points->item(row, Name)->text().isEmpty()) {
            _points->removeRow(row);
            continue;
        }
        cell->setData(Qt::UserRole, newCa);
        writeRow(_points, row, {cell->text(), {}, {}, {}, "No data", {}, {}}, Name);
        _points->item(row, Quality)->setIcon({});
    }

    // Removing rows shifts the indices of other stations sharing this table.
    _rows.clear();
    const auto type = _types->currentText();
    const QSignalBlocker typeBlocker(_types);
    _types->clear();
    _types->addItem("All types");
    for (int row = 0; row < _points->rowCount(); ++row) {
        const auto *cell = _points->item(row, IOA);
        _rows.insert((cell->data(Qt::UserRole).toULongLong() << 32) | cell->text().toUInt(), row);
        const auto value = _points->item(row, Type)->text();
        if (!value.isEmpty() && _types->findText(value) < 0)
            _types->addItem(value);
    }
    _types->setCurrentText(type);
    filter();
}

void ConnectionView::addStation()
{
    if (_root && (!_settings.serial || !_settings.ca))
        configureStation(0);
}

void ConnectionView::editStation()
{
    if (!busy() && _stations.contains(_ca))
        configureStation(_ca);
}

void ConnectionView::configureStation(quint16 oldCa)
{
    QDialog dialog(this);
    dialog.setWindowTitle(oldCa ? "Edit station" : "Add station");
    auto *form = new QFormLayout;
    auto *name = new QLineEdit(_configuredStations.value(oldCa));
    name->setObjectName("stationName");
    name->setPlaceholderText("Optional");
    form->addRow("Name", name);
    auto *address = new QSpinBox;
    address->setObjectName("commonAddress");
    address->setRange(1, _settings.maxCa());
    address->setValue(oldCa ? oldCa : nextStationAddress());
    form->addRow("Common address", address);
    const auto previousPoll = _polling.value(oldCa);
    auto *onConnect = new QCheckBox("General interrogation on connect");
    onConnect->setObjectName("pollOnConnect");
    onConnect->setChecked(previousPoll.onConnect);
    form->addRow(onConnect);
    auto *interval = new QSpinBox;
    interval->setObjectName("pollSeconds");
    interval->setRange(0, 86400);
    interval->setSpecialValueText("Off");
    interval->setSuffix(" s");
    interval->setValue(previousPoll.intervalSeconds);
    form->addRow("Periodic interrogation", interval);
    auto *warning = new QLabel("This address is already in use.");
    form->addRow(warning);
    form->setSizeConstraint(QLayout::SetFixedSize);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setProperty(AppStyle::accentProperty, "primary");
    DialogLayout::setup(&dialog, form, buttons);
    auto validate = [this, oldCa, address, warning, buttons] {
        const auto ca = address->value();
        const bool duplicate = ca != oldCa && _stations.contains(ca);
        warning->setVisible(duplicate);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!duplicate);
    };
    connect(address, &QSpinBox::valueChanged, &dialog, validate);
    connect(_root->treeWidget()->model(), &QAbstractItemModel::rowsInserted, &dialog, validate, Qt::QueuedConnection);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    validate();
    if (dialog.exec() != QDialog::Accepted)
        return;

    const quint16 ca = address->value();
    const auto label = name->text().trimmed();
    const StationPoll poll{onConnect->isChecked(), interval->value()};
    if (oldCa != ca && _stations.contains(ca))
        return;
    if (!oldCa) {
        if (_settings.serial && _settings.ca)
            return;
        auto *item = station(ca);
        setStationName(ca, label);
        configurePoll(ca, poll);
        _root->setExpanded(true);
        _root->treeWidget()->setCurrentItem(item);
        emit configurationChanged();
        return;
    }
    if (oldCa == ca && label == _configuredStations.value(ca)
        && poll.onConnect == previousPoll.onConnect && poll.intervalSeconds == previousPoll.intervalSeconds)
        return;
    const auto previous = targetName(oldCa);
    if (oldCa != ca) {
        configurePoll(oldCa, {});
        auto *item = _stations.take(oldCa);
        _stations.insert(ca, item);
        item->setData(0, Qt::UserRole, ca);
        _configuredStations.remove(oldCa);
        _removedStations.insert(oldCa);
        _removedStations.remove(ca);
        if (_settings.ca == oldCa)
            _settings.ca = ca;
        _ca = ca;
        clearStationPoints(oldCa, ca);
    }
    setStationName(ca, label);
    configurePoll(ca, poll);
    logEvent(QString("Station changed: %1 → %2").arg(previous, targetName(ca)));
    emit configurationChanged();
}

void ConnectionView::removeStation()
{
    const auto ca = _ca;
    if (busy() || !_stations.contains(ca))
        return;
    const auto previous = targetName(ca);
    QMessageBox prompt(QMessageBox::Question, "Remove station", "Remove " + previous + "?",
                       QMessageBox::Cancel, this);
    prompt.setTextFormat(Qt::PlainText);
    prompt.setInformativeText("This removes the station and its point names. Other stations are unaffected.");
    auto *remove = prompt.addButton("Remove", QMessageBox::DestructiveRole);
    prompt.setDefaultButton(QMessageBox::Cancel);
    prompt.exec();
    if (prompt.clickedButton() != remove)
        return;

    auto *tree = _root->treeWidget();
    configurePoll(ca, {});
    _removedStations.insert(ca);
    _configuredStations.remove(ca);
    {
        const QSignalBlocker blocker(tree);
        delete _stations.take(ca);
        if (_settings.ca == ca)
            _settings.ca = _root->childCount() ? _root->child(0)->data(0, Qt::UserRole).toUInt() : 0;
        tree->setCurrentItem(_stations.value(_settings.ca, _root));
    }
    _ca = _settings.ca;
    clearStationPoints(ca);
    logEvent("Removed station " + previous);
    emit configurationChanged();
    emit statusChanged();
}

void ConnectionView::configurePoll(quint16 ca, StationPoll poll)
{
    delete _timers.take(ca);
    _queue.removeAll(ca);
    if (!poll.enabled()) {
        _polling.remove(ca);
        return;
    }
    _polling.insert(ca, poll);
    if (poll.intervalSeconds) {
        auto *timer = new QTimer(this);
        timer->setInterval(poll.intervalSeconds * 1000);
        connect(timer, &QTimer::timeout, this, [this, ca] { enqueue(ca); });
        _timers.insert(ca, timer);
        if (_ready)
            timer->start();
    }
}

void ConnectionView::enqueue(quint16 ca)
{
    if (!_ready || _queue.contains(ca) || _runningPoll == ca)
        return;
    _queue.append(ca);
    if (_queue.size() == 1)
        QTimer::singleShot(0, this, &ConnectionView::dispatchPoll);
}

void ConnectionView::dispatchPoll()
{
    if (!_ready || busy() || _queue.isEmpty())
        return;
    const auto ca = _queue.takeFirst();
    if (_stations.contains(ca)) {
        _runningPoll = ca;
        if (!_connection.interrogate(ca))
            logEvent(QString("General interrogation rejected locally · CA %1").arg(ca));
    }
    if (!busy()) {
        _runningPoll = 0;
        if (!_queue.isEmpty())
            QTimer::singleShot(0, this, &ConnectionView::dispatchPoll);
    }
}

void ConnectionView::interrogateAll()
{
    for (int i = 0; i < _root->childCount(); ++i)
        enqueue(_root->child(i)->data(0, Qt::UserRole).toUInt());
}

void ConnectionView::request(Request type)
{
    const auto ca = _ca;
    const bool read = type == Request::Read;
    const bool counters = type == Request::Counters;
    QInputDialog dialog(this);
    dialog.setWindowTitle(read ? "Read point" : counters ? "Counter interrogation" : "Group interrogation");
    dialog.setLabelText(targetName(ca) + (read ? "\nInformation object address" : "\nGroup"));
    if (read) {
        dialog.setInputMode(QInputDialog::IntInput);
        dialog.setIntRange(1, _settings.maxIoa());
        const int row = _points->currentRow();
        if (row >= 0 && !_points->isRowHidden(row) && _points->item(row, IOA)->isSelected())
            dialog.setIntValue(_points->item(row, IOA)->text().toInt());
    } else {
        QStringList groups;
        if (counters)
            groups << "All counters";
        for (int i = 1; i <= (counters ? 4 : 16); ++i)
            groups << QString::number(i);
        dialog.setComboBoxItems(groups);
    }
    connect(&_connection, &ConnectionController::readyChanged, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const auto group = dialog.textValue().toInt();
    const bool sent = read ? _connection.readPoint(ca, dialog.intValue())
        : counters ? _connection.interrogateCounters(ca, group ? group : 5)
                   : _connection.interrogate(ca, group);
    if (!sent)
        logEvent(dialog.windowTitle() + " rejected locally");
}

void ConnectionView::interrogate()
{
    if (!_connection.interrogate(_ca))
        logEvent("General interrogation rejected locally");
}

QString ConnectionView::targetName(quint16 ca) const
{
    if (!ca)
        return _root->text(0);
    const auto name = _configuredStations.value(ca);
    const auto address = name.isEmpty() ? QString("CA %1").arg(ca) : QString("%1 (CA %2)").arg(name).arg(ca);
    return _root->text(0) + " · " + address;
}

void ConnectionView::syncClock()
{
    const auto ca = _ca;
    QDialog dialog(this);
    dialog.setWindowTitle("Clock sync");
    auto *form = new QFormLayout;
    auto *target = new QLabel(targetName(ca));
    target->setTextFormat(Qt::PlainText);
    form->addRow("Station", target);
    auto *zone = new QComboBox;
    zone->addItems({"Local computer time", "UTC"});
    form->addRow("Set station clock to", zone);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton("Synchronize", QDialogButtonBox::AcceptRole);
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    DialogLayout::setup(&dialog, form, buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(&_connection, &ConnectionController::readyChanged, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const auto time = zone->currentIndex() == 0 ? QDateTime::currentDateTime() : QDateTime::currentDateTimeUtc();
    if (!_connection.synchronizeClock(ca, time))
        logEvent("Clock synchronization rejected locally");
}

void ConnectionView::sendCommand()
{
    const auto ca = _ca;
    const int row = _points->currentRow();
    const bool selected = row >= 0 && !_points->isRowHidden(row) && _points->item(row, IOA)->isSelected();
    const auto ioa = selected ? _points->item(row, IOA)->text().toUInt() : 0;
    const bool doublePoint = selected && _points->item(row, Type)->text().startsWith("M_DP_");
    CommandDialog dialog(targetName(ca), ioa, doublePoint, this, _settings.maxIoa());
    connect(&_connection, &ConnectionController::readyChanged, &dialog, &QDialog::reject);
    if (dialog.exec() == QDialog::Accepted && !_connection.sendCommand(ca, dialog.command()))
        logEvent("Command rejected locally");
}

void ConnectionView::updateIcon()
{
    const auto kind = _ready ? StatusKind::Good :
                      connected() ? StatusKind::Warning : StatusKind::Inactive;
    if (_root)
        _root->setIcon(0, AppIcons::statusDot(kind));
    emit statusChanged();
}

void ConnectionView::setReady(bool active)
{
    if (_ready && !active) {
        const auto icon = AppIcons::statusDot(StatusKind::Inactive);
        for (int row = 0; row < _points->rowCount(); ++row) {
            if (_points->item(row, Timestamp)->text().isEmpty())
                continue;
            auto *quality = _points->item(row, Quality);
            quality->setText("Stale");
            quality->setIcon(icon);
        }
    }
    if (active != _ready) {
        _ready = active;
        _queue.clear();
        _runningPoll = 0;
        for (auto *timer : std::as_const(_timers)) {
            if (active)
                timer->start();
            else
                timer->stop();
        }
        if (active) {
            for (auto [ca, poll] : _polling.asKeyValueRange())
                if (poll.onConnect)
                    enqueue(ca);
        }
    }
    const auto peer = _settings.endpoint();
    _state = active ? QString("Connected %1   |   %2").arg(peer, _settings.serial ? "Link active" : "STARTDT active")
                    : QString("Transfer inactive   %1").arg(peer);
    logEvent(_state);
    updateIcon();
}

void ConnectionView::logEvent(const QString &message)
{
    appendLog(_events, {now(), message});
    _eventActions->recordLastRow();
}

void ConnectionView::logFrame(const QByteArray &frame, bool incoming)
{
    const auto stats = _connection.statistics();
    _counts = QString("  |   RX %1    TX %2").arg(stats.framesReceived).arg(stats.framesSent);
    emit countsChanged();
    const auto decoded = TrafficDecoder::decode(frame, _settings);
    appendLog(_traffic, {now(), incoming ? "RX" : "TX", decoded.format, decoded.type,
                         decoded.ca, decoded.summary});
    const int row = _traffic->rowCount() - 1;
    _traffic->item(row, 0)->setData(Qt::UserRole, frame);
    _traffic->item(row, 1)->setData(Qt::UserRole, !incoming);
    _trafficActions->recordLastRow();
    if (!decoded.type.isEmpty())
        _traffic->item(row, 5)->setToolTip(decoded.summary + "\n" + QString::fromLatin1(frame.toHex(' ')));
}

QTreeWidgetItem *ConnectionView::station(quint16 ca)
{
    _removedStations.remove(ca);
    if (!_settings.ca) {
        _settings.ca = ca;
        _ca = ca;
        emit statusChanged();
    }
    if (!_stations.contains(ca)) {
        auto *item = new QTreeWidgetItem(_root, {QString("Station (CA %1)").arg(ca)});
        item->setIcon(0, AppIcons::icon("network"));
        item->setSizeHint(0, QSize(150, 30));
        item->setData(0, Qt::UserRole, ca);
        _stations.insert(ca, item);
    }
    return _stations.value(ca);
}

int ConnectionView::pointRow(quint16 ca, quint32 ioa)
{
    const quint64 key = (quint64(ca) << 32) | ioa;
    const auto found = _rows.constFind(key);
    if (found != _rows.cend())
        return found.value();
    station(ca);
    const int row = _points->rowCount();
    _rows.insert(key, row);
    writeRow(_points, row, {QString::number(ioa), {}, {}, {}, "No data", {}, {}}, Name);
    _points->item(row, IOA)->setData(Qt::UserRole, ca);
    return row;
}

void ConnectionView::receive(const QIecAsdu &a)
{
    if (a.cause.test || a.cause.negative || !a.commonAddress || a.commonAddress > _settings.maxCa())
        return;
    if (_removedStations.contains(a.commonAddress))
        return;
    const auto type = QIec::toString(a.type());
    for (const auto &object : a.objects) {
        const auto point = reading(object);
        if (point.value.isEmpty())
            continue;
        if (_types->findText(type) < 0)
            _types->addItem(type);
        const int row = pointRow(a.commonAddress, object.address);
        writeRow(_points, row, {QString::number(object.address), QString(), type, point.value, point.status,
                                QIec::toString(a.cause.value()), timeTag(object)}, Name);
        const auto kind = point.status == "Good" ? StatusKind::Good : StatusKind::Warning;
        _points->item(row, Quality)->setIcon(AppIcons::statusDot(kind));
        filterRow(row);
    }
}

void ConnectionView::filter()
{
    for (int row = 0; row < _points->rowCount(); ++row)
        filterRow(row);
}

void ConnectionView::filterRow(int row)
{
    auto *item = _points->item(row, IOA);
    const auto query = _search->text();
    const bool matches = item->text().contains(query)
        || _points->item(row, Name)->text().contains(query, Qt::CaseInsensitive);
    _points->setRowHidden(row, item->data(Qt::UserRole).toUInt() != _ca || !matches
        || (_types->currentIndex() > 0 && _points->item(row, Type)->text() != _types->currentText()));
}
