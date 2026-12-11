// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/units.h"

#include <QLineF>
#include <QMarginsF>
#include <QRectF>

#include <vector>

namespace bb::core {

// Gap between the trim edge and a crop mark, and the full length of a mark.
inline constexpr double kCropMarkOffset = mmToPt(1.5);
inline constexpr double kCropMarkLength = mmToPt(5.0);

// Crop marks at the corners of `trim`: two per corner, in line with its edges and
// pointing away from it. `room` is the free space beside each edge; marks shrink to
// fit it and are left out on a side without room.
std::vector<QLineF> cropMarks(const QRectF &trim, const QMarginsF &room);

} // namespace bb::core
