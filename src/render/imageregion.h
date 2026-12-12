// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>
#include <QRect>
#include <QSize>
#include <QString>

namespace pk::render {

// Reading part of a picture file, smaller, without holding the whole picture in memory
// where the format allows: JPEG (Qt's reader cuts and scales it as it decodes), PNG (row by
// row, unless interlaced) and TIFF (strip by strip or tile by tile, unless it is CMYK, turned
// by its orientation tag or of samples libtiff cannot turn into RGB). Other files are
// decoded whole and then cut, as Qt reads them.

// Whether readImageRegion() reads `path` without decoding all of it at once.
bool readsRegions(const QString &path);

// The part `region` of the picture at `path`, in pixels of the picture as shown (with its
// EXIF orientation), cut to the picture and scaled down smoothly to `size`, or as large as
// it is when `size` is empty or larger. Opaque pictures come back as Format_RGB32 or
// Format_Grayscale8 (a CMYK JPEG as Format_CMYK8888), others as
// Format_ARGB32_Premultiplied, each in the colour space of the file. A null image, and the
// error, when the file cannot be read or the region holds none of the picture. Safe to
// call from any thread.
QImage readImageRegion(const QString &path, const QRect &region, QSize size = {},
                       QString *error = nullptr);

} // namespace pk::render
