#include "apptheme.h"
#include "connectionview.h"
#include "mainwindow.h"
#include "pointtable.h"
#include "style/appstyle.h"
#include "style/itemdelegate.h"
#include <QtWidgets>

namespace {
void receive(ConnectionView *view, quint16 ca, quint32 ioa, float value, bool invalid = false)
{
    QIecAsdu data;
    data.commonAddress = ca;
    data.typeId = QIecTypeId::M_ME_NC_1;
    data.cause.code = invalid ? QIecCause::Periodic : QIecCause::Spontaneous;
    QIecQuality quality;
    quality.invalid = invalid;
    data.objects.append({ioa, QIecFloatValue{value, quality}, {}});
    view->findChild<ConnectionController *>()->asduReceived(data);
}

void editSelected(PointTable *table, std::function<void(QDialog *, QPushButton *)> edit)
{
    int count = 0;
    for (const auto &index : table->selectionModel()->selectedRows())
        if (!table->isRowHidden(index.row()))
            ++count;
    QTimer::singleShot(0, [edit, count] {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QAction *action = nullptr;
        if (menu) {
            for (auto *entry : menu->actions()) {
                if (entry->objectName() == "editPoint")
                    action = entry;
                if (entry->text() == "Decimal places")
                    qFatal("Unexpected precision submenu");
            }
        }
        if (!action || !action->isEnabled() || action->text() != "Edit points…")
            qFatal("Missing batch edit action");
        menu->close();
        QTimer::singleShot(0, [edit, count] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || dialog->windowTitle() != QString("Edit points (%1)").arg(count))
                qFatal("Expected batch editor for %d points, got %s", count, dialog ? qPrintable(dialog->windowTitle()) : "none");
            auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
            if (ok->isEnabled())
                qFatal("No fields selected");
            for (const QString id : {"pointUnit", "pointScale", "pointOffset", "pointDecimals", "pointOnText", "pointOffText"}) {
                auto *check = dialog->findChild<QCheckBox *>(id + "Check");
                auto *field = dialog->findChild<QWidget *>(id);
                if (check->isVisible() != field->isVisible())
                    qFatal("Mismatched batch field visibility");
                if (!check->isVisible())
                    continue;
                if (qAbs(check->geometry().center().y() - field->geometry().center().y()) > 1)
                    qFatal("Misaligned batch editor row: %s", qPrintable(id));
            }
            edit(dialog, ok);
        });
        action->trigger();
    });
    table->customContextMenuRequested(table->visualItemRect(table->selectedItems().first()).center());
}

void chooseDecimals(PointTable *table, const QString &checked, const QString &choice)
{
    editSelected(table, [=](QDialog *dialog, QPushButton *ok) {
        auto *box = dialog->findChild<QComboBox *>("pointDecimals");
        if (box->isEnabled() || box->currentText() != checked)
            qFatal("Unexpected precision");
        dialog->findChild<QCheckBox *>("pointDecimalsCheck")->click();
        if (!box->isEnabled() || (checked.isEmpty() && ok->isEnabled()))
            qFatal("Missing precision validation");
        if (choice.isEmpty()) {
            dialog->reject();
            return;
        }
        box->setCurrentText(choice);
        if (!ok->isEnabled())
            qFatal("Cannot apply precision");
        ok->click();
    });
}

void clickHeader(PointTable *table, int column)
{
    auto *header = table->horizontalHeader();
    auto *widget = header->viewport();
    QPointF pos(header->sectionViewportPosition(column) + 10, widget->height() / 2);
    for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent event(type, pos, widget->mapToGlobal(pos), Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }
}

void answerYes()
{
    QTimer::singleShot(0, [] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box || !box->button(QMessageBox::Yes))
            qFatal("Expected confirmation");
        box->button(QMessageBox::Yes)->click();
    });
}

bool csvTest(const QString &path)
{
    PointCsv::Points source, loaded;
    source.insert(12, {"Ток, \"Ввод\"\nЛиния", "M_ME_NC_1", "А", 0.125, -2, 3});
    source.insert(13, {"", "M_SP_NA_1", "", 1, 0, -1, "Стоп, ожидание", "Работа"});
    QString error;
    if (!PointCsv::write(path, source, error) || !PointCsv::read(path, 255, loaded, error)
        || loaded.size() != 2 || loaded[12].name != source[12].name || loaded[12].scale != 0.125
        || loaded[13].offText != source[13].offText || loaded[13].onText != source[13].onText
        || loaded[12].decimals != 3 || loaded[13].decimals != PointDefinition::AutoDecimals
        || loaded[12].unit != "А" || loaded[12].offset != -2 || loaded[12].type != "M_ME_NC_1")
        return false;
    auto parse = [&](QByteArray data) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
            qFatal("Cannot write CSV");
        file.close();
        return PointCsv::read(path, 255, loaded, error);
    };
    return parse("IOA;Name\r\n100;Pressure\r\n")
        && !parse("IOA,Name\n1,A\n1,B\n") && !parse("IOA,Name\n256,A\n")
        && loaded[100].decimals == PointDefinition::AutoDecimals
        && !parse("IOA,Name,Decimals\n1,A,11\n") && !parse("IOA,Name,Decimals\n1,A,1.5\n")
        && !parse("IOA,Name,Scale\n1,A,NaN\n") && !parse("IOA,Name\n1,\"bad")
        && !parse("IOA,Name,Type\n1,A,INVALID\n") && loaded.size() == 1 && loaded[100].name == "Pressure";
}
}

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    app.setStyle(new AppStyle);
    QTemporaryDir dir;
    if (!dir.isValid() || !csvTest(dir.filePath("points.csv")))
        return 1;
    AppTheme theme;
    MainWindow window(theme);
    window.show();
    window.addConnection({});
    app.processEvents();
    auto *view = window.findChild<ConnectionView *>();
    auto *table = view->findChild<PointTable *>();
    auto action = [&](QString name) { return table->findChild<QAction *>(name); };
    auto cell = [&](int row, int column) { return table->item(row, column)->text(); };
    QTimer::singleShot(0, [] {
        auto *dialog = QApplication::activeModalWidget();
        dialog->findChild<QSpinBox *>("pointIoa")->setValue(100);
        dialog->findChild<QLineEdit *>("pointName")->setText("Pressure");
        auto *type = dialog->findChild<QComboBox *>("pointType");
        auto *decimals = dialog->findChild<QSpinBox *>("pointDecimals");
        const int fullHeight = dialog->height();
        for (auto id : {"M_SP_NA_1", "M_DP_NA_1"}) {
            type->setCurrentText(id);
            if (!dialog->findChild<QLineEdit *>("pointOnText")->isVisible()
                || !dialog->findChild<QLineEdit *>("pointOffText")->isVisible())
                qFatal("Missing discrete state labels");
            if (dialog->height() >= fullHeight)
                qFatal("Digital point dialog did not shrink");
            for (auto field : {"pointUnit", "pointScale", "pointOffset", "pointDecimals"})
                if (dialog->findChild<QWidget *>(field)->isVisible())
                    qFatal("Digital point shows %s", field);
        }
        type->setCurrentText("M_ME_NC_1");
        if (dialog->findChild<QLineEdit *>("pointOnText")->isVisible()
            || !decimals->isVisible() || dialog->height() != fullHeight)
            qFatal("Analog point dialog did not restore its size");
        if (!decimals->isEnabled() || decimals->value() != PointDefinition::AutoDecimals)
            qFatal("Expected automatic analog precision");
        auto *scale = dialog->findChild<QLineEdit *>("pointScale");
        auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        scale->setText("0.1");
        scale->insert("a");
        scale->insert(",");
        if (scale->text() != "0.1" || !ok->isEnabled())
            qFatal("Scale accepted an invalid character");
        scale->setText("-1,25e");
        if (ok->isEnabled())
            qFatal("Incomplete exponent accepted");
        scale->insert("-3");
        if (!ok->isEnabled())
            qFatal("Valid scientific notation rejected");
        scale->setText("2.5");
        dialog->findChild<QLineEdit *>("pointOffset")->setText("-1");
        dialog->findChild<QLineEdit *>("pointUnit")->setText("bar");
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    action("addPoint")->trigger();
    if (table->rowCount() != 1 || cell(0, 1) != "Pressure" || cell(0, 2) != "M_ME_NC_1" || cell(0, 4) != "No data")
        return 2;
    auto tip = [table](int column) {
        return table->item(0, column)->data(ItemDelegate::DescriptionRole).toString();
    };
    if (!tip(PointTable::Quality).startsWith("No data") || !tip(PointTable::Cause).isEmpty())
        return 90;
    QIecAsdu group;
    group.commonAddress = 1;
    group.typeId = QIecTypeId::M_ME_NC_1;
    group.cause.code = QIecCause::InterrogatedByGroup16;
    QIecQuality flags;
    flags.invalid = flags.blocked = true;
    group.objects.append({100, QIecFloatValue{4, flags}, {}});
    table->receive(group);
    if (!tip(PointTable::Quality).contains("Invalid —") || !tip(PointTable::Quality).contains("\nBlocked —")
        || !tip(PointTable::Cause).contains("group 16"))
        return 91;
    table->markStale();
    if (!tip(PointTable::Quality).startsWith("Stale"))
        return 92;
    table->changeStation(1, 2);
    if (!tip(PointTable::Quality).startsWith("No data") || !tip(PointTable::Cause).isEmpty())
        return 93;
    table->changeStation(2, 1);
    const auto path = dir.filePath("test.qns");
    if (!window.saveSession(path))
        return 3;
    receive(view, 1, 100, 4);
    const auto changed = cell(0, PointTable::LastChange);
    if (cell(0, 3) != "9 bar" || changed.isEmpty())
        return 4;
    QThread::msleep(5);
    receive(view, 1, 100, 4);
    if (cell(0, PointTable::LastChange) != changed || table->item(0, 3)->background().style() != Qt::NoBrush)
        return 5;
    receive(view, 1, 100, 8);
    if (cell(0, 3) != "19 bar" || cell(0, PointTable::LastChange) == changed
        || table->item(0, 3)->background().style() == Qt::NoBrush)
        return 6;
    receive(view, 1, 2, 9, true);
    receive(view, 2, 100, 55);
    if (window.isWindowModified() || table->rowCount() != 3 || !table->isRowHidden(2))
        return 7;
    clickHeader(table, PointTable::IOA);
    if (cell(0, 0) != "2")
        return 8;
    clickHeader(table, PointTable::Value);
    if (cell(0, 3) != "9" || cell(1, 3) != "19 bar")
        return 9;
    receive(view, 1, 100, 2);
    if (cell(0, 3) != "4 bar" || cell(0, 1) != "Pressure" || cell(2, 3) != "55" || !table->isRowHidden(2))
        return 10;
    auto *quality = view->findChild<QComboBox *>("pointQuality");
    auto *cause = view->findChild<QComboBox *>("pointCause");
    quality->setCurrentText("Invalid");
    if (!table->isRowHidden(0) || table->isRowHidden(1))
        return 11;
    cause->setCurrentText("Spontaneous");
    if (!table->isRowHidden(1))
        return 12;
    quality->setCurrentIndex(0);
    if (table->isRowHidden(0) || !table->isRowHidden(1))
        return 13;
    cause->setCurrentIndex(0);
    table->selectAll();
    action("copyPoints")->trigger();
    if (app.clipboard()->text().split('\n').size() != 2 || !app.clipboard()->text().startsWith("100\tPressure"))
        return 14;
    table->selectRow(0);
    QTimer::singleShot(0, [] {
        auto *dialog = QApplication::activeModalWidget();
        auto *ioa = dialog->findChild<QSpinBox *>("pointIoa");
        auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        ioa->setValue(2);
        if (ok->isEnabled())
            qFatal("Duplicate IOA accepted");
        ioa->setValue(100);
        dialog->findChild<QLineEdit *>("pointScale")->setText("10");
        dialog->findChild<QSpinBox *>("pointDecimals")->setValue(2);
        ok->click();
    });
    if (table->editTriggers().testFlag(QAbstractItemView::DoubleClicked))
        return 26;
    table->selectAll();
    table->cellDoubleClicked(0, PointTable::Name);
    if (!window.isWindowModified() || cell(1, 3) != "19.00 bar")
        return 15;
    table->selectRow(0);
    answerYes();
    action("removePoints")->trigger();
    receive(view, 1, 2, 75);
    if (table->rowCount() != 2 || !window.saveSession(path) || !window.openSession(path))
        return 16;
    view = window.findChild<ConnectionView *>();
    table = view->findChild<PointTable *>();
    receive(view, 1, 2, 20);
    receive(view, 1, 100, 3.03125f);
    if (table->rowCount() != 1 || cell(0, 3) != "29.31 bar"
        || table->item(0, 3)->data(Qt::UserRole).toDouble() != 29.3125 || window.isWindowModified())
        return 17;
    // Export ignores UI filters and never includes another station's points.
    receive(view, 2, 200, 30);
    auto *search = view->findChild<QLineEdit *>("pointSearch");
    search->setText("absent");
    auto chooseFile = [](const QString &file, bool importing, bool recording = false) {
        QTimer::singleShot(0, [file, importing, recording] {
            auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                qFatal("Expected file dialog");
            if (recording) {
                dialog->setOption(QFileDialog::DontConfirmOverwrite);
                QTimer::singleShot(0, [] {
                    auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                    if (!warning || !warning->text().contains("already being recorded"))
                        qFatal("Expected an active log warning");
                    warning->accept();
                });
            }
            dialog->selectFile(file);
            if (importing)
                answerYes();
            static_cast<QDialog *>(dialog)->accept();
        });
    };
    const auto csv = dir.filePath("export.csv");
    chooseFile(csv, false);
    action("exportPoints")->trigger();
    PointCsv::Points exported;
    QString error;
    if (!PointCsv::read(csv, 65535, exported, error) || exported.size() != 1 || exported[100].scale != 10
        || exported[100].decimals != 2)
        return 18;

    QFile active(dir.filePath("recording.csv"), &window);
    active.setObjectName("activeLogFile");
    if (!active.open(QIODevice::WriteOnly))
        return 24;
    chooseFile(active.fileName(), false, true);
    action("exportPoints")->trigger();
    active.close();
    if (QFileInfo(active.fileName()).size() != 0)
        return 25;

    search->clear();
    exported[100].scale = 2;
    exported[100].decimals = 0;
    exported.insert(2, {"Reset", "M_SP_NA_1"});
    if (!PointCsv::write(csv, exported, error))
        return 19;
    chooseFile(csv, true);
    action("importPoints")->trigger();
    if (cell(0, 3) != "5 bar" || table->rowCount() != 3 || !view->snapshot().removedPoints.isEmpty())
        return 20;
    QIecAsdu digital;
    digital.typeId = QIecTypeId::M_SP_NA_1;
    digital.commonAddress = 1;
    digital.cause.code = QIecCause::Spontaneous;
    digital.objects.append({2, QIecSinglePoint{true, {}}, {}});
    view->findChild<ConnectionController *>()->asduReceived(digital);
    view->findChild<QComboBox *>("pointType")->setCurrentText("M_SP_NA_1");
    if (cell(2, 3) != "On" || table->isRowHidden(2) || !table->isRowHidden(0) || !table->isRowHidden(1))
        return 21;
    view->findChild<QComboBox *>("pointType")->setCurrentIndex(0);
    receive(view, 1, 100, 4);
    QEventLoop loop;
    QTimer::singleShot(1800, &loop, &QEventLoop::quit);
    loop.exec();
    if (table->item(0, 3)->background().style() != Qt::NoBrush)
        return 22;
    table->selectRow(0);
    QTimer::singleShot(0, [] {
        auto *dialog = QApplication::activeModalWidget();
        dialog->findChild<QSpinBox *>("pointIoa")->setValue(101);
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    action("editPoint")->trigger();
    receive(view, 1, 100, 55);
    if (table->rowCount() != 3 || cell(2, 0) != "101" || !cell(2, 3).isEmpty()
        || !cell(2, PointTable::LastChange).isEmpty() || cell(2, 4) != "No data")
        return 23;

    table->selectRow(table->findItems("On", Qt::MatchExactly).first()->row());
    QTimer::singleShot(0, [] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto *type = dialog->findChild<QComboBox *>("pointType");
        type->setCurrentIndex(0);
        if (dialog->findChild<QLineEdit *>("pointUnit")->isVisible())
            qFatal("Automatic type must use the received digital type");
        dialog->findChild<QLineEdit *>("pointOffText")->setText("Открыт");
        dialog->findChild<QLineEdit *>("pointOnText")->setText("Закрыт");
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    action("editPoint")->trigger();
    auto *client = view->findChild<ConnectionController *>();
    if (table->findItems("Закрыт", Qt::MatchExactly).size() != 1)
        return 35;
    digital.objects.clear();
    digital.objects.append({2, QIecSinglePoint{false, {}}, {}});
    client->asduReceived(digital);
    if (table->findItems("Открыт", Qt::MatchExactly).size() != 1)
        return 36;

    // A configured analog point without data, a discovered analog point and a digital point.
    receive(view, 1, 150, 1.25f);
    table->selectAll();
    int edits = 0;
    QObject::connect(table, &PointTable::configurationChanged, &app, [&] { ++edits; });
    chooseDecimals(table, {}, {});
    if (edits)
        return 27;
    chooseDecimals(table, {}, "3");
    const auto points = view->snapshot().points;
    auto value = [table](int ioa) {
        for (int row = 0; row < table->rowCount(); ++row)
            if (!table->isRowHidden(row) && table->item(row, PointTable::IOA)->text().toInt() == ioa)
                return table->item(row, PointTable::Value)->text();
        return QString();
    };
    if (edits != 1 || points.value({1, 101}).decimals != 3 || points.value({1, 150}).decimals != 3
        || points.value({1, 2}).decimals != PointDefinition::AutoDecimals || points.contains({2, 200})
        || value(150) != "1.250" || value(2) != "Открыт")
        return 28;
    receive(view, 1, 101, 4);
    if (value(101) != "7.000 bar" || !window.saveSession(path))
        return 29;
    chooseDecimals(table, "3", "3");
    if (edits != 1 || window.isWindowModified())
        return 30;
    chooseDecimals(table, "3", "Auto");
    if (edits != 2 || value(101) != "7 bar" || value(150) != "1.25")
        return 31;
    editSelected(table, [](QDialog *dialog, QPushButton *ok) {
        for (auto id : {"pointUnitCheck", "pointScaleCheck", "pointOffsetCheck"})
            dialog->findChild<QCheckBox *>(id)->click();
        auto *scale = dialog->findChild<QLineEdit *>("pointScale");
        dialog->findChild<QLineEdit *>("pointUnit")->setText("kPa");
        dialog->findChild<QLineEdit *>("pointOffset")->setText("1");
        scale->setText("NaN");
        if (ok->isEnabled())
            qFatal("Invalid scale accepted");
        scale->setText("1,5");
        scale->insert("a");
        if (scale->text() != "1,5")
            qFatal("Batch editor accepted an invalid character");
        if (!ok->isEnabled())
            qFatal("Cannot apply common settings");
        ok->click();
    });
    if (edits != 3 || value(101) != "7 kPa" || value(150) != "2.875 kPa" || value(2) != "Открыт")
        return 34;
    SessionFile::Connections saved;
    if (!SessionFile::read(path, saved, error) || saved.size() != 1)
        return 32;
    const auto binary = saved.first().points.value({1, 2});
    if (binary.onText != "Закрыт" || binary.offText != "Открыт")
        return 37;
    digital.typeId = QIecTypeId::M_DP_NA_1;
    auto checkDouble = [&](QIecDoubleState state, QString expected) {
        digital.objects.clear();
        digital.objects.append({2, QIecDoublePoint{state, {}}, {}});
        client->asduReceived(digital);
        return value(2) == expected;
    };
    if (!checkDouble(QIecDoubleState::Off, "Открыт") || !checkDouble(QIecDoubleState::On, "Закрыт")
        || !checkDouble(QIecDoubleState::Intermediate, "Intermediate")
        || !checkDouble(QIecDoubleState::Indeterminate, "Indeterminate"))
        return 38;
    if (saved.first().points.value({1, 150}).decimals != 3)
        return 33;

    digital.typeId = QIecTypeId::M_SP_NA_1;
    digital.objects.clear();
    digital.objects.append({3, QIecSinglePoint{true, {}}, {}});
    client->asduReceived(digital);
    table->clearSelection();
    for (int row = 0; row < table->rowCount(); ++row) {
        const auto ioa = cell(row, PointTable::IOA).toInt();
        if (ioa == 2 || ioa == 3)
            table->selectionModel()->select(table->model()->index(row, 0),
                                            QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    editSelected(table, [](QDialog *dialog, QPushButton *ok) {
        auto *on = dialog->findChild<QLineEdit *>("pointOnText");
        if (!on->isVisible() || on->placeholderText() != "Mixed" || on->isEnabled()
            || dialog->findChild<QWidget *>("pointUnit")->isVisible())
            qFatal("Incorrect discrete batch fields");
        dialog->findChild<QCheckBox *>("pointOnTextCheck")->click();
        on->setText("Работа");
        ok->click();
    });
    if (value(3) != "Работа" || value(2) != "Indeterminate"
        || !checkDouble(QIecDoubleState::On, "Работа") || !checkDouble(QIecDoubleState::Off, "Открыт"))
        return 39;
    table->selectAll();
    editSelected(table, [](QDialog *dialog, QPushButton *ok) {
        if (dialog->findChild<QLineEdit *>("pointOnText")->text() != "Работа")
            qFatal("Missing common discrete label");
        for (auto id : {"pointOnTextCheck", "pointOffTextCheck", "pointUnitCheck"})
            dialog->findChild<QCheckBox *>(id)->click();
        dialog->findChild<QLineEdit *>("pointOnText")->clear();
        dialog->findChild<QLineEdit *>("pointOffText")->setText("Стоп");
        dialog->findChild<QLineEdit *>("pointUnit")->setText("Pa");
        ok->click();
    });
    const auto updated = view->snapshot().points;
    if (value(3) != "On" || value(2) != "Стоп" || value(101) != "7 Pa"
        || !updated.value({1, 150}).offText.isEmpty() || !updated.value({1, 2}).unit.isEmpty()
        || updated.value({1, 3}).offText != "Стоп" || !updated.value({1, 2}).onText.isEmpty())
        return 40;

    table->selectAll();
    editSelected(table, [](QDialog *dialog, QPushButton *ok) {
        dialog->findChild<QCheckBox *>("pointScaleCheck")->click();
        dialog->findChild<QCheckBox *>("pointOffsetCheck")->click();
        dialog->findChild<QLineEdit *>("pointScale")->setText("0,1");
        dialog->findChild<QLineEdit *>("pointOffset")->setText("-0.2");
        ok->click();
    });
    auto checkFormat = [](QDialog *dialog, QPushButton *) {
        if (dialog->findChild<QLineEdit *>("pointScale")->text() != "0.1"
            || dialog->findChild<QLineEdit *>("pointOffset")->text() != "-0.2")
            qFatal("Unexpected scale or offset formatting");
        dialog->reject();
    };
    editSelected(table, checkFormat);
    const auto matches = table->findItems("0.2 Pa", Qt::MatchExactly);
    if (matches.size() != 1)
        return 41;
    table->selectRow(matches.first()->row());
    QTimer::singleShot(0, [checkFormat] {
        checkFormat(qobject_cast<QDialog *>(QApplication::activeModalWidget()), nullptr);
    });
    action("editPoint")->trigger();
    return 0;
}
