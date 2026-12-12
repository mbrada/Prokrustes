// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/resolution.h"

#include "core/units.h"

#include <algorithm>
#include <cmath>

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

std::vector<double> imageResolutions(const Layout &layout, const std::vector<QSizeF> &imageSizes)
{
    std::vector<double> resolutions(imageSizes.size(), 0.0);
    for (const Sheet &sheet : layout.sheets) {
        for (const Placement &placement : sheet.placements) {
            if (placement.image < 0 || static_cast<size_t>(placement.image) >= imageSizes.size())
                continue;
            const QSizeF size = imageSizes[static_cast<size_t>(placement.image)];
            if (size.isEmpty() || placement.drawn().isEmpty())
                continue;
            const double dpi = placementDpi(placement, size);
            double &lowest = resolutions[static_cast<size_t>(placement.image)];
            lowest = lowest > 0.0 ? std::min(lowest, dpi) : dpi;
        }
    }
    return resolutions;
}

int softResolutionLimit(int minimumDpi, int printDpi)
{
    return std::min(minimumDpi, printDpi);
}

bool isSoft(double dpi, int limit)
{
    return dpi > 0.0 && std::lround(dpi) < limit;
}

std::vector<int> softImages(const std::vector<double> &resolutions, int limit)
{
    std::vector<int> soft;
    for (size_t i = 0; i < resolutions.size(); ++i) {
        if (isSoft(resolutions[i], limit))
            soft.push_back(static_cast<int>(i));
    }
    return soft;
}

} // namespace bb::core
