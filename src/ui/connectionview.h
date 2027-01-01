#pragma once

#include "iec60870/connectioncontroller.h"
#include "data/sessionfile.h"
#include <QWidget>

class LogActions;
class QComboBox;
class QLineEdit;
class QTableWidget;
class QTabWidget;
class QTreeWidgetItem;

class ConnectionView : public QWidget
{
    Q_OBJECT
public:
    ConnectionView();
    void attach(QTreeWidgetItem *root, const SessionConnection &connection);
    QTreeWidgetItem *mergeStations(const SessionConnection &entry);
    void setConnectionName(const QString &name);
    void applySettings(const ConnectionSettings &settings);
    SessionConnection snapshot() const;
    void selectStation(quint16 ca);
    void addStation();
    void editStation();
    void removeStation();
    void open();
    enum class Request { Group, Counters, Read };
    void interrogate();
    void interrogateAll();
    void request(Request type);
    bool canStartTransfer() const { return _connection.canStartTransfer(); }
    void startTransfer() { _connection.startTransfer(); }
    void syncClock();
    void sendCommand();
    void updateIcon();

    int id() const { return _id; }
    QTabWidget *logs() const { return _logs; }
    QTreeWidgetItem *root() const { return _root; }
    const ConnectionSettings &settings() const { return _settings; }
    bool connected() const { return _connection.hasEndpoint(); }
    bool busy() const { return _connection.busy(); }
    bool canRequest() const { return _ca && _ready && !busy(); }
    QString state() const { return _state; }
    QString counts() const { return _counts; }
    void closeConnection() { _connection.close(); }

signals:
    void configurationChanged();
    void statusChanged();
    void countsChanged();
    void message(const QString &text);

private:
    QString targetName(quint16 ca) const;
    void setReady(bool active);
    void logEvent(const QString &message);
    void logFrame(const QByteArray &frame, bool incoming);
    void receive(const QIecAsdu &asdu);
    int pointRow(quint16 ca, quint32 ioa);
    void filter();
    void filterRow(int row);
    QTreeWidgetItem *station(quint16 ca);
    void clearStationPoints(quint16 ca, quint16 newCa = 0);
    int nextStationAddress() const;
    void configureStation(quint16 oldCa);
    void configurePoll(quint16 ca, StationPoll poll);
    void enqueue(quint16 ca);
    void dispatchPoll();
    void setStationName(quint16 ca, const QString &name);

    int _id = 0;
    ConnectionSettings _settings;
    ConnectionController _connection;
    QTreeWidgetItem *_root = nullptr;
    quint16 _ca = 0;
    bool _ready = false;
    QString _state = "Disconnected";
    QString _counts;
    QTableWidget *_points;
    QTabWidget *_logs;
    QTableWidget *_traffic;
    QTableWidget *_events;
    LogActions *_trafficActions;
    LogActions *_eventActions;
    QLineEdit *_search;
    QComboBox *_types;
    QMap<quint16, QString> _configuredStations;
    QSet<quint16> _removedStations;
    QMap<quint16, StationPoll> _polling;
    QHash<quint16, QTimer *> _timers;
    QList<quint16> _queue;
    quint16 _runningPoll = 0;
    QHash<quint16, QTreeWidgetItem *> _stations;
    QHash<quint64, int> _rows;
};
