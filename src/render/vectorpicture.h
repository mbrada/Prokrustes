// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTransform>

#include <functional>

class QPainter;

namespace pk::render {

// Drawings (render/drawing.h) printed as vectors: an SVG drawing is drawn with Qt SVG
// straight onto the output's painter, a page of a PDF file is placed into a PDF as a form
// XObject (render/pdf_pages.h): into an RGB PDF, and into a CMYK one when it can pass as it
// is (render/pdf_cmyk.h). See docs/adr/0005-vector-sources.md.

// A drawing as a picture that an output may keep as vectors.
struct VectorPicture
{
    QString file; // the SVG or PDF file
    int page = 0; // of a PDF file, from 1; 0 for an SVG drawing
    // Its natural size, which gives its shape: points of a PDF page as shown (its CropBox
    // turned by its /Rotate), CSS pixels of an SVG drawing.
    QSizeF size;
    // Renders the whole picture for an output that cannot keep its vectors; a null image
    // when that fails.
    std::function<QImage()> raster;
    // Whether the picture goes into a CMYK PDF (PDF/X-4) as it is, its colours unchanged:
    // a PDF page that checkPdfPageForCmyk() passes, handed out by printImages() with a
    // conversion to CMYK. Without, a CMYK PDF renders and converts it.
    bool cmyk = false;

    bool isPdfPage() const { return page > 0; }
};

// Maps the picture of `placement`, whole and as stored (before straightening), with y down
// from its top-left corner and `size` large, onto the sheet: the share Placement::source
// of the straightened picture fills Placement::drawn(), mirrored and turned as it says. The
// same geometry as raster pictures are drawn with.
QTransform pictureTransform(const core::Placement &placement, QSizeF size);

// Maps the user space of a PDF page (points, y up) onto the picture it shows: the box
// `shown` (its CropBox within its MediaBox, in user space, with top() the lower edge)
// turned clockwise by `rotate` degrees (its /Rotate, a multiple of 90), with y down from
// its top-left corner, scaled to `size`.
QTransform pdfPageTransform(const QRectF &shown, int rotate, QSizeF size);

// The /Rotate of a PDF page as a whole number of degrees from 0 to 270, read the way PDF
// viewers read it: whole quarter turns, any other number of degrees cut down to them.
int normalizedPageRotation(long long rotate);

// Whether Qt SVG paints part of the SVG drawing `svg` (its text) through images as fine as
// the painter's device: filters, masks, patterns and opacity, which a group needs drawn
// whole before it is laid over the rest. On a PDF writer of 1200 dpi or a printer, such
// images grow huge at print sizes, and Qt SVG leaves out those larger than 256 MB, so
// these drawings are printed rendered. Opacity is counted on any element, below 1 only.
bool svgTextNeedsPixels(const QByteArray &svg);

// svgTextNeedsPixels() for the SVG file at `path`, compressed (.svgz) or not; true when
// it cannot be read.
bool svgNeedsPixels(const QString &path);

// Draws the SVG drawing `picture` for `placement` onto `painter`, which works in points
// with the origin in the top-left corner of the sheet: within Placement::drawn(), on
// `paper` as raster drawings are. False when the file cannot be read.
bool drawSvgPicture(QPainter &painter, const core::Placement &placement,
                    const VectorPicture &picture, const QColor &paper);

// A page of a PDF file placed on a sheet as vectors, for render/pdf_pages to put into the
// finished PDF.
struct PlacedPdfPage
{
    int sheet = 0; // index of the sheet in the layout, which is the page of the PDF
    QString file;
    int page = 1;
    QSizeF size;          // VectorPicture::size
    QRectF clip;          // on the sheet: Placement::drawn(), the trim and its bleed
    QTransform transform; // the picture to the sheet: pictureTransform()
};

} // namespace pk::render
