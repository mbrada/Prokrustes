// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "core/layout.h"
#include "render/colour.h"
#include "render/sheet_renderer.h"
#include "render/vectoroutput.h"

#include <QStringList>

#include <vector>

namespace pk::render {

// A picture that takes more than this to read at the size printing needs, counting the
// decoder's own copy, is read in parts.
inline constexpr qint64 kWholePictureBytes = qint64(256) * 1024 * 1024;

// The image files of `paths` by index, for printing `layout` at `dpi`, the preset's
// LayoutPreset::printDpi. Each is loaded only as large as its placements need at that
// resolution (a 9 × 13 cm print at 300 dpi needs about 1063 × 1535 px, not the 24 Mpx a
// camera takes) and never larger than it is. A picture that would take more than
// `wholeLimit` bytes to read at that size, in a file readImageRegion() reads in parts, is
// read only as far as each placement needs it: a band right across it, holding the rows
// of the placement, which also serves the placements beside it (a row of poster sheets),
// or just the placement's part when even the band would be too large. A straightened placement
// gets its whole picture. The last `cached` pictures or parts stay in memory for further
// sheets. A file that cannot be read gives a null image. Each image gets the tones of its
// index in `tones` (withTones()), when there is one, and then `convert` with its index,
// when given, each part of a picture read in parts alike; the cache keeps the result. A
// drawing comes as a VectorPicture without pixels where `output` keeps its vectors
// (keepsVectors()), a CMYK PDF whenever there is a `convert`; there, a PDF page that defines
// a spot colour otherwise than a page handed out before it is rendered, as a PDF/X-4 defines
// each spot colour once (spotColoursAgree()). VectorPicture::raster renders a drawing
// through the cache. Other drawings are rendered as large as the print needs
// (core::drawingRenderSize()).
// Copies of the source share the cache and may be called from any thread.
PartSource printImages(const QStringList &paths, const core::Layout &layout, double dpi,
                       int cached = 2, const ImageConversion &convert = {},
                       const std::vector<core::ImageTones> &tones = {},
                       qint64 wholeLimit = kWholePictureBytes, Output output = Output::RgbPdf);

} // namespace pk::render
