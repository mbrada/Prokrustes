// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"
#include "core/sheet.h"

#include <QMarginsF>
#include <QSizeF>

// Printing on a printer, as opposed to writing a PDF.
namespace bb::core {

// The margins of a sheet of `orientation` on a printer that cannot print within `hardware`
// of the paper's edges: on each side the larger of `margin` and the printer's. `hardware`
// is given for the paper upright (portrait), as it feeds. Drivers differ in which way they
// turn landscape sheets, so a landscape sheet's sides take the larger of the two upright
// sides that may end up there.
QMarginsF printerMargins(const QMarginsF &hardware, Orientation orientation, double margin);

// The side of the square on a calibration page for `paperSize`: 100 mm, or 50 mm on paper
// too small for it; 0 when neither fits with its scale and text.
double calibrationSquareSide(QSizeF paperSize);

// A page that shows whether a printer prints at actual size: a square of
// calibrationSquareSide() in the middle of the paper, a millimetre scale along its top
// and left edges, a title and how to read it. Too small paper gives a layout with an
// error.
Layout calibrationLayout(QSizeF paperSize);

} // namespace bb::core
