// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/fields.h"
#include "core/layout.h"
#include "render/colour.h"
#include "render/vectorpicture.h"

#include <QColor>
#include <QImage>
#include <QPageLayout>
#include <QRectF>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <vector>

class QPagedPaintDevice;
class QPainter;

namespace pk::render {

// Hands out the image a placement refers to. Any resolution works, because a
// placement's source is a share of the image, so the screen can use small copies.
// A null image leaves that placement empty.
using ImageSource = std::function<QImage(int index)>;

// The image for index 0 and nothing else: posters and single photos.
ImageSource singleImage(const QImage &image);

// Part of a picture for drawing: `image` shows the share `share` (0..1) of the whole
// picture as stored, at any resolution. A source of whole pictures leaves the share whole.
// A drawing comes as `vector` instead, without pixels: the renderer draws an SVG drawing
// as vectors on any painter, and a PDF page in RGB PDFs and, when VectorPicture::cmyk says
// it may, in CMYK ones (exportPdf()); elsewhere it renders the drawing with
// VectorPicture::raster.
struct PicturePart
{
    QImage image;
    QRectF share = QRectF(0.0, 0.0, 1.0, 1.0);
    std::shared_ptr<const VectorPicture> vector = nullptr;

    // Whether there is nothing to draw: neither pixels nor a drawing.
    bool isNull() const { return image.isNull() && !vector; }
};

// Hands out what a placement shows: its whole picture, or a part of it that holds at
// least Placement::source, with a pixel or two around it for smoothing; the whole picture
// for a straightened placement. Printing reads only such a part of a large picture
// (printImages()). A null part (PicturePart::isNull()) leaves the placement empty.
using PartSource = std::function<PicturePart(const core::Placement &placement)>;

// Each placement's whole picture from `images`.
PartSource wholePictures(const ImageSource &images);

// `image` straightened by `degrees` the way placements draw it, at the size
// core::straightenedSize() gives, for showing it whole; printing turns the image as it
// draws instead.
QImage straightenedImage(const QImage &image, double degrees);

// `image` mirrored, then turned clockwise by quarter turns, as placements draw it.
QImage turnedImage(const QImage &image, int quarterTurns, const core::Mirror &mirror);

// The colours of everything on a sheet besides the pictures.
struct SheetColours
{
    QColor marks = Qt::black; // crop marks, cut lines and registration marks
    QColor ink = Qt::black;   // labels, guides and black text on pictures
    QColor paper = Qt::white; // under guides and labels, so they show on dark pictures, and
                              // white text on pictures
    // Text of any other colour (core::PictureText::colour) in the colours of the output,
    // such as ColourConverter::toCmyk() for a press; none leaves it as it is.
    std::function<QColor(const QColor &)> convert;

    // Plain black, for screens, printers and RGB PDFs.
    static SheetColours rgb() { return {}; }
    // For a press: marks in registration colour (100 % of each ink), so they appear on
    // every printing plate, and text in black ink only. Other colours of text go through
    // `converter`.
    static SheetColours cmyk(const ColourConverter &converter = {})
    {
        SheetColours colours;
        colours.marks = QColor::fromCmykF(1, 1, 1, 1);
        colours.ink = QColor::fromCmykF(0, 0, 0, 1);
        colours.paper = QColor::fromCmykF(0, 0, 0, 0);
        if (converter.isValid())
            colours.convert = [converter](const QColor &colour) {
                return converter.toCmyk(colour);
            };
        return colours;
    }
};

// The families of fonts that `texts` ask for that this computer does not have: the text
// is printed in a default font instead. Each once, in order.
QStringList missingFontFamilies(const std::vector<core::PictureText> &texts);
// The same for the fields of a preset.
QStringList missingFontFamilies(const core::FieldSettings &fields);

// Paints one sheet. Contract: the painter works in points with the origin in the
// top-left corner of the sheet. Returns false when an image was missing.
bool paintSheet(QPainter &painter, const core::Sheet &sheet, const PartSource &parts,
                const SheetColours &colours = {});
bool paintSheet(QPainter &painter, const core::Sheet &sheet, const ImageSource &images,
                const SheetColours &colours = {});

// Called with the index of each sheet before it is painted; false stops the rendering.
using SheetProgress = std::function<bool(int sheet)>;

// Page layout for the sheet's size and orientation, in full-page mode, so the
// painter origin is the corner of the paper on printers as well.
QPageLayout pageLayoutFor(const core::Sheet &sheet);

// Renders every sheet of the layout as one page of device (QPdfWriter, QPrinter),
// setting the device's page layout to each sheet. Fails when an image is missing or
// `progress` stops it.
bool renderLayout(QPagedPaintDevice &device, const core::Layout &layout,
                  const PartSource &parts, QString *error = nullptr,
                  const SheetProgress &progress = {}, const SheetColours &colours = {});
bool renderLayout(QPagedPaintDevice &device, const core::Layout &layout,
                  const ImageSource &images, QString *error = nullptr,
                  const SheetProgress &progress = {}, const SheetColours &colours = {});

// Writes the layout as a PDF with exact page, trim and bleed boxes (writePageBoxes()).
// With a valid `cmyk` converter (pdfConverter()) the PDF is PDF/X-4 for a press: pictures
// in the converter's CMYK, its profile as the output intent, and marks in registration
// colour. Pictures the image source hands out in RGB are converted sheet by sheet, drawings
// rendered first, except PDF pages that pass into a PDF/X-4 unchanged (VectorPicture::cmyk),
// which stay vectors with their colours as they are; printImages() with cmykConversion()
// converts each picture only once and finds those pages. Without, it is an RGB PDF, in
// which drawings stay vectors: SVG drawings as Qt SVG draws them, and pages of PDF files.
// Pages go in as form XObjects that qpdf puts under the rest of the sheet (without qpdf
// they are rendered). A file left unfinished is removed.
bool exportPdf(const QString &path, const core::Layout &layout, const PartSource &parts,
               const ColourConverter &cmyk = {}, QString *error = nullptr,
               const SheetProgress &progress = {});
bool exportPdf(const QString &path, const core::Layout &layout, const ImageSource &images,
               const ColourConverter &cmyk = {}, QString *error = nullptr,
               const SheetProgress &progress = {});

} // namespace pk::render
