// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "core/preset.h"

#include <QByteArray>
#include <QSizeF>
#include <QString>

#include <map>

namespace pk::render {

// Which outputs keep a drawing (render/drawing.h) as vectors and which render it as large
// as the print resolution needs. keepsVectors() is the one place that decides: printImages()
// hands out a VectorPicture by it, and the window, the command line and batches name a
// drawing as vectors, sharp at any size, or give the resolution it is rendered at, by it.
// See docs/adr/0005-vector-sources.md.

// Where sheets go, as far as it decides how drawings print.
enum class Output {
    RgbPdf,  // exportPdf() without a converter
    CmykPdf, // exportPdf() with one: a PDF/X-4 for a press
    Printer, // renderLayout() on a printer
};

// The PDF that `colour` asks for: a CMYK or an RGB one.
Output pdfOutput(const core::ColourSettings &colour);

// What of a drawing's file decides whether an output can keep its vectors, read with
// drawingVectors().
struct DrawingVectors
{
    bool pdfPage = false; // a page of a PDF file; otherwise an SVG drawing (isPdfPage())
    // Whether an output can keep its vectors at all: an SVG drawing that Qt SVG draws
    // wholly as vectors (not svgNeedsPixels()), a PDF page that qpdf reads at the size Qt
    // PDF gives (pdfPageSize()), so that the two agree on what the page shows; never a PDF
    // page in a build without qpdf. False for a file that is no drawing or cannot be read.
    bool canKeep = false;
    // Whether such a PDF page can go into a CMYK PDF/X-4 as it is, its colours unchanged
    // (checkPdfPageForCmyk()): it paints only in CMYK, grey, ICC-based, CIE-based and spot
    // colours, none built on DeviceRGB, and holds nothing else PDF/X-4 refuses.
    bool cmyk = false;
    // The spot colours that page defines (PdfCmykCheck::spots). A PDF/X-4 defines each
    // once, so printImages() renders a page that defines one otherwise than a page before
    // it in the same PDF; this rule alone, which looks at one drawing, does not know.
    std::map<QByteArray, QByteArray> spots;
};

// Whether the picture at `path` is a page of a PDF file, by its name.
bool isPdfPage(const QString &path);

// Reads what decides it from the drawing at `path`, a page of a PDF file as
// "file.pdf#page=2". `natural` is its natural size as loadDrawing() gives it, read from
// the file when empty.
DrawingVectors drawingVectors(const QString &path, QSizeF natural = {});

// Whether `output` keeps the drawing that `drawing` describes, with `tones`, as vectors,
// rather than rendering it as large as the print resolution needs
// (core::drawingRenderSize()). Tones that are not neutral change pixels; a PDF/X-4 converts
// pixels into the press's CMYK (docs/adr/0003-colour-management.md) and keeps only PDF pages
// that pass into it as they are (DrawingVectors::cmyk); Qt cannot paint a PDF page, which
// qpdf places into PDFs only.
bool keepsVectors(const DrawingVectors &drawing, const core::ImageTones &tones, Output output);

// Whether `output` keeps the picture at `path` as vectors, if it is a drawing whose file
// allows it: what keepsVectors() says without reading the file. False for other pictures.
bool mayKeepVectors(const QString &path, const core::ImageTones &tones, Output output);

// keepsVectors() for the picture at `path`, which reads its file only when mayKeepVectors().
bool keepsVectors(const QString &path, const core::ImageTones &tones, Output output);

} // namespace pk::render
