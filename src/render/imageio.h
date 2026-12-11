// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>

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

// The size of an image in pixels with its EXIF orientation applied, from the file's
// header where it has one. An invalid size, and the error, when the file cannot be read.
QSize readImageSize(const QString &path, QString *error = nullptr);

// Loads an image with its EXIF orientation applied. Posters need big sources,
// so Qt's default 256 MiB allocation limit is raised.
QImage loadImage(const QString &path, QString *error = nullptr);

// Loads an image with its EXIF orientation applied, decoded at a reduced size where
// the format can (JPEG) and scaled down otherwise, but never smaller than `minimum`
// (in pixels, after the orientation) nor larger than the file. An empty `minimum`
// loads the whole image.
QImage loadImageForPrint(const QString &path, QSizeF minimum, QString *error = nullptr);

// The files in `folder` that look like images Qt can read, by their suffix, in natural
// order: "2.jpg" before "10.jpg". Not recursive.
QStringList imageFilesIn(const QString &folder);

// Natural order of file names, the same under every locale: runs of ASCII digits compare
// by their value, other characters one by one with case folded. Names equal that way
// fall back to plain comparison, so "img01" comes before "img1" and "IMG" before "img".
bool naturalLess(QStringView a, QStringView b);

// Downscaled copy for the screen. Rendering maps any image onto the poster size,
// so a preview copy gives the same layout without resampling the original on
// every repaint.
QImage makePreviewImage(const QImage &image, int maxSide = 2048);

} // namespace bb::render
