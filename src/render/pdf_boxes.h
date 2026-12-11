// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"

#include <QString>

namespace bb::render {

// Whether this build writes page boxes: it needs the qpdf library (BB_WITH_QPDF).
bool canWritePageBoxes();

// Rewrites the PDF at `path`, written by QPdfWriter from `layout`, with exact page
// boxes: the MediaBox the sheet's size to the hundredth of a point, and TrimBox and
// BleedBox where the sheet has them. QPdfWriter rounds the MediaBox to whole points
// and writes the TrimBox equal to it; see docs/adr/0002-pdf-page-boxes.md.
// With `cmyk` it also turns the DeviceRGB colour space that QPdfWriter selects at the
// start of every page, and never paints with in its CMYK colour model, into DeviceCMYK,
// so a PDF/X file for a press holds no RGB at all (docs/adr/0003-colour-management.md).
// Without qpdf it leaves the file as it is and succeeds.
bool writePageBoxes(const QString &path, const core::Layout &layout, QString *error = nullptr,
                    bool cmyk = false);

} // namespace bb::render
