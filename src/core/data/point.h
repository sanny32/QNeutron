#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

using PointAddress = QPair<quint16, quint32>;

struct PointDefinition
{
    QString name;
    QString type;
    QString unit;
    double scale = 1;
    double offset = 0;
    static constexpr int AutoDecimals = -1;
    static constexpr int MaxDecimals = 10;
    int decimals = AutoDecimals;
    QString offText;
    QString onText;

    static bool isBinaryType(const QString &type)
    {
        return type.startsWith("M_SP_") || type.startsWith("M_DP_");
    }
    static QStringList types();
    bool valid() const;
};

namespace PointCsv {
using Points = QMap<quint32, PointDefinition>;
bool read(const QString &path, quint32 maxIoa, Points &points, QString &error);
bool write(const QString &path, const Points &points, QString &error);
}
