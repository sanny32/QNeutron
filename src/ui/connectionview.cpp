#include "connectionview.h"
#include "appicons.h"
#include "style/itemdelegate.h"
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
    connect(_search, &QLineEdit::textChanged, this, &ConnectionView::filter);
    connect(_types, &QComboBox::currentIndexChanged, this, &ConnectionView::filter);

    connect(&_connection, &ConnectionController::busyChanged, this, &ConnectionView::statusChanged);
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
    _configuredStations.clear();
    mergeStations(connection);
    updateIcon();
}

QTreeWidgetItem *ConnectionView::mergeStations(const SessionConnection &entry)
{
    auto add = [this](quint16 ca, const QString &name) {
        auto *item = station(ca);
        if (ca != _settings.ca) {
            bool changed = !_configuredStations.contains(ca);
            auto &alias = _configuredStations[ca];
            if (alias.isEmpty() && !name.isEmpty() && name != _settings.name) {
                alias = name;
                item->setText(0, QString("%1 (CA %2)").arg(alias).arg(ca));
                changed = true;
            }
            if (changed)
                emit configurationChanged();
        }
        return item;
    };
    auto *selected = add(entry.settings.ca, entry.settings.name);
    for (auto [ca, name] : entry.stations.asKeyValueRange())
        add(ca, name);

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
    if (_traffic->rowCount())
        appendLog(_traffic, {now(), {}, {}, {}, {}, change});
}

SessionConnection ConnectionView::snapshot() const
{
    SessionConnection result{_id, _settings, {}, _configuredStations};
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

void ConnectionView::interrogate()
{
    if (!_connection.interrogate(_ca))
        logEvent("General interrogation rejected locally");
}

QString ConnectionView::targetName(quint16 ca) const
{
    return QString("%1 · CA %2").arg(_root->text(0)).arg(ca);
}

void ConnectionView::syncClock()
{
    const auto ca = _ca;
    QDialog dialog(this);
    dialog.setWindowTitle("Clock sync");
    auto *form = new QFormLayout(&dialog);
    auto *target = new QLabel(targetName(ca));
    target->setTextFormat(Qt::PlainText);
    form->addRow("Station", target);
    auto *zone = new QComboBox;
    zone->addItems({"Local computer time", "UTC"});
    form->addRow("Set station clock to", zone);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton("Synchronize", QDialogButtonBox::AcceptRole);
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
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
    CommandDialog dialog(targetName(ca), ioa, doublePoint, this);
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
    _ready = active;
    const auto peer = _settings.endpoint();
    _state = active ? QString("Connected %1   |   %2").arg(peer, _settings.serial ? "Link active" : "STARTDT active")
                    : QString("Transfer inactive   %1").arg(peer);
    logEvent(_state);
    updateIcon();
}

void ConnectionView::logEvent(const QString &message)
{
    appendLog(_events, {now(), message});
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
    _traffic->item(row, 1)->setData(Qt::UserRole, !incoming);
    if (!decoded.type.isEmpty())
        _traffic->item(row, 5)->setToolTip(decoded.summary + "\n" + QString::fromLatin1(frame.toHex(' ')));
}

QTreeWidgetItem *ConnectionView::station(quint16 ca)
{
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
    if (a.cause.test || a.cause.negative || !a.commonAddress || a.commonAddress == 65535)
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
