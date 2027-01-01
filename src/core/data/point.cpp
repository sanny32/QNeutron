#include "point.h"
#include <QtIec60870Core/qiecenums.h>
#include <QFile>
#include <QSaveFile>
#include <QStringDecoder>
#include <cmath>
#include <utility>
#include <QTextStream>

QStringList PointDefinition::types()
{
    static const auto list = [] {
        QStringList result;
        const auto types = QMetaEnum::fromType<QIecTypeId>();
        for (int i = 0; i < types.keyCount(); ++i) {
            const QString key = QString::fromLatin1(types.key(i));
            if (key.startsWith("M_") && types.value(i) <= 40)
                result.append(key);
        }
        return result;
    }();
    return list;
}

bool PointDefinition::valid() const
{
    return (type.isEmpty() || types().contains(type)) && std::isfinite(scale) && std::isfinite(offset)
        && decimals >= AutoDecimals && decimals <= MaxDecimals;
}

namespace {
QString quoted(QString field)
{
    if (!field.contains(',') && !field.contains('"') && !field.contains('\n') && !field.contains('\r'))
        return field;
    field.replace('"', "\"\"");
    return '"' + field + '"';
}
}

bool PointCsv::write(const QString &path, const Points &points, QString &error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }
    QTextStream out(&file);
    out.setGenerateByteOrderMark(true);
    out << "IOA,Name,Type,Unit,Scale,Offset,Decimals,OffText,OnText\r\n";
    for (auto [ioa, point] : points.asKeyValueRange()) {
        out << ioa << ',' << quoted(point.name) << ',' << point.type << ',' << quoted(point.unit)
            << ',' << QString::number(point.scale, 'g', 17) << ',' << QString::number(point.offset, 'g', 17)
            << ',' << (point.decimals == PointDefinition::AutoDecimals ? QString() : QString::number(point.decimals))
            << ',' << quoted(point.offText) << ',' << quoted(point.onText) << "\r\n";
    }
    out.flush();
    if (out.status() != QTextStream::Ok || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

bool PointCsv::read(const QString &path, quint32 maxIoa, Points &points, QString &error)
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
    Points loaded;
    QStringList columns, fields;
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
        if (columns.isEmpty()) {
            for (const auto &name : row) {
                const auto key = name.trimmed().toLower();
                if (columns.contains(key))
                    return fail("Duplicate column.");
                columns.append(key);
            }
            if (!columns.contains("ioa") || !columns.contains("name"))
                return fail("Expected IOA and Name columns.");
        } else {
            if (row.size() != columns.size())
                return fail("Unexpected column count.");
            auto get = [&](QString key) { return row.value(columns.indexOf(key)); };
            bool ok;
            const auto ioa = get("ioa").toUInt(&ok);
            if (!ok || ioa > maxIoa || loaded.contains(ioa))
                return fail("Invalid or duplicate IOA.");
            PointDefinition point{get("name"), get("type").trimmed(), get("unit")};
            if (!get("scale").isEmpty())
                point.scale = get("scale").toDouble(&ok);
            if (!ok)
                return fail("Invalid scale.");
            if (!get("offset").isEmpty())
                point.offset = get("offset").toDouble(&ok);
            if (!ok || !point.valid())
                return fail("Invalid type, scale or offset.");
            if (!get("decimals").trimmed().isEmpty()) {
                point.decimals = get("decimals").toInt(&ok);
                if (!ok || point.decimals < 0 || point.decimals > PointDefinition::MaxDecimals)
                    return fail("Invalid number of decimal places.");
            }
            point.offText = get("offtext").trimmed();
            point.onText = get("ontext").trimmed();
            loaded.insert(ioa, point);
        }
        ++record;
    }
    if (inQuotes || loaded.isEmpty())
        return fail(inQuotes ? "Unclosed quote." : "No points found.");
    points = std::move(loaded);
    return true;
}
