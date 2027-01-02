#pragma once

#include "iec60870/trafficdecoder.h"
#include <QFile>
#include <QWidget>
#include <QPointer>
#include <optional>

class QTableWidget;
class QTableView;
class QTabWidget;

class LogActions : public QWidget
{
    Q_OBJECT
public:
    LogActions(QTabWidget *tabs, bool traffic);
    void openWindow();
    static void openLog(QWidget *parent, const QString &path);
    void append(const QStringList &fields);
    void appendFrame(const QString &time, bool incoming, const QByteArray &frame, const ConnectionSettings &settings);
    bool empty() const;

private:
    struct Filters {
        QString search, direction, format, asdu, ca, ioa, cot;
    };
    struct FilterForm;
    struct Entry {
        QStringList fields;
        QByteArray bytes;
        TrafficDecoder::Frame decoded;
        std::optional<QIec101Parameters> serial;
    };
    void receive(Entry entry);
    void display(const Entry &entry);
    void setupFilters();
    QTableView *activeView() const;
    void updateTab();
    void editFilters();
    void filter(QTableView *table, const Filters &filters);
    bool matches(int row, const Filters &filters) const;
    void configure();
    void applyLimits();
    void toggleRecording();
    void updateRecording();
    void write(const QByteArray &data);
    void recordingError();

    QTableWidget *_view;
    QTabWidget *_tabs;
    bool _traffic;
    QString _title;
    Filters _filters, _windowFilters;
    QPointer<QTableView> _expanded;
    QAction *_pause = nullptr;
    QAction *_filtersAction;
    bool _paused = false;
    QList<Entry> _pending;
    int _limit = 2000;
    qint64 _rotate = 0;
    QAction *_record = nullptr;
    QFile _file;
    QString _path;
    int _part = 0;
};
