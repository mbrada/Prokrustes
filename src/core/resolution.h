// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"

#include <QSizeF>

namespace bb::core {

// The resolution photos are prepared for when printed: plenty for photo paper.
inline constexpr double kPrintDpi = 300.0;

// The resolution, in dots per inch, at which `placement` prints an image of `imageSize`
// (as loaded, in pixels): the lower of across and down.
double placementDpi(const Placement &placement, QSizeF imageSize);

// The size of the whole image (as loaded, in pixels) with which `placement` prints at
// `dpi`; it has the shape of the image.
QSizeF pixelsNeeded(const Placement &placement, double dpi = kPrintDpi);

} // namespace bb::core
