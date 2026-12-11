// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/marks.h"

#include <algorithm>

namespace bb::core {

std::vector<QLineF> cropMarks(const QRectF &trim, const QMarginsF &room)
{
    const auto lengthIn = [](double space) {
        return std::min(kCropMarkLength, space - kCropMarkOffset);
    };
    const double left = lengthIn(room.left());
    const double right = lengthIn(room.right());
    const double top = lengthIn(room.top());
    const double bottom = lengthIn(room.bottom());
    const double offset = kCropMarkOffset;

    std::vector<QLineF> lines;
    if (left > 0.0) {
        for (double y : {trim.top(), trim.bottom()})
            lines.emplace_back(trim.left() - offset - left, y, trim.left() - offset, y);
    }
    if (right > 0.0) {
        for (double y : {trim.top(), trim.bottom()})
            lines.emplace_back(trim.right() + offset, y, trim.right() + offset + right, y);
    }
    if (top > 0.0) {
        for (double x : {trim.left(), trim.right()})
            lines.emplace_back(x, trim.top() - offset - top, x, trim.top() - offset);
    }
    if (bottom > 0.0) {
        for (double x : {trim.left(), trim.right()})
            lines.emplace_back(x, trim.bottom() + offset, x, trim.bottom() + offset + bottom);
    }
    return lines;
}

} // namespace bb::core
