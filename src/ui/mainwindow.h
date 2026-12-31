#pragma once
#include "iec60870/connectioncontroller.h"
#include <QMainWindow>

class AppTheme;
class QTreeWidget;
class QTreeWidgetItem;
class QTableWidget;
class QLineEdit;
class QComboBox;
class QLabel;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(AppTheme &theme);
    void openConnection(const ConnectionSettings &settings);
    void closeConnection();

private:
    void configure();
    void sendCommand();
    void syncClock();
    void updateActions();
    QString targetName(quint16 ca) const;
    void setReady(bool active);
    void updateIndicator();
    void logEvent(const QString &message);
    void logFrame(const QByteArray &frame, bool incoming);
    void receive(const QIecAsdu &asdu);
    void filter();
    void filterRow(int row);
    QTreeWidgetItem *station(quint16 ca);
    quint16 selectedAddress() const;

    ConnectionSettings _settings;
    ConnectionController _connection;
    QAction *_toggle;
    QAction *_interrogate;
    QAction *_clock;
    QAction *_command;
    bool _ready = false;
    QTreeWidget *_tree;
    QTableWidget *_points;
    QTableWidget *_traffic;
    QTableWidget *_events;
    QLineEdit *_search;
    QComboBox *_types;
    QLabel *_indicator;
    QLabel *_state;
    QLabel *_counts;
    QHash<quint16, QTreeWidgetItem *> _stations;
    QHash<quint64, int> _rows;
};
