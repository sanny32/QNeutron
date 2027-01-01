#pragma once

#include "style/apppalette.h"
#include <QPainter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QVBoxLayout>

namespace DialogLayout {
constexpr int horizontalMargin = 20;
constexpr int verticalMargin = 10;
constexpr int spacing = 10;

inline void paintContent(QWidget *widget, int height)
{
    QPainter painter(widget);
    const auto &palette = widget->palette();
    const bool dark = AppPalette::isDark(palette);
    painter.fillRect(0, 0, widget->width(), height, dark ? palette.color(QPalette::Base) : QColor(0xf8f9fb));
    if (!dark)
        painter.fillRect(0, height - 1, widget->width(), 1, QColor(0xe1e4e8));
}

class ContentArea final : public QWidget
{
    void paintEvent(QPaintEvent *) override { paintContent(this, height()); }
};

inline void setup(QDialog *dialog, QLayout *body, QDialogButtonBox *buttons, QWidget *extra = nullptr)
{
    auto *outer = new QVBoxLayout(dialog);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->setSizeConstraint(body->sizeConstraint());
    body->setSizeConstraint(QLayout::SetDefaultConstraint);

    auto *content = new ContentArea;
    content->setObjectName("contentArea");
    body->setContentsMargins(horizontalMargin, -1, horizontalMargin, -1);
    content->setLayout(body);
    outer->addWidget(content, 1);

    auto *footer = new QWidget;
    footer->setObjectName("footer");
    footer->setBackgroundRole(QPalette::Window);
    footer->setAutoFillBackground(true);
    footer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto *actions = new QHBoxLayout(footer);
    actions->setContentsMargins(horizontalMargin, verticalMargin, horizontalMargin, verticalMargin);
    actions->setSpacing(spacing);
    if (extra) {
        actions->addWidget(extra);
        actions->addStretch();
    }
    buttons->layout()->setSpacing(spacing);
    actions->addWidget(buttons);
    outer->addWidget(footer);
}
}
