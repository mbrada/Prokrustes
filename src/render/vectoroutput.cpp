// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/vectoroutput.h"

#include "render/drawing.h"
#include "render/imageio.h"
#include "render/pdf_cmyk.h"
#include "render/pdf_pages.h"
#include "render/vectorpicture.h"

#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace pk::render {
namespace {

// Whether a size qpdf gives for a PDF page is the one Qt PDF gives, to the precision Qt
// PDF reads it with.
bool sameSize(QSizeF a, QSizeF b)
{
    const auto near = [](double x, double y) {
        return std::abs(x - y) <= std::max(0.01, 1e-4 * std::max(x, y));
    };
    return near(a.width(), b.width()) && near(a.height(), b.height());
}

} // namespace

Output pdfOutput(const core::ColourSettings &colour)
{
    return colour.cmyk ? Output::CmykPdf : Output::RgbPdf;
}

bool isPdfPage(const QString &path)
{
    return QFileInfo(splitSource(path).file).suffix().compare(u"pdf", Qt::CaseInsensitive) == 0;
}

DrawingVectors drawingVectors(const QString &path, QSizeF natural)
{
    DrawingVectors drawing;
    if (!isVectorSource(path))
        return drawing;
    const SourceFile source = splitSource(path);
    drawing.pdfPage = isPdfPage(path);
    const int page = drawing.pdfPage ? std::max(source.page, 1) : 1;
    if (natural.isEmpty()) {
        const Drawing loaded = loadDrawing(source.file, page);
        if (!loaded.isValid())
            return drawing;
        natural = loaded.size;
    }
    if (drawing.pdfPage) {
        const std::optional<QSizeF> shown = pdfPageSize(source.file, page);
        drawing.canKeep = shown && sameSize(*shown, natural);
        if (drawing.canKeep) {
            PdfCmykCheck check = checkPdfPageForCmyk(source.file, page);
            drawing.cmyk = check.passes();
            drawing.spots = std::move(check.spots);
        }
    } else {
        drawing.canKeep = !svgNeedsPixels(source.file);
    }
    return drawing;
}

bool keepsVectors(const DrawingVectors &drawing, const core::ImageTones &tones, Output output)
{
    if (!drawing.canKeep || !tones.isNeutral())
        return false;
    switch (output) {
    case Output::RgbPdf:
        // A PDF page that qpdf reads goes in as a form XObject (exportPdf()).
        return true;
    case Output::CmykPdf:
        // A PDF page whose colours a PDF/X-4 takes as they are; SVG drawings, whose colours
        // are RGB, are rendered and converted.
        return drawing.pdfPage && drawing.cmyk;
    case Output::Printer:
        return !drawing.pdfPage;
    }
    return false;
}

bool mayKeepVectors(const QString &path, const core::ImageTones &tones, Output output)
{
    DrawingVectors best;
    best.pdfPage = isPdfPage(path);
    best.canKeep = true;
    best.cmyk = true;
    return isVectorSource(path) && keepsVectors(best, tones, output);
}

bool keepsVectors(const QString &path, const core::ImageTones &tones, Output output)
{
    return mayKeepVectors(path, tones, output) && keepsVectors(drawingVectors(path), tones, output);
}

} // namespace pk::render
