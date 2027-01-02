#pragma once

#include "data/sessionfile.h"
#include <QMainWindow>
#include <QSet>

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

    bool openSession(const QString &path);
    bool saveSession(const QString &path);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    bool confirmClose();
    bool save(bool saveAs);
    void replaceSession(const QString &path, const SessionFile::Connections &entries);
    void setSessionPath(const QString &path);
    ConnectionView *sharedConnection(const ConnectionSettings &settings) const;
    void appendConnection(const SessionConnection &entry);
    void configure();
    void editConnection();
    ConnectionView *createView();
    void selectItem(QTreeWidgetItem *item);
    void removeConnection();
    void updateStatus();

    QAction *_showTraffic;
    QAction *_showEvents;
    QAction *_addStation;
    QAction *_toggle;
    QAction *_edit;
    QAction *_remove;
    QAction *_startTransfer;
    QAction *_interrogate;
    QAction *_allStations;
    QAction *_group;
    QAction *_counters;
    QAction *_read;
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
    QString _sessionPath;
    QSet<int> _ids;
};
