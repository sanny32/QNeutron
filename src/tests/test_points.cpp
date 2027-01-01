#include "apptheme.h"
#include "connectionview.h"
#include "mainwindow.h"
#include "pointtable.h"
#include "style/appstyle.h"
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
    source.insert(12, {"Ток, \"Ввод\"\nЛиния", "M_ME_NC_1", "А", 0.125, -2});
    source.insert(13, {"", "", "", 1, 0});
    QString error;
    if (!PointCsv::write(path, source, error) || !PointCsv::read(path, 255, loaded, error)
        || loaded.size() != 2 || loaded[12].name != source[12].name || loaded[12].scale != 0.125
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
        dialog->findChild<QComboBox *>("pointType")->setCurrentText("M_ME_NC_1");
        dialog->findChild<QLineEdit *>("pointScale")->setText("2.5");
        dialog->findChild<QLineEdit *>("pointOffset")->setText("-1");
        dialog->findChild<QLineEdit *>("pointUnit")->setText("bar");
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    action("addPoint")->trigger();
    if (table->rowCount() != 1 || cell(0, 1) != "Pressure" || cell(0, 2) != "M_ME_NC_1" || cell(0, 4) != "No data")
        return 2;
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
        ok->click();
    });
    action("editPoint")->trigger();
    if (!window.isWindowModified() || cell(1, 3) != "19 bar")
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
    receive(view, 1, 100, 3);
    if (table->rowCount() != 1 || cell(0, 3) != "29 bar" || window.isWindowModified())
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
    if (!PointCsv::read(csv, 65535, exported, error) || exported.size() != 1 || exported[100].scale != 10)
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
    return 0;
}
