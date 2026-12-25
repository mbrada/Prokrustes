// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/modetabs.h"

#include <algorithm>

namespace pk::app {
namespace {

// `whole`, a size hint of the tabs for their highest page, with the height the current
// page asks for by `hint` in place of that one's.
QSize forCurrentPage(const QTabWidget &tabs, QSize whole, QSize (QWidget::*hint)() const)
{
    const QWidget *current = tabs.currentWidget();
    if (!current)
        return whole;
    int highest = 0;
    for (int i = 0; i < tabs.count(); ++i)
        highest = std::max(highest, (tabs.widget(i)->*hint)().height());
    whole.rheight() -= highest - (current->*hint)().height();
    return whole;
}

} // namespace

ModeTabs::ModeTabs(QWidget *parent)
    : QTabWidget(parent)
{
    connect(this, &QTabWidget::currentChanged, this, [this] { updateGeometry(); });
}

QSize ModeTabs::sizeHint() const
{
    return forCurrentPage(*this, QTabWidget::sizeHint(), &QWidget::sizeHint);
}

QSize ModeTabs::minimumSizeHint() const
{
    return forCurrentPage(*this, QTabWidget::minimumSizeHint(), &QWidget::minimumSizeHint);
}

} // namespace pk::app
