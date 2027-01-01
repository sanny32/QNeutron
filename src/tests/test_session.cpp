#include "appicons.h"
#include "mainwindow.h"
#include "connectionview.h"
#include "apptheme.h"
#include <QtWidgets>

namespace {
void answer(QMessageBox::StandardButton button)
{
    QTimer::singleShot(0, [button] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box || !box->button(button))
            qFatal("Unexpected session prompt");
#ifdef Q_OS_MACOS
        if (box->button(QMessageBox::Save)) {
            const auto image = box->iconPixmap().toImage();
            if (image.isNull() || image.pixelColor(image.width() / 2, image.height() / 2) != QColor(255, 128, 0))
                qFatal("Missing QNeutron icon in session prompt");
        }
#endif
        box->button(button)->click();
    });
}

void sample(ConnectionView *view, quint16 ca, bool value)
{
    QIecAsdu asdu;
    asdu.commonAddress = ca;
    asdu.typeId = QIecTypeId::M_SP_NA_1;
    asdu.cause.code = QIecCause::Spontaneous;
    asdu.objects.append({100, QIecSinglePoint{value, {}}, {}});
    view->findChild<ConnectionController *>()->asduReceived(asdu);
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setWindowIcon(AppIcons::applicationIcon());
#ifdef Q_OS_MACOS
    const auto dock = app.windowIcon().pixmap(QSize(100, 100), 1.0).toImage();
    if (dock.size() != QSize(100, 100) || dock.pixelColor(6, 50).alpha() != 0
        || dock.pixelColor(8, 50).alpha() != 255 || dock.pixelColor(50, 25).red() < 240
        || dock.pixelColor(50, 50) != QColor(255, 128, 0))
        qFatal("Missing Dock margins, white Q or orange center");
#endif
    QTemporaryDir dir;
    if (!dir.isValid())
        return 1;
    const auto path = dir.filePath("test.qns");
    AppTheme theme;
    MainWindow window(theme);
    window.show();
    auto *tree = window.findChild<QTreeWidget *>();
    auto active = [&]() -> ConnectionView * {
        for (auto *view : window.findChildren<ConnectionView *>())
            if (view->isVisible())
                return view;
        qFatal("Expected an active connection view");
    };

    ConnectionSettings tcp;
    tcp.host = "test.invalid";
    tcp.port = 2405;
    window.addConnection(tcp);
    auto *points = active()->findChild<QTableWidget *>("points");
    sample(active(), 1, true);
    sample(active(), 2, false);
    points->item(0, 1)->setText("Ввод");
    points->item(1, 1)->setText("Reserve");

    ConnectionSettings serial;
    serial.serial = true;
    serial.line.portName = "TestPort";
    serial.line.linkAddress = 0;
    serial.line.baudRate = 19200;
    window.addConnection(serial);
    if (active()->root()->text(0) != "TestPort" || tree->topLevelItem(0)->text(0) != "test.invalid:2405")
        return 20;
    sample(active(), 1, true);
    active()->findChild<QTableWidget *>("points")->item(0, 1)->setText("Serial");
    if (!window.isWindowModified() || !window.saveSession(path) || window.isWindowModified())
        return 2;
    if (!window.openSession(path) || tree->topLevelItemCount() != 2 || window.isWindowModified())
        return 3;
    for (auto *view : window.findChildren<ConnectionView *>())
        if (view->connected())
            return 4;
    if (active()->settings().host != tcp.host || active()->settings().port != tcp.port
        || tree->topLevelItem(0)->childCount() != 2)
        return 5;
    points = active()->findChild<QTableWidget *>("points");
    if (points->rowCount() != 2 || points->item(0, 1)->text() != "Ввод"
        || !points->item(0, 3)->text().isEmpty() || points->item(0, 4)->text() != "No data")
        return 6;
    auto *controller = active()->findChild<ConnectionController *>();
    controller->readyChanged(true);
    controller->readyChanged(false);
    if (points->item(0, 4)->text() != "No data")
        return 16;
    tree->setCurrentItem(tree->topLevelItem(0)->child(1));
    sample(active(), 2, true);
    if (points->rowCount() != 2 || !points->isRowHidden(0) || points->isRowHidden(1)
        || points->item(1, 1)->text() != "Reserve" || points->item(1, 3)->text() != "On"
        || window.isWindowModified())
        return 7;
    tree->setCurrentItem(tree->topLevelItem(1)->child(0));
    const auto &s = active()->settings();
    if (!s.serial || s.line.linkAddress || s.line.portName != "TestPort" || s.line.baudRate != 19200)
        return 8;
    points = active()->findChild<QTableWidget *>("points");
    if (points->item(0, 1)->text() != "Serial")
        return 9;
    points->item(0, 1)->setText("Edited");
    if (!window.isWindowModified())
        return 10;
    answer(QMessageBox::Cancel);
    if (window.openSession(path) || !window.isWindowModified() || points->item(0, 1)->text() != "Edited")
        return 11;

    QFile bad(dir.filePath("bad.qns"));
    if (!bad.open(QIODevice::WriteOnly))
        return 12;
    bad.write(R"({"format":"QNeutron","version":1,"connections":[
        {"id":1,"protocol":104,"ca":1,"host":"invalid","port":65537,"points":[]}]})");
    bad.close();
    answer(QMessageBox::Ok);
    if (window.openSession(bad.fileName()) || tree->topLevelItemCount() != 2 || !window.isWindowModified())
        return 13;
    answer(QMessageBox::Save);
    if (!window.openSession(path) || window.isWindowModified())
        return 14;
    tree->setCurrentItem(tree->topLevelItem(1)->child(0));
    auto *edit = window.findChild<QAction *>("editConnection");
    auto *root = active()->root();
    auto editSerial = [&](QDialogButtonBox::StandardButton button, bool change) {
        QTimer::singleShot(0, [button, change] {
            auto *dialog = QApplication::activeModalWidget();
            auto *device = dialog->findChild<QComboBox *>("serialPort");
            if (dialog->findChild<QComboBox *>("protocol") || dialog->findChild<QLineEdit *>("host")->isVisible()
                || !device->isVisible() || device->currentText() != "TestPort"
                || dialog->findChild<QSpinBox *>("linkAddress")->value()
                || dialog->findChild<QSpinBox *>("baudRate")->value() != 19200)
                qFatal("Serial settings not restored");
            if (change) {
                dialog->findChild<QLineEdit *>("connectionName")->setText("  Подстанция №1  ");
                device->setCurrentText("NewPort");
            }
            if (dialog->findChild<QSpinBox *>("commonAddress"))
                qFatal("Edit connection exposes a common address");
            dialog->findChild<QDialogButtonBox *>()->button(button)->click();
        });
        edit->trigger();
    };
    editSerial(QDialogButtonBox::Cancel, true);
    editSerial(QDialogButtonBox::Ok, false);
    if (window.isWindowModified() || !active()->settings().serial)
        return 17;
    editSerial(QDialogButtonBox::Ok, true);
    if (!window.isWindowModified() || tree->topLevelItemCount() != 2 || active()->root() != root
        || root->text(0) != "Подстанция №1 (NewPort)" || tree->currentItem() != root->child(0)
        || active()->connected() || !window.saveSession(path) || !window.openSession(path))
        return 18;
    root = tree->topLevelItem(1);
    tree->setCurrentItem(root->child(0));
    points = active()->findChild<QTableWidget *>("points");
    if (!active()->settings().serial || active()->settings().ca != serial.ca
        || active()->settings().line.portName != "NewPort"
        || active()->settings().name != "Подстанция №1" || root->text(0) != "Подстанция №1 (NewPort)"
        || root->childCount() != 1 || points->rowCount() != 1)
        return 19;
    return !points->isRowHidden(0) && points->item(0, 1)->text() == "Edited" ? 0 : 15;
}
