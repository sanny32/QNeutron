#include "pointtable.h"
#include "appicons.h"
#include "dialogs/dialoglayout.h"
#include "dialogs/decimalvalidator.h"
#include "dialogs/csvfiledialog.h"
#include "style/appstyle.h"
#include "style/itemdelegate.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace {
QString typeDescription(const QString &type)
{
    static const QHash<QString, QString> descriptions = {
        {"M_SP", "Single point: off or on"},
        {"M_DP", "Double point: intermediate, off, on or indeterminate"},
        {"M_ST", "Step position: −64 to 63 with a movement flag"},
        {"M_BO", "Bit string: 32 individual bits"},
        {"M_IT", "Integrated total: accumulated 32-bit counter value"},
        {"M_PS", "16 single points with change flags"},
        {"M_ME_NA", "Normalized measurement: −1 to just below 1"},
        {"M_ME_NB", "Scaled measurement: signed 16-bit integer"},
        {"M_ME_NC", "Measurement: 32-bit floating-point number"},
        {"M_ME_ND", "Normalized measurement without quality flags"},
        {"M_EP_NA", "Protection equipment event"},
        {"M_EP_NB", "Protection equipment start events"},
        {"M_EP_NC", "Protection equipment output circuit events"}
    };
    if (type.size() != 9)
        return {};
    const auto family = type.left(4);
    const bool multipleFormats = family == "M_ME" || family == "M_EP";
    const bool timed = type.at(5) == 'T';
    const bool full = timed && type.at(6) >= (multipleFormats ? 'D' : 'B');
    QString key = family;
    if (multipleFormats) {
        // TA/TB/TC and TD/TE/TF encode the same three formats with different timestamps.
        const auto format = QChar(type.at(6).unicode() - (full ? 3 : 0));
        key += "_N" + QString(format);
    }
    const auto description = descriptions.value(key);
    if (description.isEmpty())
        return {};
    const auto time = !timed ? "No timestamp" : full ? "Full date and time (CP56Time2a)"
                                                    : "Minutes, seconds and milliseconds (CP24Time2a)";
    return type + " — " + description + "\n" + time;
}

void setQuality(QTableWidgetItem *cell, const QString &status)
{
    if (cell->text() == status)
        return;

    static const QHash<QString, QString> descriptions = {
        {"No data", "No value has been received for this point yet."},
        {"Stale", "Data transfer stopped. The last received value may be out of date."},
        {"Good", "The station reported no quality issues."},
        {"Invalid", "The station marked this value as unreliable."},
        {"Not topical", "The station could not update this value in time."},
        {"Substituted", "A replacement value was used instead of the original reading."},
        {"Blocked", "The station has blocked updates to this point."},
        {"Overflow", "The measurement is outside the range this format can represent."}
    };
    QStringList lines;
    for (const auto &flag : status.split(", "))
        lines << flag + " — " + descriptions.value(flag);
    cell->setText(status);
    cell->setData(ItemDelegate::DescriptionRole, lines.join('\n'));
}

QString causeDescription(QIecCause cause)
{
    using C = QIecCause;
    if (cause >= C::InterrogatedByGroup1 && cause <= C::InterrogatedByGroup16)
        return QString("The station sent this value in response to an interrogation of group %1.")
            .arg(cause - C::InterrogatedByGroup1 + 1);
    if (cause >= C::CounterGroup1 && cause <= C::CounterGroup4)
        return QString("The station returned this reading for counter group %1.")
            .arg(cause - C::CounterGroup1 + 1);

    switch (cause) {
    case C::Periodic: return "The station sends this value at regular intervals.";
    case C::BackgroundScan: return "The station sent this value as part of a background scan.";
    case C::Spontaneous: return "The station reported an event or change without waiting for a request.";
    case C::Initialized: return "The station has finished initializing.";
    case C::Request: return "The station replied to a request to read this point.";
    case C::Activation: return "A request was sent to start an operation.";
    case C::ActivationConfirmation: return "The station acknowledged the request to start an operation.";
    case C::Deactivation: return "A request was sent to cancel an operation.";
    case C::DeactivationConfirmation: return "The station acknowledged the cancellation request.";
    case C::ActivationTermination: return "The station reported that the operation ended.";
    case C::ReturnRemote: return "The station reported a change caused by a remote command.";
    case C::ReturnLocal: return "The station reported a change caused by local control.";
    case C::FileTransfer: return "This message is part of a file transfer.";
    case C::InterrogatedByStation: return "The station sent this value in response to a general interrogation.";
    case C::CounterGeneral: return "The station replied to a request for all counters.";
    case C::UnknownTypeId: return "The station did not recognize the message type.";
    case C::UnknownCause: return "The station did not recognize the cause of transmission.";
    case C::UnknownCommonAddress: return "The station did not recognize the common address (CA).";
    case C::UnknownInformationObjectAddress: return "The station did not recognize the point address (IOA).";
    default: return "QNeutron does not recognize this cause of transmission.";
    }
}

class ValueItem : public QTableWidgetItem
{
public:
    bool operator<(const QTableWidgetItem &other) const override
    {
        const auto lhs = data(Qt::UserRole);
        const auto rhs = other.data(Qt::UserRole);
        if (lhs.isValid() != rhs.isValid())
            return lhs.isValid();
        return lhs.isValid() ? lhs.toDouble() < rhs.toDouble() : text() < other.text();
    }
};
}

PointTable::PointTable(QHBoxLayout *filters) : QTableWidget(0, 8)
{
    setObjectName("points");
    setHorizontalHeaderLabels({"IOA", "Name", "Type", "Value", "Quality", "COT", "Timestamp", "Last change"});
    setColumnWidth(IOA, 78);
    setColumnWidth(Name, 180);
    setColumnWidth(Type, 125);
    setColumnWidth(Value, 115);
    setColumnWidth(Quality, 110);
    setColumnWidth(Cause, 135);
    setColumnWidth(Timestamp, 170);
    setColumnWidth(LastChange, 172);
    _search = new QLineEdit;
    _search->setObjectName("pointSearch");
    _search->setPlaceholderText("Search points (name, IOA)…");
    _search->setClearButtonEnabled(true);
    _search->addAction(AppIcons::icon("search"), QLineEdit::LeadingPosition);
    filters->addWidget(_search, 2);
    auto combo = [this, filters](QString name, QString title) {
        auto *box = new QComboBox;
        box->setObjectName(name);
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setMinimumContentsLength(8);
        box->setMaximumWidth(190);
        box->addItem(title);
        filters->addWidget(box, 1);
        connect(box, &QComboBox::currentIndexChanged, this, &PointTable::filter);
        return box;
    };
    _types = combo("pointType", "All types");
    _qualities = combo("pointQuality", "All qualities");
    _causes = combo("pointCause", "All COTs");
    connect(_search, &QLineEdit::textChanged, this, &PointTable::filter);
    auto *header = horizontalHeader();
    header->setSectionsClickable(true);
    header->setSortIndicator(-1, Qt::AscendingOrder);
    connect(header, &QHeaderView::sectionClicked, this, [this, header](int) {
        header->setSortIndicatorShown(true);
        sortRows();
    });
    connect(this, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *cell) {
        if (cell->column() != Name)
            return;
        auto &state = _states[address(cell->row())];
        state.definition.name = cell->text();
        state.configured = true;
        filterRow(cell->row());
        if (horizontalHeader()->sortIndicatorSection() == Name)
            sortRows();
        emit configurationChanged();
    });
    _fade.setInterval(100);
    connect(&_fade, &QTimer::timeout, this, [this] {
        for (auto it = _flashes.begin(); it != _flashes.end();) {
            if (!it.value().hasExpired()) {
                ++it;
                continue;
            }
            item(_states[it.key()].row(), Value)->setBackground({});
            it = _flashes.erase(it);
        }
        if (_flashes.isEmpty())
            _fade.stop();
    });
    setupActions();
}

PointAddress PointTable::address(int row) const
{
    auto *cell = item(row, IOA);
    return {cell->data(Qt::UserRole).value<quint16>(), cell->text().toUInt()};
}

PointTable::State &PointTable::ensurePoint(PointAddress key)
{
    auto &state = _states[key];
    if (state.anchor)
        return state;
    const QSignalBlocker blocker(this);
    const int row = rowCount();
    insertRow(row);
    for (int col = 0; col < columnCount(); ++col) {
        auto *cell = col == Value ? new ValueItem : new QTableWidgetItem;
        if (col != Name)
            cell->setFlags(cell->flags() & ~Qt::ItemIsEditable);
        setItem(row, col, cell);
    }
    state.anchor = item(row, IOA);
    state.anchor->setData(Qt::DisplayRole, key.second);
    state.anchor->setData(Qt::UserRole, key.first);
    setQuality(item(row, Quality), "No data");
    return state;
}

void PointTable::display(State &state)
{
    const QSignalBlocker blocker(this);
    const int row = state.row();
    const auto &def = state.definition;
    auto *name = item(row, Name);
    if (name->text() != def.name)
        name->setText(def.name);
    auto *type = item(row, Type);
    if (type->text() != state.effectiveType()) {
        type->setText(state.effectiveType());
        type->setData(ItemDelegate::DescriptionRole, typeDescription(state.effectiveType()));
    }
    QString text = state.reading.value;
    QVariant numeric;
    if (state.reading.discrete) {
        if (*state.reading.discrete == QIecDoubleState::Off && !def.offText.isEmpty())
            text = def.offText;
        else if (*state.reading.discrete == QIecDoubleState::On && !def.onText.isEmpty())
            text = def.onText;
    } else if (state.reading.analog) {
        const double value = *state.reading.analog * def.scale + def.offset;
        if (std::isfinite(value))
            numeric = value;
        text = def.decimals == PointDefinition::AutoDecimals
            ? QString::number(value, 'g', 10) : QString::number(value, 'f', def.decimals);
    } else {
        bool ok;
        const double value = text.toDouble(&ok);
        if (ok && std::isfinite(value))
            numeric = value;
    }
    if (!state.reading.discrete && !text.isEmpty() && !def.unit.isEmpty())
        text += " " + def.unit;
    item(row, Value)->setData(Qt::UserRole, numeric);
    item(row, Value)->setText(text);
}

void PointTable::erase(PointAddress key)
{
    _flashes.remove(key);
    const auto state = _states.take(key);
    if (state.anchor)
        removeRow(state.row());
}

void PointTable::resetPoints()
{
    _fade.stop();
    _flashes.clear();
    _states.clear();
    _removed.clear();
    setRowCount(0);
    _search->clear();
    refresh();
}

void PointTable::selectStation(quint16 ca, quint32 maxIoa)
{
    _ca = ca;
    _maxIoa = maxIoa;
    clearSelection();
    refresh();
}

void PointTable::changeStation(quint16 from, quint16 to)
{
    clearSelection();
    const auto removed = _removed;
    for (const auto &key : removed) {
        if (key.first == from) {
            _removed.remove(key);
            if (to)
                _removed.insert({to, key.second});
        }
    }
    const auto keys = _states.keys();
    for (const auto &key : keys) {
        if (key.first != from)
            continue;
        if (!to || !_states.value(key).configured) {
            erase(key);
            continue;
        }
        // Keep the row in place but never carry readings across addresses.
        _flashes.remove(key);
        auto state = _states.take(key);
        state.anchor->setData(Qt::UserRole, to);
        state.wireType.clear();
        state.reading = {};
        const int row = state.row();
        item(row, Value)->setBackground({});
        setQuality(item(row, Quality), "No data");
        item(row, Quality)->setIcon({});
        item(row, Cause)->setText({});
        item(row, Cause)->setData(ItemDelegate::DescriptionRole, {});
        item(row, Timestamp)->setText({});
        item(row, LastChange)->setText({});
        display(state);
        _states.insert({to, key.second}, state);
    }
    refresh();
}

void PointTable::merge(const SessionConnection &entry)
{
    for (const auto &key : entry.removedPoints)
        if (!_states.contains(key))
            _removed.insert(key);
    for (auto [key, def] : entry.points.asKeyValueRange()) {
        auto &state = ensurePoint(key);
        if (state.configured)
            continue;
        _removed.remove(key);
        state.definition = def;
        state.configured = true;
        display(state);
    }
    refresh();
}

void PointTable::save(SessionConnection &entry) const
{
    for (auto [key, state] : _states.asKeyValueRange())
        if (state.configured)
            entry.points.insert(key, state.definition);
    entry.removedPoints = _removed;
}

void PointTable::receive(const QIecAsdu &asdu)
{
    const QString type = QIec::toString(asdu.type());
    const QString cause = QIec::toString(asdu.cause.value());
    const auto causeTip = QString("%1 (COT %2)\n%3").arg(cause).arg(asdu.cause.code)
                              .arg(causeDescription(asdu.cause.value()));
    const int initialRows = rowCount();
    bool received = false;
    for (const auto &object : asdu.objects) {
        const PointAddress key{asdu.commonAddress, object.address};
        if (_removed.contains(key) || object.address > _maxIoa)
            continue;
        const auto sample = reading(object);
        if (sample.value.isEmpty())
            continue;
        if (!received) {
            emit pointReceived(asdu.commonAddress);
            received = true;
        }
        auto &state = ensurePoint(key);
        const int row = state.row();
        const bool first = state.wireType.isEmpty();
        const bool changed = state.reading.analog != sample.analog || state.reading.value != sample.value;
        state.wireType = type;
        state.reading = sample;
        display(state);
        const auto kind = sample.status == "Good" ? StatusKind::Good : StatusKind::Warning;
        setQuality(item(row, Quality), sample.status);
        item(row, Quality)->setIcon(AppIcons::statusDot(kind));
        item(row, Cause)->setText(cause);
        item(row, Cause)->setData(ItemDelegate::DescriptionRole, causeTip);
        item(row, Timestamp)->setText(timeTag(object));
        if (first || changed)
            item(row, LastChange)->setText(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz"));
        if (!first && changed) {
            item(row, Value)->setBackground(QColor(246, 180, 34, 86));
            _flashes.insert(key, QDeadlineTimer(1500));
            if (!_fade.isActive())
                _fade.start();
        }
        if (key.first == _ca) {
            for (auto [box, text] : {qMakePair(_types, type), qMakePair(_qualities, sample.status), qMakePair(_causes, cause)})
                if (box->findText(text) < 0)
                    box->addItem(text);
        }
        filterRow(row);
    }
    const int sorted = horizontalHeader()->sortIndicatorSection();
    if (received && sorted >= 0 && (initialRows != rowCount() || sorted > Name))
        sortRows();
}

void PointTable::markStale()
{
    for (int row = 0; row < rowCount(); ++row) {
        if (item(row, Timestamp)->text().isEmpty())
            continue;
        setQuality(item(row, Quality), "Stale");
        item(row, Quality)->setIcon(AppIcons::statusDot(StatusKind::Inactive));
    }
    refresh();
}

void PointTable::refresh()
{
    auto rebuild = [this](QComboBox *box, int column) {
        const QSignalBlocker block(box);
        const auto current = box->currentText();
        const auto title = box->itemText(0);
        box->clear();
        box->addItem(title);
        for (int row = 0; row < rowCount(); ++row) {
            const auto text = item(row, column)->text();
            if (address(row).first == _ca && !text.isEmpty() && box->findText(text) < 0)
                box->addItem(text);
        }
        box->setCurrentText(current);
    };
    rebuild(_types, Type);
    rebuild(_qualities, Quality);
    rebuild(_causes, Cause);
    sortRows();
}

void PointTable::sortRows()
{
    auto *header = horizontalHeader();
    if (header->sortIndicatorSection() >= 0)
        sortItems(header->sortIndicatorSection(), header->sortIndicatorOrder());
    filter();
}

void PointTable::filter()
{
    for (int row = 0; row < rowCount(); ++row)
        filterRow(row);
}

void PointTable::filterRow(int row)
{
    const auto query = _search->text();
    const bool matches = item(row, IOA)->text().contains(query)
        || item(row, Name)->text().contains(query, Qt::CaseInsensitive);
    setRowHidden(row, address(row).first != _ca || !matches
        || (_types->currentIndex() > 0 && item(row, Type)->text() != _types->currentText())
        || (_qualities->currentIndex() > 0 && item(row, Quality)->text() != _qualities->currentText())
        || (_causes->currentIndex() > 0 && item(row, Cause)->text() != _causes->currentText()));
}

QList<PointAddress> PointTable::selection() const
{
    auto indexes = selectionModel()->selectedRows();
    std::sort(indexes.begin(), indexes.end());
    QList<PointAddress> result;
    for (const auto &index : indexes)
        if (!isRowHidden(index.row()) && address(index.row()).first == _ca)
            result.append(address(index.row()));
    return result;
}

void PointTable::setRequestEnabled(bool enabled)
{
    _canRequest = enabled;
}

void PointTable::setupActions()
{
    auto add = [this](QString text, QString name, auto slot) {
        auto *action = addAction(text, this, slot);
        action->setObjectName(name);
        return action;
    };
    auto *create = add("Add point…", "addPoint", [this] { editPoint(true); });
    auto *edit = add("Edit point…", "editPoint", [this] { editPoint(false); });
    auto *remove = add("Remove points…", "removePoints", &PointTable::removePoints);
    auto *copy = add("Copy rows", "copyPoints", &PointTable::copyRows);
    copy->setShortcut(QKeySequence::Copy);
    copy->setShortcutContext(Qt::WidgetShortcut);
    _read = add("Read point…", "readSelectedPoint", &PointTable::readRequested);
    _command = add("Send command…", "commandSelectedPoint", &PointTable::commandRequested);
    auto *load = add("Import CSV…", "importPoints", &PointTable::importCsv);
    auto *save = add("Export CSV…", "exportPoints", &PointTable::exportCsv);
    connect(this, &QTableWidget::cellDoubleClicked, this, [this](int row, int column) {
        setCurrentCell(row, column, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        editPoint(false);
    });
    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QTableWidget::customContextMenuRequested, this, [=](QPoint pos) {
        const auto index = indexAt(pos);
        if (index.isValid() && !selectionModel()->isSelected(index))
            setCurrentIndex(index);
        const auto selected = selection();
        if (selected.size() == 1)
            selectionModel()->setCurrentIndex(model()->index(_states[selected.first()].row(), IOA), QItemSelectionModel::NoUpdate);
        QMenu menu(this);
        if (_ca) {
            menu.addAction(create);
            menu.addAction(edit);
            edit->setText(selected.size() > 1 ? "Edit points…" : "Edit point…");
            edit->setEnabled(selected.size() == 1 || std::any_of(selected.cbegin(), selected.cend(),
                [this](const PointAddress &key) {
                    const auto &state = _states[key];
                    return state.isAnalog() || state.isBinary();
                }));
            remove->setText(selected.size() == 1 ? "Remove point…" : "Remove points…");
            menu.addAction(remove);
            remove->setEnabled(!selected.isEmpty());
            menu.addSeparator();
            menu.addActions({_read, _command});
            _read->setEnabled(_canRequest && selected.size() == 1 && selected.first().second != 0);
            _command->setEnabled(_read->isEnabled());
            menu.addSeparator();
            if (!selected.isEmpty())
                menu.addAction(copy);
            menu.addActions({load, save});
            menu.exec(viewport()->mapToGlobal(pos));
        }
    });
}

void PointTable::editPoints(const QList<PointAddress> &selected)
{
    QList<PointAddress> analog, binary;
    for (const auto &key : selected) {
        const auto &state = _states[key];
        if (state.isAnalog())
            analog.append(key);
        else if (state.isBinary())
            binary.append(key);
    }
    if (analog.isEmpty() && binary.isEmpty())
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(QString("Edit points (%1)").arg(analog.size() + binary.size()));
    dialog.setMinimumWidth(360);
    auto *form = new QGridLayout;
    form->setColumnStretch(1, 1);
    auto common = [&](const QList<PointAddress> &keys, auto member) {
        auto first = _states.constFind(keys.first())->definition.*member;
        for (const auto &key : keys) {
            if (_states.constFind(key)->definition.*member != first)
                return std::optional<decltype(first)>{};
        }
        return std::optional<decltype(first)>{first};
    };
    auto field = [form, row = 0](QString label, QString id, QWidget *editor, bool visible) mutable {
        auto *check = new QCheckBox(label);
        check->setObjectName(id + "Check");
        editor->setObjectName(id);
        editor->setEnabled(false);
        connect(check, &QCheckBox::toggled, editor, &QWidget::setEnabled);
        form->addWidget(check, row, 0, Qt::AlignLeft | Qt::AlignVCenter);
        form->addWidget(editor, row, 1, Qt::AlignVCenter);
        if (!visible) {
            check->hide();
            editor->hide();
        }
        ++row;
        return check;
    };
    auto *unit = new QLineEdit;
    auto *scale = new QLineEdit;
    auto *offset = new QLineEdit;
    scale->setValidator(new DecimalValidator(scale));
    offset->setValidator(new DecimalValidator(offset));
    auto *decimals = new QComboBox;
    auto *offText = new QLineEdit;
    auto *onText = new QLineEdit;
    auto *setUnit = field("Unit", "pointUnit", unit, !analog.isEmpty());
    auto *setScale = field("Scale", "pointScale", scale, !analog.isEmpty());
    auto *setOffset = field("Offset", "pointOffset", offset, !analog.isEmpty());
    auto *setDecimals = field("Decimal places", "pointDecimals", decimals, !analog.isEmpty());
    auto *setOff = field("Off text", "pointOffText", offText, !binary.isEmpty());
    auto *setOn = field("On text", "pointOnText", onText, !binary.isEmpty());
    auto initText = [](QLineEdit *input, const std::optional<QString> &value, QString fallback = {}) {
        input->setText(value.value_or(QString()));
        input->setPlaceholderText(value ? fallback : QString("Mixed"));
    };
    if (!analog.isEmpty()) {
        initText(unit, common(analog, &PointDefinition::unit));
        auto initNumber = [](QLineEdit *input, std::optional<double> value) {
            if (value)
                input->setText(QString::number(*value, 'g', QLocale::FloatingPointShortest));
            else
                input->setPlaceholderText("Mixed");
        };
        initNumber(scale, common(analog, &PointDefinition::scale));
        initNumber(offset, common(analog, &PointDefinition::offset));
        decimals->addItem("Auto", PointDefinition::AutoDecimals);
        for (int n = 0; n <= PointDefinition::MaxDecimals; ++n)
            decimals->addItem(QString::number(n), n);
        decimals->setPlaceholderText("Mixed");
        const auto precision = common(analog, &PointDefinition::decimals);
        decimals->setCurrentIndex(precision ? decimals->findData(*precision) : -1);
    }
    if (!binary.isEmpty()) {
        initText(offText, common(binary, &PointDefinition::offText), "Off");
        initText(onText, common(binary, &PointDefinition::onText), "On");
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setProperty(AppStyle::accentProperty, "primary");
    DialogLayout::setup(&dialog, form, buttons);
    const QList<QCheckBox *> checks{setUnit, setScale, setOffset, setDecimals, setOff, setOn};
    auto validate = [=] {
        const bool any = std::any_of(checks.cbegin(), checks.cend(), [](auto *check) { return check->isChecked(); });
        ok->setEnabled(any && (!setScale->isChecked() || scale->hasAcceptableInput())
                       && (!setOffset->isChecked() || offset->hasAcceptableInput())
                       && (!setDecimals->isChecked() || decimals->currentIndex() >= 0));
    };
    for (auto *check : checks)
        connect(check, &QCheckBox::toggled, &dialog, validate);
    connect(scale, &QLineEdit::textChanged, &dialog, validate);
    connect(offset, &QLineEdit::textChanged, &dialog, validate);
    connect(decimals, &QComboBox::currentIndexChanged, &dialog, validate);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    validate();
    if (dialog.exec() != QDialog::Accepted)
        return;

    PointDefinition changes;
    changes.scale = scale->text().replace(',', '.').toDouble();
    changes.offset = offset->text().replace(',', '.').toDouble();
    changes.unit = unit->text().trimmed();
    changes.decimals = decimals->currentData().toInt();
    changes.offText = offText->text().trimmed();
    changes.onText = onText->text().trimmed();
    bool changed = false;
    for (const auto &key : analog + binary) {
        auto it = _states.find(key);
        if (it == _states.end())
            continue;
        bool modified = false;
        auto apply = [&](QCheckBox *check, auto member) {
            if (check->isChecked() && it->definition.*member != changes.*member) {
                it->definition.*member = changes.*member;
                modified = true;
            }
        };
        if (it->isAnalog()) {
            apply(setUnit, &PointDefinition::unit);
            apply(setScale, &PointDefinition::scale);
            apply(setOffset, &PointDefinition::offset);
            apply(setDecimals, &PointDefinition::decimals);
        } else if (it->isBinary()) {
            apply(setOff, &PointDefinition::offText);
            apply(setOn, &PointDefinition::onText);
        }
        if (modified) {
            it->configured = true;
            display(*it);
            changed = true;
        }
    }
    if (changed) {
        sortRows();
        emit configurationChanged();
    }
}

void PointTable::editPoint(bool create)
{
    const auto selected = selection();
    if (!_ca || (!create && selected.isEmpty()))
        return;
    if (!create && selected.size() > 1) {
        editPoints(selected);
        return;
    }
    const auto ca = _ca;
    const auto old = create ? PointAddress{} : selected.first();
    const auto original = _states.value(old).definition;
    QDialog dialog(this);
    dialog.setWindowTitle(create ? "Add point" : "Edit point");
    dialog.setMinimumWidth(360);
    auto *form = new QFormLayout;
    auto *ioa = new QSpinBox;
    ioa->setObjectName("pointIoa");
    ioa->setRange(0, _maxIoa);
    quint32 next = 1;
    while (create && next < _maxIoa && _states.contains({ca, next}))
        ++next;
    ioa->setValue(create ? next : old.second);
    form->addRow("IOA", ioa);
    auto *name = new QLineEdit(original.name);
    name->setObjectName("pointName");
    form->addRow("Name", name);
    auto *type = new QComboBox;
    type->setObjectName("pointType");
    type->addItem("Automatic");
    type->addItems(PointDefinition::types());
    if (!original.type.isEmpty())
        type->setCurrentText(original.type);
    form->addRow("Type", type);
    auto *offText = new QLineEdit(original.offText);
    offText->setObjectName("pointOffText");
    offText->setPlaceholderText("Off");
    form->addRow("Off text", offText);
    auto *onText = new QLineEdit(original.onText);
    onText->setObjectName("pointOnText");
    onText->setPlaceholderText("On");
    form->addRow("On text", onText);
    auto *unit = new QLineEdit(original.unit);
    unit->setObjectName("pointUnit");
    form->addRow("Unit", unit);
    auto decimal = [form](QString label, QString id, double value) {
        auto *input = new QLineEdit(QString::number(value, 'g', QLocale::FloatingPointShortest));
        input->setValidator(new DecimalValidator(input));
        input->setObjectName(id);
        form->addRow(label, input);
        return input;
    };
    auto *scale = decimal("Scale", "pointScale", original.scale);
    auto *offset = decimal("Offset", "pointOffset", original.offset);
    auto *decimals = new QSpinBox;
    decimals->setObjectName("pointDecimals");
    decimals->setRange(PointDefinition::AutoDecimals, PointDefinition::MaxDecimals);
    decimals->setSpecialValueText("Auto");
    decimals->setValue(original.decimals);
    form->addRow("Decimal places", decimals);
    const auto wireType = _states.value(old).wireType;
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setProperty(AppStyle::accentProperty, "primary");
    DialogLayout::setup(&dialog, form, buttons);
    auto validate = [=] {
        const PointAddress key{ca, ioa->value()};
        const bool available = key == old || !_states.contains(key);
        const bool validNumbers = scale->isHidden() || (scale->hasAcceptableInput() && offset->hasAcceptableInput());
        buttons->button(QDialogButtonBox::Ok)->setEnabled(available && validNumbers);
    };
    auto updateFields = [=, &dialog] {
        const auto effectiveType = type->currentIndex() ? type->currentText() : wireType;
        const bool binary = PointDefinition::isBinaryType(effectiveType);
        const bool discrete = binary || effectiveType.startsWith("M_PS_");
        form->setRowVisible(offText, binary);
        form->setRowVisible(onText, binary);
        form->setRowVisible(unit, !discrete);
        form->setRowVisible(scale, !discrete);
        form->setRowVisible(offset, !discrete);
        form->setRowVisible(decimals, !discrete);
        decimals->setEnabled(effectiveType.isEmpty() || effectiveType.startsWith("M_ME_"));
        validate();
        form->activate();
        dialog.layout()->invalidate();
        dialog.adjustSize();
    };
    connect(type, &QComboBox::currentIndexChanged, &dialog, updateFields);
    connect(ioa, &QSpinBox::valueChanged, &dialog, validate);
    connect(scale, &QLineEdit::textChanged, &dialog, validate);
    connect(offset, &QLineEdit::textChanged, &dialog, validate);
    connect(model(), &QAbstractItemModel::rowsInserted, &dialog, validate, Qt::QueuedConnection);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    updateFields();
    if (dialog.exec() != QDialog::Accepted)
        return;
    const PointAddress key{ca, ioa->value()};
    if (key != old && _states.contains(key))
        return;
    PointDefinition definition;
    definition.scale = scale->isHidden() ? original.scale : scale->text().replace(',', '.').toDouble();
    definition.offset = offset->isHidden() ? original.offset : offset->text().replace(',', '.').toDouble();
    definition.name = name->text().trimmed();
    definition.offText = offText->isHidden() ? original.offText : offText->text().trimmed();
    definition.onText = onText->isHidden() ? original.onText : onText->text().trimmed();
    definition.unit = unit->isHidden() ? original.unit : unit->text().trimmed();
    definition.decimals = decimals->isHidden() ? original.decimals : decimals->value();
    if (type->currentIndex())
        definition.type = type->currentText();
    if (!create && key != old) {
        erase(old);
        _removed.insert(old);
    }
    _removed.remove(key);
    auto &state = ensurePoint(key);
    state.configured = true;
    state.definition = definition;
    display(state);
    refresh();
    if (!isRowHidden(state.row()))
        selectRow(state.row());
    emit configurationChanged();
}

void PointTable::removePoints()
{
    const auto keys = selection();
    if (keys.isEmpty())
        return;
    const auto text = (keys.size() == 1
        ? QString("Remove IOA %1 from CA %2?").arg(keys.first().second).arg(_ca)
        : QString("Remove %1 selected points from CA %2?").arg(keys.size()).arg(_ca))
        + "\nIncoming updates will be ignored until the points are added or imported again.";
    if (QMessageBox::question(this, "Remove points", text, QMessageBox::Yes | QMessageBox::Cancel,
                              QMessageBox::Cancel) != QMessageBox::Yes)
        return;
    for (auto it = keys.crbegin(); it != keys.crend(); ++it) {
        erase(*it);
        _removed.insert(*it);
    }
    refresh();
    emit configurationChanged();
}

void PointTable::copyRows()
{
    QStringList lines;
    for (const auto &key : selection()) {
        const int row = _states.value(key).row();
        QStringList fields;
        for (int col = 0; col < columnCount(); ++col)
            fields.append(item(row, col)->text());
        lines.append(fields.join('\t'));
    }
    if (!lines.isEmpty())
        QApplication::clipboard()->setText(lines.join('\n'));
}

void PointTable::importCsv()
{
    if (!_ca)
        return;
    const auto path = QFileDialog::getOpenFileName(this, "Import points", {}, "CSV files (*.csv)");
    if (path.isEmpty())
        return;
    PointCsv::Points points;
    QString error;
    if (!PointCsv::read(path, _maxIoa, points, error)) {
        QMessageBox::warning(this, "Import points", error);
        return;
    }
    const auto question = QString("Import %1 points into CA %2?\nMatching IOAs will have their settings replaced.")
                              .arg(points.size()).arg(_ca);
    if (QMessageBox::question(this, "Import points", question, QMessageBox::Yes | QMessageBox::Cancel,
                              QMessageBox::Cancel) != QMessageBox::Yes)
        return;
    for (auto [ioa, def] : points.asKeyValueRange()) {
        const PointAddress key{_ca, ioa};
        _removed.remove(key);
        auto &state = ensurePoint(key);
        state.definition = def;
        state.configured = true;
        display(state);
    }
    refresh();
    emit configurationChanged();
    emit message(QString("Imported %1 points · CA %2").arg(points.size()).arg(_ca));
}

void PointTable::exportCsv()
{
    PointCsv::Points points;
    for (auto [key, state] : _states.asKeyValueRange()) {
        if (key.first != _ca)
            continue;
        auto def = state.definition;
        if (def.type.isEmpty())
            def.type = state.wireType;
        points.insert(key.second, def);
    }
    if (points.isEmpty()) {
        emit message("No points to export");
        return;
    }
    const auto path = chooseCsvPath(this, "Export points", QString("points_CA%1.csv").arg(_ca));
    if (path.isEmpty())
        return;
    QString error;
    if (!PointCsv::write(path, points, error))
        QMessageBox::warning(this, "Export points", error);
}
