// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QTabWidget>

namespace pk::app {

// Tabs as high as the current page needs. QTabWidget makes them as high as the highest
// page, which leaves a gap under the short ones. The width stays that of the widest page.
class ModeTabs : public QTabWidget
{
    Q_OBJECT

public:
    explicit ModeTabs(QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
};

} // namespace pk::app
