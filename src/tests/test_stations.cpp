#include "apptheme.h"
#include "connectionview.h"
#include "mainwindow.h"
#include <QtWidgets>

namespace {
void receive(ConnectionView *view, quint16 ca, bool value)
{
    QIecAsdu data;
    data.commonAddress = ca;
    data.typeId = QIecTypeId::M_SP_NA_1;
    data.cause.code = QIecCause::Spontaneous;
    data.objects.append({100, QIecSinglePoint{value, {}}, {}});
    view->findChild<ConnectionController *>()->asduReceived(data);
}

void invoke(QTreeWidget *tree, QTreeWidgetItem *item, const QString &action, std::function<void()> respond)
{
    tree->scrollToItem(item);
    const auto pos = tree->visualItemRect(item).center();
    QTimer::singleShot(0, [=] {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            qFatal("Missing tree context menu");
        for (auto *entry : menu->actions()) {
            if (entry->text() == action && entry->isEnabled()) {
                menu->close();
                QTimer::singleShot(0, respond);
                entry->trigger();
                return;
            }
        }
        qFatal("Missing station action");
    });
    tree->customContextMenuRequested(pos);
}

void remove(QTreeWidget *tree, QTreeWidgetItem *item, bool confirm)
{
    invoke(tree, item, "Remove station…", [confirm] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box)
            qFatal("Missing confirmation");
        for (auto *button : box->buttons()) {
            if (box->buttonRole(button) == (confirm ? QMessageBox::DestructiveRole : QMessageBox::RejectRole)) {
                button->click();
                return;
            }
        }
        qFatal("Missing confirmation button");
    });
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir dir;
    if (!dir.isValid())
        return 1;
    const auto path = dir.filePath("stations.qns");
    AppTheme theme;
    MainWindow window(theme);
    window.show();
    auto *tree = window.findChild<QTreeWidget *>();
    ConnectionSettings settings;
    window.addConnection(settings);
    settings.ca = 2;
    window.addConnection(settings);
    app.processEvents();
    auto *view = window.findChild<ConnectionView *>();
    auto *root = view->root();
    auto *points = view->findChild<QTableWidget *>("points");
    receive(view, 1, true);
    receive(view, 2, false);
    points->item(0, 1)->setText("First");
    points->item(1, 1)->setText("Second");
    if (!window.saveSession(path))
        return 2;
    remove(tree, root->child(0), false);
    if (window.isWindowModified() || root->childCount() != 2)
        return 3;
    invoke(tree, root->child(0), "Edit station…", [] {
        auto *dialog = QApplication::activeModalWidget();
        dialog->findChild<QCheckBox *>("pollOnConnect")->setChecked(true);
        dialog->findChild<QSpinBox *>("pollSeconds")->setValue(45);
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    if (!window.isWindowModified() || view->snapshot().polling.value(1).intervalSeconds != 45)
        return 12;
    invoke(tree, root->child(0), "Edit station…", [] {
        auto *dialog = QApplication::activeModalWidget();
        auto *address = dialog->findChild<QSpinBox *>("commonAddress");
        auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        address->setValue(2);
        if (ok->isEnabled())
            qFatal("Duplicate CA accepted");
        address->setValue(10);
        dialog->findChild<QLineEdit *>("stationName")->setText("Main");
        ok->click();
    });
    if (!window.isWindowModified() || view->settings().ca != 10 || points->rowCount() != 2
        || points->item(0, 1)->text() != "First" || !points->item(0, 3)->text().isEmpty()
        || points->item(1, 3)->text() != "Off" || root->child(0)->text(0) != "Main (CA 10)")
        return 4;
    receive(view, 1, true);
    receive(view, 10, true);
    if (points->rowCount() != 2 || points->item(0, 3)->text() != "On")
        return 5;
    invoke(tree, root->child(1), "Edit station…", [] {
        auto *dialog = QApplication::activeModalWidget();
        dialog->findChild<QLineEdit *>("stationName")->setText("Backup");
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    if (points->item(1, 3)->text() != "Off" || !window.saveSession(path) || !window.openSession(path))
        return 6;
    view = window.findChild<ConnectionView *>();
    root = view->root();
    points = view->findChild<QTableWidget *>("points");
    const auto schedule = view->snapshot().polling;
    if (schedule.size() != 1 || !schedule.value(10).onConnect || schedule.value(10).intervalSeconds != 45)
        return 13;
    if (root->childCount() != 2 || root->child(0)->text(0) != "Main (CA 10)"
        || root->child(1)->text(0) != "Backup (CA 2)")
        return 7;
    remove(tree, root->child(0), true);
    receive(view, 10, true);
    receive(view, 2, true);
    if (!view->snapshot().polling.isEmpty() || view->settings().ca != 2 || root->childCount() != 1 || points->rowCount() != 1
        || points->item(0, 1)->text() != "Second" || points->item(0, 3)->text() != "On")
        return 8;
    remove(tree, root->child(0), true);
    if (tree->currentItem() != root || root->childCount() || points->rowCount()
        || !window.saveSession(path) || !window.openSession(path))
        return 9;
    view = window.findChild<ConnectionView *>();
    receive(view, 2, true);
    if (view->root()->childCount() || tree->currentItem() != view->root())
        return 10;
    window.addConnection(settings);
    receive(view, 2, true);
    return view->settings().ca == 2 && view->root()->childCount() == 1
        && view->findChild<QTableWidget *>("points")->rowCount() == 1 ? 0 : 11;
}
