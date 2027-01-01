#pragma once

#include "data/sessionfile.h"
#include "formatters/reading.h"
#include <QtIec60870Core/qiecasdu.h>
#include <QTableWidget>
#include <QTimer>
#include <QDeadlineTimer>

class QComboBox;
class QLineEdit;
class QHBoxLayout;

class PointTable : public QTableWidget
{
    Q_OBJECT
public:
    enum Column { IOA, Name, Type, Value, Quality, Cause, Timestamp, LastChange };
    PointTable(QHBoxLayout *filters);
    void resetPoints();
    void selectStation(quint16 ca, quint32 maxIoa);
    void changeStation(quint16 from, quint16 to);
    void merge(const SessionConnection &entry);
    void save(SessionConnection &entry) const;
    void receive(const QIecAsdu &asdu);
    void markStale();
    void setRequestEnabled(bool enabled);

signals:
    void configurationChanged();
    void readRequested();
    void commandRequested();
    void pointReceived(quint16 ca);
    void message(const QString &text);

private:
    struct State {
        QTableWidgetItem *anchor = nullptr;
        PointDefinition definition;
        bool configured = false;
        QString wireType;
        Reading reading;
        const QString &effectiveType() const { return wireType.isEmpty() ? definition.type : wireType; }
        bool isAnalog() const { return effectiveType().startsWith("M_ME_"); }
        bool isBinary() const { return PointDefinition::isBinaryType(effectiveType()); }
        int row() const { return anchor->row(); }
    };
    State &ensurePoint(PointAddress key);
    void display(State &state);
    void erase(PointAddress key);
    void refresh();
    void filter();
    void filterRow(int row);
    void sortRows();
    PointAddress address(int row) const;
    QList<PointAddress> selection() const;
    void editPoints(const QList<PointAddress> &selected);
    void editPoint(bool create);
    void removePoints();
    void importCsv();
    void exportCsv();
    void copyRows();
    void setupActions();

    quint16 _ca = 0;
    quint32 _maxIoa = 0xffffff;
    QHash<PointAddress, State> _states;
    QSet<PointAddress> _removed;
    QHash<PointAddress, QDeadlineTimer> _flashes;
    QTimer _fade;
    QLineEdit *_search;
    QComboBox *_types;
    QComboBox *_qualities;
    QComboBox *_causes;
    QAction *_read;
    QAction *_command;
    bool _canRequest = false;
};
