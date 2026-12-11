// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/resolution.h"

#include "core/units.h"

#include <algorithm>

namespace bb::core {
namespace {

// The printed size of the placement in inches, turned back to lie like the image.
QSizeF inchesAsLoaded(const Placement &placement)
{
    const QSizeF drawn = placement.drawn().size() / kPointsPerInch;
    return placement.quarterTurns % 2 != 0 ? drawn.transposed() : drawn;
}

} // namespace

double placementDpi(const Placement &placement, QSizeF imageSize)
{
    const QSizeF inches = inchesAsLoaded(placement);
    const double across = placement.source.width() * imageSize.width() / inches.width();
    const double down = placement.source.height() * imageSize.height() / inches.height();
    return std::min(across, down);
}

QSizeF pixelsNeeded(const Placement &placement, double dpi)
{
    const QSizeF inches = inchesAsLoaded(placement);
    return QSizeF(inches.width() * dpi / placement.source.width(),
                  inches.height() * dpi / placement.source.height());
}

} // namespace bb::core
