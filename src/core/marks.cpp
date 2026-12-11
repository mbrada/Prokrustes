// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/marks.h"

#include <algorithm>

namespace bb::core {

std::vector<QLineF> cropMarks(const QRectF &trim, const QMarginsF &room, const QMarginsF &bleed)
{
    return cutMarks({trim.left(), trim.right()}, {trim.top(), trim.bottom()}, trim, room, bleed);
}

std::vector<QLineF> cutMarks(const std::vector<double> &xs, const std::vector<double> &ys,
                             const QRectF &block, const QMarginsF &room, const QMarginsF &bleed)
{
    // Distance from the block to where marks start, and how long they get, per side.
    const QMarginsF start = bleed + QMarginsF(kCropMarkOffset, kCropMarkOffset, kCropMarkOffset,
                                              kCropMarkOffset);
    const auto lengthIn = [](double space, double offset) {
        return std::min(kCropMarkLength, space - offset);
    };
    const double left = lengthIn(room.left(), start.left());
    const double right = lengthIn(room.right(), start.right());
    const double top = lengthIn(room.top(), start.top());
    const double bottom = lengthIn(room.bottom(), start.bottom());

    std::vector<QLineF> lines;
    if (left > 0.0) {
        const double x = block.left() - start.left();
        for (double y : ys)
            lines.emplace_back(x - left, y, x, y);
    }
    if (right > 0.0) {
        const double x = block.right() + start.right();
        for (double y : ys)
            lines.emplace_back(x, y, x + right, y);
    }
    if (top > 0.0) {
        const double y = block.top() - start.top();
        for (double x : xs)
            lines.emplace_back(x, y - top, x, y);
    }
    if (bottom > 0.0) {
        const double y = block.bottom() + start.bottom();
        for (double x : xs)
            lines.emplace_back(x, y, x, y + bottom);
    }
    return lines;
}

std::vector<QLineF> cutLines(const std::vector<double> &xs, const std::vector<double> &ys,
                             const QRectF &area)
{
    std::vector<QLineF> lines;
    lines.reserve(xs.size() + ys.size());
    for (double x : xs)
        lines.emplace_back(x, area.top(), x, area.bottom());
    for (double y : ys)
        lines.emplace_back(area.left(), y, area.right(), y);
    return lines;
}

std::vector<QPointF> registrationMarks(const QRectF &trim, const QMarginsF &room,
                                       const QMarginsF &bleed)
{
    // From the trim edge to the centre of a mark, and the room a whole mark needs.
    const auto centreAt = [](double bleedWidth) {
        return bleedWidth + kCropMarkOffset + kRegistrationMarkRadius;
    };
    const auto fits = [](double space, double centre) {
        return space >= centre + kRegistrationMarkRadius;
    };
    const QPointF middle = trim.center();
    std::vector<QPointF> marks;
    if (fits(room.left(), centreAt(bleed.left())))
        marks.emplace_back(trim.left() - centreAt(bleed.left()), middle.y());
    if (fits(room.right(), centreAt(bleed.right())))
        marks.emplace_back(trim.right() + centreAt(bleed.right()), middle.y());
    if (fits(room.top(), centreAt(bleed.top())))
        marks.emplace_back(middle.x(), trim.top() - centreAt(bleed.top()));
    if (fits(room.bottom(), centreAt(bleed.bottom())))
        marks.emplace_back(middle.x(), trim.bottom() + centreAt(bleed.bottom()));
    return marks;
}

} // namespace bb::core
