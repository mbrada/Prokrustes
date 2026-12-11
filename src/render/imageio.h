// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>
#include <QSize>
#include <QString>

namespace bb::render {

struct ImagePreview
{
    QImage thumbnail; // at most maxSide on its longer side, EXIF orientation applied
    QSize pixelSize;  // size of the full image, EXIF orientation applied
    QString error;    // set when the file cannot be read as an image
};

// Reads a thumbnail. Formats that can decode at a reduced size (JPEG) do so,
// which keeps previews of large photos fast. Safe to call from any thread.
ImagePreview loadImagePreview(const QString &path, int maxSide);

// Loads an image with its EXIF orientation applied. Posters need big sources,
// so Qt's default 256 MiB allocation limit is raised.
QImage loadImage(const QString &path, QString *error = nullptr);

// Downscaled copy for the screen. Rendering maps any image onto the poster size,
// so a preview copy gives the same layout without resampling the original on
// every repaint.
QImage makePreviewImage(const QImage &image, int maxSide = 2048);

} // namespace bb::render
