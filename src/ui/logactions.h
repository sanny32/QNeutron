#pragma once

#include <QFile>

class QAction;
class QTableWidget;
class QTabWidget;

class LogActions : public QObject
{
public:
    LogActions(QTableWidget *view, QTabWidget *tabs, bool traffic);
    void recordLastRow();

private:
    void toggleRecording();
    void updateRecording();
    void write(const QByteArray &data);

    QTableWidget *_view;
    QTabWidget *_tabs;
    bool _traffic;
    QString _title;
    QAction *_record;
    QFile _file;
};
