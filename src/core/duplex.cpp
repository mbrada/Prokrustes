// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/duplex.h"

#include "core/adjust.h"

#include <utility>

namespace pk::core {

DuplexImages duplexImages(int count, BackImages images)
{
    DuplexImages result;
    switch (images) {
    case BackImages::None:
        for (int i = 0; i < count; ++i) {
            result.fronts.push_back(i);
            result.backs.push_back(-1);
        }
        break;
    case BackImages::Last:
        for (int i = 0; i + 1 < count; ++i) {
            result.fronts.push_back(i);
            result.backs.push_back(count - 1);
        }
        break;
    case BackImages::Pairs:
        for (int i = 0; i < count; i += 2) {
            result.fronts.push_back(i);
            result.backs.push_back(i + 1 < count ? i + 1 : -1);
        }
        break;
    }
    return result;
}

bool lastBackMissing(int count, BackImages images)
{
    if (images == BackImages::None)
        return false;
    const DuplexImages sides = duplexImages(count, images);
    return !sides.backs.empty() && sides.backs.back() < 0;
}

bool turnsSideways(QSizeF sheetSize, DuplexFlip flip)
{
    const bool upright = sheetSize.width() <= sheetSize.height();
    return upright == (flip == DuplexFlip::LongEdge);
}

QRectF behind(const QRectF &rect, QSizeF sheetSize, DuplexFlip flip)
{
    if (turnsSideways(sheetSize, flip))
        return QRectF(sheetSize.width() - rect.right(), rect.top(), rect.width(), rect.height());
    return QRectF(rect.left(), sheetSize.height() - rect.bottom(), rect.width(), rect.height());
}

QPointF behind(QPointF point, QSizeF sheetSize, DuplexFlip flip)
{
    if (turnsSideways(sheetSize, flip))
        return QPointF(sheetSize.width() - point.x(), point.y());
    return QPointF(point.x(), sheetSize.height() - point.y());
}

QLineF behind(const QLineF &line, QSizeF sheetSize, DuplexFlip flip)
{
    return QLineF(behind(line.p1(), sheetSize, flip), behind(line.p2(), sheetSize, flip));
}

QMarginsF behind(const QMarginsF &margins, QSizeF sheetSize, DuplexFlip flip)
{
    if (turnsSideways(sheetSize, flip))
        return QMarginsF(margins.right(), margins.top(), margins.left(), margins.bottom());
    return QMarginsF(margins.left(), margins.bottom(), margins.right(), margins.top());
}

int backTurns(int frontTurns, QSizeF sheetSize, DuplexFlip flip)
{
    // The top of the piece points the way the front's top does, mirrored with the sheet:
    // a quarter turn to the right becomes one to the left when it turns over sideways,
    // and upright becomes upside down when it turns over top to bottom.
    return normalizedTurns(turnsSideways(sheetSize, flip) ? -frontTurns : 2 - frontTurns);
}

Sheet backSheet(const Sheet &front, DuplexFlip flip, QPointF offset)
{
    const QSizeF size = front.size;
    Sheet back;
    back.size = size;
    back.back = true;
    for (const QLineF &mark : front.cropMarks)
        back.cropMarks.push_back(behind(mark, size, flip).translated(offset));
    for (const QPointF &mark : front.registrationMarks)
        back.registrationMarks.push_back(behind(mark, size, flip) + offset);
    if (!front.trimBox.isEmpty())
        back.trimBox = behind(front.trimBox, size, flip).translated(offset);
    if (!front.bleedBox.isEmpty())
        back.bleedBox = behind(front.bleedBox, size, flip).translated(offset);
    return back;
}

Placement shifted(Placement placement, QPointF offset)
{
    placement.trim.translate(offset);
    return placement;
}

} // namespace pk::core
