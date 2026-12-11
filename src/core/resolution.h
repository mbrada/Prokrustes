// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"

#include <QSizeF>

namespace bb::core {

// The print resolution (LayoutPreset::printDpi) images are prepared for when printed or
// exported: a larger image is loaded only as large as that resolution needs, a smaller
// one as it is. 300 dpi is plenty for photo paper; posters seen from afar need less.
inline constexpr int kDefaultPrintDpi = 300;
inline constexpr int kMinPrintDpi = 50;
inline constexpr int kMaxPrintDpi = 2400;

// The resolution, in dots per inch, at which `placement` prints an image of `imageSize`
// (as loaded, in pixels): the lower of across and down.
double placementDpi(const Placement &placement, QSizeF imageSize);

// The size of the whole image (as loaded, in pixels) with which `placement` prints at
// `dpi`; it has the shape of the image.
QSizeF pixelsNeeded(const Placement &placement, double dpi);

} // namespace bb::core
