// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"

#include <QImage>
#include <QPageLayout>
#include <QString>

#include <functional>

class QPagedPaintDevice;
class QPainter;

namespace bb::render {

// Hands out the image a placement refers to. Any resolution works, because a
// placement's source is a share of the image, so the screen can use small copies.
// A null image leaves that placement empty.
using ImageSource = std::function<QImage(int index)>;

// The image for index 0 and nothing else: posters and single photos.
ImageSource singleImage(const QImage &image);

// Paints one sheet. Contract: the painter works in points with the origin in the
// top-left corner of the sheet. Returns false when an image was missing.
bool paintSheet(QPainter &painter, const core::Sheet &sheet, const ImageSource &images);

// Called with the index of each sheet before it is painted; false stops the rendering.
using SheetProgress = std::function<bool(int sheet)>;

// Page layout for the sheet's size and orientation, in full-page mode, so the
// painter origin is the corner of the paper on printers as well.
QPageLayout pageLayoutFor(const core::Sheet &sheet);

// Renders every sheet of the layout as one page of device (QPdfWriter, QPrinter),
// setting the device's page layout to each sheet. Fails when an image is missing or
// `progress` stops it.
bool renderLayout(QPagedPaintDevice &device, const core::Layout &layout,
                  const ImageSource &images, QString *error = nullptr,
                  const SheetProgress &progress = {});

// Writes the layout as a PDF with exact page, trim and bleed boxes (writePageBoxes()).
// A file left unfinished is removed.
bool exportPdf(const QString &path, const core::Layout &layout, const ImageSource &images,
               QString *error = nullptr, const SheetProgress &progress = {});

} // namespace bb::render
