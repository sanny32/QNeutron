#pragma once

#include "iec60870/connectionsettings.h"
#include <QMainWindow>

class AppTheme;
class ConnectionView;
class QLabel;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(AppTheme &theme);
    void addConnection(const ConnectionSettings &settings);
    void openConnection(const ConnectionSettings &settings);
    void closeConnection();

private:
    void configure();
    ConnectionView *createView();
    void selectItem(QTreeWidgetItem *item);
    void removeConnection();
    void updateStatus();

    QAction *_toggle;
    QAction *_remove;
    QAction *_interrogate;
    QAction *_clock;
    QAction *_command;
    QTreeWidget *_tree;
    QStackedWidget *_points;
    QStackedWidget *_logs;
    QLabel *_indicator;
    QLabel *_state;
    QLabel *_counts;
    QHash<QTreeWidgetItem *, ConnectionView *> _views;
    ConnectionView *_current = nullptr;
    int _nextId = 1;
};
