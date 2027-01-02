#include "csvreader.h"
#include <QFile>
#include <QStringDecoder>
#include <utility>

bool readCsvFile(const QString &path, QString &error, const CsvRecord &consume)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return false;
    }
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    const QString text = decoder(file.readAll());
    if (decoder.hasError() || file.error() != QFileDevice::NoError) {
        error = "Cannot read CSV as UTF-8.";
        return false;
    }
    const auto header = text.section('\n', 0, 0);
    const QChar separator = header.contains(';') ? ';' : ',';
    QStringList fields;
    QString field;
    bool inQuotes = false, closed = false;
    int record = 1;
    auto fail = [&](QString reason) {
        error = QString("CSV record %1: %2").arg(record).arg(reason);
        return false;
    };
    for (qsizetype i = 0; i <= text.size(); ++i) {
        const QChar c = i == text.size() ? QChar('\n') : text[i];
        if (inQuotes) {
            if (c != '"')
                field += c;
            else if (i + 1 < text.size() && text[i + 1] == '"') {
                field += c;
                ++i;
            } else {
                inQuotes = false;
                closed = true;
            }
            continue;
        }
        if (c == '"' && field.isEmpty() && !closed) {
            inQuotes = true;
            continue;
        }
        if (c != separator && c != '\n' && c != '\r') {
            if (closed || c == '"')
                return fail("Invalid quotes.");
            field += c;
            continue;
        }
        fields.append(field);
        field.clear();
        closed = false;
        if (c == separator)
            continue;
        if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
            ++i;
        const auto row = std::exchange(fields, {});
        if (row.size() == 1 && row.first().isEmpty())
            continue;
        QString reason;
        if (!consume(row, reason))
            return fail(reason);
        ++record;
    }
    return !inQuotes || fail("Unclosed quote.");
}
