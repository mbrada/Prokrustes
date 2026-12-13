// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "render/vectoroutput.h"

#include <QDate>
#include <QImage>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <optional>

namespace pk::render {

// The path of a picture names an image file, an SVG drawing, or one page of a PDF file:
// "poster.pdf#page=2", numbered from 1 to 999999 as in the "#page=" PDF viewers
// understand. A PDF named without a page stands for its first page. The functions below
// take either.

// A path split into the file and the page.
struct SourceFile
{
    QString file;
    int page = 0; // from 1; 0 when the path names no page
};

SourceFile splitSource(const QString &path);
// "poster.pdf#page=2"; just the file for a page below 1.
QString pageSource(const QString &file, int page);

// The name to show: "poster.pdf, page 2", or the file's name.
QString sourceName(const QString &path);
// The file's name without its suffix, and a page after a dash: "poster-2". For the names
// of files written from it.
QString sourceBaseName(const QString &path);

// Whether the picture is a drawing (render/drawing.h), which renders sharp at any size,
// so that its resolution never limits a print.
bool isVectorSource(const QString &path);

// Where a page of a PDF exported with a bleed is cut, its TrimBox, as a share (0..1) of
// the page: the crop such a picture starts with, so that it is cut there and the bleed
// comes from the artwork beyond. nullopt for anything else (pdfTrimShare()).
std::optional<QRectF> sourceTrim(const QString &path);

// `paths` with each PDF file of several pages replaced by one path for each page, in
// order. Every other path stays as it is, one that cannot be read too, so that it can say
// why when it is loaded.
QStringList expandSources(const QStringList &paths);

struct ImagePreview
{
    QImage thumbnail; // at most maxSide on its longer side, EXIF orientation applied
    QSize pixelSize;  // size of the full image, EXIF orientation applied; of a drawing,
                      // its natural size (drawing.h), which gives its shape
    QString error;    // set when the file cannot be read as an image
    bool vector = false;    // a drawing, sharp at any size where it stays vectors
    DrawingVectors vectors; // of a drawing, which outputs can keep it as vectors
    int pages = 0;       // the pages of the PDF file it is in; 0 for other files
    QRectF trim; // of a PDF page exported with a bleed, where it is cut (sourceTrim())
    QDate taken; // the day a photo was taken, from its EXIF data (photoTakenOn())
};

// Reads a thumbnail. Formats that can decode at a reduced size (JPEG) do so,
// which keeps previews of large photos fast; drawings are rendered at that size.
// Safe to call from any thread.
ImagePreview loadImagePreview(const QString &path, int maxSide);

// The size of an image in pixels with its EXIF orientation applied, from the file's
// header where it has one; of a drawing, its natural size. An invalid size, and the
// error, when the file cannot be read.
QSize readImageSize(const QString &path, QString *error = nullptr);

// Loads an image with its EXIF orientation applied, a drawing at its natural size. Posters
// need big sources, so Qt's default 256 MiB allocation limit is raised.
QImage loadImage(const QString &path, QString *error = nullptr);

// Loads an image with its EXIF orientation applied, decoded at a reduced size where
// the format can (JPEG) and scaled down otherwise, but never smaller than `minimum`
// (in pixels, after the orientation) nor larger than the file. An empty `minimum`
// loads the whole image. A drawing is rendered at `minimum` (drawingRenderSize()),
// larger than its natural size if need be.
QImage loadImageForPrint(const QString &path, QSizeF minimum, QString *error = nullptr);

// The patterns ("*.jpg") of the files read as pictures: every image format Qt reads and
// the drawings. For file dialogs and folders.
QStringList imageFilePatterns();

// The files in `folder` that look like pictures by their suffix (imageFilePatterns()),
// in natural order: "2.jpg" before "10.jpg". Not recursive.
QStringList imageFilesIn(const QString &folder);

// Natural order of file names, the same under every locale: runs of ASCII digits compare
// by their value, other characters one by one with case folded. Names equal that way
// fall back to plain comparison, so "img01" comes before "img1" and "IMG" before "img".
bool naturalLess(QStringView a, QStringView b);

// Downscaled copy for the screen. Rendering maps any image onto the poster size,
// so a preview copy gives the same layout without resampling the original on
// every repaint.
QImage makePreviewImage(const QImage &image, int maxSide = 2048);

} // namespace pk::render
