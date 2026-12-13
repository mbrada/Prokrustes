// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <functional>

namespace pk::render {

// Drawings as pictures: pages of PDF files and SVG files. They have no pixels of their
// own, so they are rendered as large as the print needs and stay sharp at any size, where
// the output does not keep them as vectors (render/vectorpicture.h).

// Drawings are rendered at most this large: 256 megapixels, 1 GiB in memory, enough for a
// poster of 1.8 m² at 300 dpi. A larger print gets a lower resolution. Drawings printed as
// vectors are not rendered, and have no such limit.
inline constexpr double kMaxDrawingPixels = 256.0 * 1024 * 1024;

// Whether this build reads PDF files: that needs Qt PDF (the PK_WITH_QTPDF option).
bool canReadPdf();

// The suffixes of the drawings this build reads, in lower case: "pdf" when it reads PDF
// files, "svg" and "svgz".
QStringList drawingSuffixes();

// Whether `file` is a drawing this build reads, by its suffix.
bool isDrawingFile(const QString &file);

// A drawing as loadDrawing() read it.
struct Drawing
{
    QSizeF size;  // in points for a PDF page, in CSS pixels for SVG; gives the shape
    int pages = 0; // the pages of a PDF file; 1 for SVG
    QImage image; // the rendering, on white paper; null when none was asked for
    QString error; // why the file, the page or the rendering failed

    bool isValid() const { return error.isEmpty() && !size.isEmpty(); }
};

// Reads page `page` (from 1) of a PDF file, or an SVG file (page 1), and renders it at the
// size `renderSize` gives for its natural size, when given and that size is not empty.
// The file is opened once. Safe to call from any thread.
Drawing loadDrawing(const QString &file, int page,
                    const std::function<QSize(QSizeF natural)> &renderSize = {});

// The size to render a drawing of `natural` size at so that it is at least `minimum`
// (in pixels) in both directions, keeping its shape, but at most kMaxDrawingPixels. An
// empty `minimum` gives the natural size.
QSize drawingRenderSize(QSizeF natural, QSizeF minimum);

} // namespace pk::render
