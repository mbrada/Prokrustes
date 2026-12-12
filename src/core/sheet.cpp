// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/sheet.h"

#include <QCoreApplication>

#include <algorithm>

namespace pk::core {

QSizeF portraitSize(QSizeF paper)
{
    return {std::min(paper.width(), paper.height()), std::max(paper.width(), paper.height())};
}

QSizeF orientedSize(QSizeF portraitPaper, Orientation orientation)
{
    return orientation == Orientation::Portrait ? portraitPaper : portraitPaper.transposed();
}

QRectF printableArea(QSizeF sheet, const QMarginsF &margins)
{
    return QRectF(QPointF(0.0, 0.0), sheet).marginsRemoved(margins);
}

QString checkSheet(QSizeF paper, const QMarginsF &margins)
{
    if (!(paper.width() > 0.0 && paper.height() > 0.0))
        return QCoreApplication::translate("pk::core", "The paper size must be positive.");
    if (margins.left() < 0.0 || margins.top() < 0.0 || margins.right() < 0.0
        || margins.bottom() < 0.0)
        return QCoreApplication::translate("pk::core", "Margins cannot be negative.");
    return {};
}

} // namespace pk::core
