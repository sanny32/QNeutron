#pragma once

#include <QDoubleValidator>
#include <QLocale>

class DecimalValidator final : public QDoubleValidator
{
public:
    explicit DecimalValidator(QObject *parent) : QDoubleValidator(parent)
    {
        auto locale = QLocale::c();
        locale.setNumberOptions(QLocale::RejectGroupSeparator);
        setLocale(locale);
    }

    State validate(QString &input, int &pos) const override
    {
        // Accept either decimal separator without rewriting text under the cursor.
        auto normalized = input;
        normalized.replace(',', '.');
        return QDoubleValidator::validate(normalized, pos);
    }
};
