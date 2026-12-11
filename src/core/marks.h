// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/units.h"

#include <QLineF>
#include <QMarginsF>
#include <QRectF>

#include <vector>

namespace bb::core {

// Gap between the bleed (or the trim without one) and a mark, and the full length of
// a crop mark.
inline constexpr double kCropMarkOffset = mmToPt(1.5);
inline constexpr double kCropMarkLength = mmToPt(5.0);
inline constexpr double kRegistrationMarkRadius = mmToPt(2.5);

// Crop marks at the corners of `trim`: two per corner, in line with its edges and
// pointing away from it, starting past the bleed. `room` is the free space beside each
// edge of the trim; marks shrink to fit it and are left out on a side without room.
std::vector<QLineF> cropMarks(const QRectF &trim, const QMarginsF &room,
                              const QMarginsF &bleed = {});

// Crop marks for straight cuts right across `block`, as a guillotine makes them: for
// each x in `xs` one above the block and one below it, for each y in `ys` one on
// either side, in line with the cut. They start past the bleed and fit `room` as
// cropMarks() does; a block's four edges give exactly the marks of cropMarks().
std::vector<QLineF> cutMarks(const std::vector<double> &xs, const std::vector<double> &ys,
                             const QRectF &block, const QMarginsF &room,
                             const QMarginsF &bleed = {});

// Lines for cuts right across `area` (a block of pieces with their bleed): one down
// it at each x in `xs`, one along it at each y in `ys`.
std::vector<QLineF> cutLines(const std::vector<double> &xs, const std::vector<double> &ys,
                             const QRectF &area);

// Centres of registration marks beside the middle of each edge of `trim`, past the
// bleed, on every side whose room fits a whole mark.
std::vector<QPointF> registrationMarks(const QRectF &trim, const QMarginsF &room,
                                       const QMarginsF &bleed = {});

} // namespace bb::core
