// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

#include <map>

namespace pk::render {

// Whether a page of a PDF file can go into a CMYK PDF/X-4 (ISO 15930-7) unchanged, as a
// form XObject with its colours as they are (render/pdf_pages.h), instead of being rendered
// and converted with the output profile like a picture. See
// docs/adr/0005-vector-sources.md.

// The first thing found that keeps a page out of a PDF/X-4.
enum class PdfCmykObstacle {
    None,       // the page passes
    Unreadable, // qpdf cannot read the file, the page or its content, warns while reading
                // them, or a resource the content names is missing; or this build has no qpdf
    DeviceRgb,  // the page paints, or may paint, in DeviceRGB: with rg or RG, in the colour
                // space itself, or in one built on it (an Indexed base, the alternate of a
                // spot colour, a blending space, an inline image's /RGB)
    ColourSpace, // a colour space PDF/X-4 does not take or this check does not know: an
                 // ICC profile newer than PDF 1.6 reads (above version 4.1) or not of the
                 // kind its colour space says, a spot colour of one name defined two ways
    Font,          // a font whose program is not embedded
    GraphicsState, // transfer functions, halftones, black generation, undercolour removal,
                   // or a blend mode or rendering intent PDF does not define
    OptionalContent, // layers: the output would hold them without the document's settings
    Unsupported, // PostScript, reference XObjects, OPI, alternate images, interpolated
                 // images, external streams, filters PDF does not define, BX/EX and
                 // unknown operators, JPEG 2000 without its colour space in the PDF,
                 // PDF 1.6's limits of names, strings, numbers and q nesting passed,
                 // content that draws itself, or nesting too deep
};

// What checkPdfPageForCmyk() found.
struct PdfCmykCheck
{
    PdfCmykObstacle obstacle = PdfCmykObstacle::Unreadable;
    // The spot colours (Separation colour spaces, also those of DeviceN colourants) the
    // page defines, by name: their alternate colour space and tint transform, written so
    // that two definitions compare equal when they are the same. A PDF/X-4 needs each
    // spot colour defined the same way throughout the file (spotColoursAgree()).
    std::map<QByteArray, QByteArray> spots;

    bool passes() const { return obstacle == PdfCmykObstacle::None; }
};

// Reads page `page` (from 1) of the PDF file at `path` as it would go into a PDF, with its
// annotations flattened into it as Qt PDF renders them, and looks at everything it could
// paint with: its content streams and every resource they could use, recursively (form
// XObjects, transparency groups and soft masks, tiling and shading patterns, shadings,
// images and inline images, Type 3 glyphs, fonts and graphics states). It passes when it
// paints only in DeviceCMYK, DeviceGray, ICC-based, CIE-based (CalGray, CalRGB, Lab) and
// spot colours (Separation, DeviceN) that are not built on DeviceRGB, and holds nothing
// else that would break PDF/X-4: when in doubt, it does not pass.
PdfCmykCheck checkPdfPageForCmyk(const QString &path, int page);

// Whether pages that define the spot colours `a` and `b` can go into the same PDF/X-4:
// each name they share is defined the same way in both.
bool spotColoursAgree(const std::map<QByteArray, QByteArray> &a,
                      const std::map<QByteArray, QByteArray> &b);

} // namespace pk::render
