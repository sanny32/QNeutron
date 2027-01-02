#pragma once

#include <QStringList>
#include <functional>

using CsvRecord = std::function<bool(const QStringList &, QString &)>;
bool readCsvFile(const QString &path, QString &error, const CsvRecord &consume);
