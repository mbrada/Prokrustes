// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "render/vectorpicture.h"

#include <QSizeF>
#include <QString>

#include <optional>

namespace pk::render {

// Pages of PDF files placed into a PDF as vectors, with the qpdf library: each becomes a
// form XObject under what Qt drew on the sheet. See docs/adr/0005-vector-sources.md.

// The size of page `page` (from 1) of the PDF file at `path` as shown, in points: its
// CropBox within its MediaBox, turned by its /Rotate, as qpdf reads it. A page qpdf reads
// can be placed into a PDF as vectors. nullopt when qpdf cannot read the file or the page,
// or this build has no qpdf.
std::optional<QSizeF> pdfPageSize(const QString &path, int page);

} // namespace pk::render

#ifdef PK_WITH_QPDF

#include <QByteArray>
#include <QRectF>
#include <QTransform>

#include <memory>
#include <stdexcept>
#include <vector>

class QPDF;
class QPDFObjectHandle;
class QPDFPageObjectHelper;

namespace pk::render {

// A file name as qpdf opens it: on Windows in UTF-8, which it turns into the wide name,
// elsewhere in the bytes of the local encoding.
QByteArray qpdfFileName(const QString &path);

// A box of a page as a rectangle in user space, whichever corners the PDF gives: left()
// and top() are the lowest coordinates.
QRectF pdfBoxRect(QPDFObjectHandle box);

// What a page shows, and PDF viewers render: its CropBox within its MediaBox, in user
// space. Empty when the page has no MediaBox.
QRectF pdfShownBox(QPDFPageObjectHelper &page);

// The page's /Rotate, as normalizedPageRotation() reads it.
int pdfPageRotation(QPDFPageObjectHelper &page);

// Reads the PDF file `name` (qpdfFileName(), which has to stay until `pdf` goes) into `pdf`
// for its pages to be placed: with its annotations, such as filled-in form fields,
// flattened into the content of their pages, as Qt PDF renders them; hidden ones and those
// not for viewing stay out. The warnings of repairing the file's structure are dropped, those
// of flattening kept (QPDF::anyWarnings()). Throws when the file cannot be read.
void readPdfForPlacing(QPDF &pdf, const char *name);

// Why a page of a PDF file could not be placed, in words for people.
class PdfPageError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// Puts pages of PDF files as form XObjects under the content of the pages of a PDF that
// qpdf rewrites, so that everything Qt drew stays on top. The files it reads stay open
// until it goes, which has to be after the PDF is written.
class PdfPageUnderlay
{
public:
    explicit PdfPageUnderlay(QPDF &pdf);
    ~PdfPageUnderlay();
    PdfPageUnderlay(const PdfPageUnderlay &) = delete;
    PdfPageUnderlay &operator=(const PdfPageUnderlay &) = delete;

    // Puts `placed` under the content of `page`, in that order, each clipped to its
    // rectangle and on white paper. `toUser` maps the sheet's coordinates (points, y down
    // from its top-left corner) into the page's user space. Throws PdfPageError when a
    // file or page cannot be read.
    void place(QPDFPageObjectHelper &page, const QTransform &toUser,
               const std::vector<const PlacedPdfPage *> &placed);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace pk::render

#endif // PK_WITH_QPDF
