// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "core/layout.h"
#include "render/colour.h"
#include "render/sheet_renderer.h"

#include <QStringList>

#include <vector>

namespace pk::render {

// The image files of `paths` by index, for printing `layout` at `dpi`, the preset's
// LayoutPreset::printDpi. Each is loaded only as large as its placements need at that
// resolution (a 9 × 13 cm print at 300 dpi needs about 1063 × 1535 px, not the 24 Mpx a
// camera takes) and never larger than it is; the last `cached` of them stay in memory
// for further sheets. A file that cannot be read gives a null image. Each image gets
// the tones of its index in `tones` (withTones()), when there is one, and then `convert`,
// when given; the cache keeps the result. Copies of the source share the cache and may be
// called from any thread.
ImageSource printImages(const QStringList &paths, const core::Layout &layout, double dpi,
                        int cached = 2, const ImageConversion &convert = {},
                        const std::vector<core::ImageTones> &tones = {});

} // namespace pk::render
