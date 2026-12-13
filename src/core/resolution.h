// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/grid.h"
#include "core/layout.h"

#include <QSize>
#include <QSizeF>

#include <vector>

namespace pk::core {

// The print resolution (LayoutPreset::printDpi) images are prepared for when printed or
// exported: a larger image is loaded only as large as that resolution needs, a smaller
// one as it is. 300 dpi is plenty for photo paper; posters seen from afar need less.
inline constexpr int kDefaultPrintDpi = 300;
inline constexpr int kMinPrintDpi = 50;
inline constexpr int kMaxPrintDpi = 2400;

// Below this resolution a print looks soft: the default of LayoutPreset::minimumDpi, which
// takes kMinPrintDpi to kMaxPrintDpi too.
inline constexpr int kDefaultMinimumDpi = 150;

// The resolution, in dots per inch, at which `placement` prints an image of `imageSize`
// (as loaded, in pixels, before any straightening): the lower of across and down.
double placementDpi(const Placement &placement, QSizeF imageSize);

// The size of the whole image (as loaded, in pixels) with which `placement` prints at
// `dpi`; it has the shape of the image.
QSizeF pixelsNeeded(const Placement &placement, double dpi);

// pixelsNeeded() for each of `count` images of `layout`, by the index placements call them:
// as large as the largest of its placements needs. Empty for an image the layout leaves out.
std::vector<QSizeF> imagePixelsNeeded(const Layout &layout, size_t count, double dpi);

// Drawings that an output does not keep as vectors are rendered at most this large: 256
// megapixels, 1 GiB in memory, enough for a poster of 1.8 m² at 300 dpi. A larger print
// gets a lower resolution.
inline constexpr double kMaxDrawingPixels = 256.0 * 1024 * 1024;

// The size to render a drawing of `natural` size at so that it is at least `minimum`
// (in pixels) in both directions, keeping its shape, but at most kMaxDrawingPixels. An
// empty `minimum` gives the natural size.
QSize drawingRenderSize(QSizeF natural, QSizeF minimum);

// The lowest resolution, in dpi, each image prints at in `layout`: entry i is for the
// image that placements call i, whose size as stored (what Placement::source is a share
// of) is imageSizes[i]. 0 for an image the layout leaves out or whose size is not known.
std::vector<double> imageResolutions(const Layout &layout, const std::vector<QSizeF> &imageSizes);
// The same for the images of a layout printed at `printDpi`, the print resolution: a photo
// by its size; a drawing that the output keeps as vectors (GridImage::keepsVectors) 0, as
// it never prints soft; another drawing `printDpi`, which it is rendered for, or less where
// that would take more than kMaxDrawingPixels (drawingRenderSize()), as a poster beyond
// 1.8 m² at 300 dpi does.
std::vector<double> imageResolutions(const Layout &layout, const std::vector<GridImage> &images,
                                     double printDpi);

// The lowest of `resolutions` above 0, as imageResolutions() gives them: what the softest
// image of a layout prints at. 0 when none has a resolution.
double lowestResolution(const std::vector<double> &resolutions);

// The resolution below which an image prints soft: `minimumDpi`, or `printDpi` when that
// is lower, since nothing prints finer than the print resolution anyway.
int softResolutionLimit(int minimumDpi, int printDpi);

// Whether a resolution from imageResolutions() is below `limit`, compared as whole dpi,
// the way summaries show it. An image without a resolution is not soft.
bool isSoft(double dpi, int limit);

// The images whose resolution is below `limit`, in order.
std::vector<int> softImages(const std::vector<double> &resolutions, int limit);

} // namespace pk::core
