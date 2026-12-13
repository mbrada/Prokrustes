// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/resolution.h"

#include "core/adjust.h"
#include "core/units.h"

#include <algorithm>
#include <cmath>

namespace pk::core {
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
    // The source is a share of the straightened image, smaller than the image.
    const QSizeF pixels = straightenedSize(imageSize, placement.straighten);
    const double across = placement.source.width() * pixels.width() / inches.width();
    const double down = placement.source.height() * pixels.height() / inches.height();
    return std::min(across, down);
}

QSizeF pixelsNeeded(const Placement &placement, double dpi)
{
    const QSizeF inches = inchesAsLoaded(placement);
    const QSizeF straightened(inches.width() * dpi / placement.source.width(),
                              inches.height() * dpi / placement.source.height());
    // Straightening keeps the image's shape, so the straightened size tells it.
    return straightened / straightenScale(straightened, placement.straighten);
}

std::vector<QSizeF> imagePixelsNeeded(const Layout &layout, size_t count, double dpi)
{
    std::vector<QSizeF> needed(count);
    for (const Sheet &sheet : layout.sheets) {
        for (const Placement &placement : sheet.placements) {
            if (placement.image < 0 || static_cast<size_t>(placement.image) >= count
                || placement.source.isEmpty())
                continue;
            QSizeF &largest = needed[static_cast<size_t>(placement.image)];
            largest = largest.expandedTo(pixelsNeeded(placement, dpi));
        }
    }
    return needed;
}

QSize drawingRenderSize(QSizeF natural, QSizeF minimum)
{
    if (natural.isEmpty())
        return {};
    double scale = 1.0;
    if (!minimum.isEmpty())
        scale = std::max(minimum.width() / natural.width(), minimum.height() / natural.height());
    double width = natural.width() * scale;
    double height = natural.height() * scale;
    if (width * height > kMaxDrawingPixels) {
        const double fit = std::sqrt(kMaxDrawingPixels / (width * height));
        return QSize(std::max(1, static_cast<int>(std::floor(width * fit))),
                     std::max(1, static_cast<int>(std::floor(height * fit))));
    }
    return QSize(std::max(1, static_cast<int>(std::ceil(width))),
                 std::max(1, static_cast<int>(std::ceil(height))));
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

std::vector<double> imageResolutions(const Layout &layout, const std::vector<GridImage> &images,
                                     double printDpi)
{
    // What printing renders a drawing at: as large as its largest placement needs.
    const std::vector<QSizeF> needed = imagePixelsNeeded(layout, images.size(), printDpi);
    std::vector<QSizeF> sizes;
    sizes.reserve(images.size());
    for (size_t i = 0; i < images.size(); ++i) {
        const GridImage &image = images[i];
        if (image.keepsVectors)
            sizes.emplace_back();
        else if (image.vector)
            sizes.emplace_back(needed[i].isEmpty() ? QSize()
                                                   : drawingRenderSize(image.size, needed[i]));
        else
            sizes.push_back(image.size);
    }
    std::vector<double> resolutions = imageResolutions(layout, sizes);
    // Rounding the size up makes no drawing finer than the resolution it is rendered for.
    for (size_t i = 0; i < images.size(); ++i) {
        if (images[i].vector && !images[i].keepsVectors)
            resolutions[i] = std::min(resolutions[i], printDpi);
    }
    return resolutions;
}

double lowestResolution(const std::vector<double> &resolutions)
{
    double lowest = 0.0;
    for (double dpi : resolutions) {
        if (dpi > 0.0 && (lowest == 0.0 || dpi < lowest))
            lowest = dpi;
    }
    return lowest;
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

} // namespace pk::core
