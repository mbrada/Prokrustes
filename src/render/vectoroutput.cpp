// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/vectoroutput.h"

#include "render/drawing.h"
#include "render/imageio.h"
#include "render/pdf_pages.h"
#include "render/vectorpicture.h"

#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <optional>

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
        return false;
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
    return isVectorSource(path) && keepsVectors(best, tones, output);
}

bool keepsVectors(const QString &path, const core::ImageTones &tones, Output output)
{
    return mayKeepVectors(path, tones, output) && keepsVectors(drawingVectors(path), tones, output);
}

} // namespace pk::render
