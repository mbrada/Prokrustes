// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"
#include "render/vectorpicture.h"

#include <QRectF>
#include <QString>

#include <optional>
#include <vector>

namespace pk::render {

// Whether this build writes page boxes: it needs the qpdf library (PK_WITH_QPDF).
bool canWritePageBoxes();

// Rewrites the PDF at `path`, written by QPdfWriter from `layout`, with exact page
// boxes: the MediaBox the sheet's size to the hundredth of a point, and TrimBox and
// BleedBox where the sheet has them. QPdfWriter rounds the MediaBox to whole points
// and writes the TrimBox equal to it; see docs/adr/0002-pdf-page-boxes.md.
// With `cmyk` it also turns the DeviceRGB colour space that QPdfWriter selects at the
// start of every page, and never paints with in its CMYK colour model, into DeviceCMYK,
// so a PDF/X file for a press holds no RGB at all (docs/adr/0003-colour-management.md).
// An RGB PDF of a layout printed on both sides (Layout::duplex) asks viewers to print it
// so, turning the paper over on the layout's edge (/Duplex, PDF 1.7).
// The pages of PDF files in `pdfPages` go under what QPdfWriter drew on their sheets, as
// vectors (render/pdf_pages.h).
// Without qpdf it leaves the file as it is and succeeds.
bool writePageBoxes(const QString &path, const core::Layout &layout, QString *error = nullptr,
                    bool cmyk = false, const std::vector<PlacedPdfPage> &pdfPages = {});

// The TrimBox of page `page` (from 1) of the PDF file at `path`: where a document exported
// with a bleed is cut. As a share (0..1, y down) of the page as it is shown and rendered,
// the CropBox within the MediaBox turned by the page's /Rotate. nullopt when the page has
// no TrimBox smaller than that, the file cannot be read, or this build has no qpdf.
std::optional<QRectF> pdfTrimShare(const QString &path, int page);

} // namespace pk::render
