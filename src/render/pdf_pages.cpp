// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/pdf_pages.h"

#ifdef PK_WITH_QPDF
#include "render/imageio.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>

#include <qpdf/Constants.h>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFAcroFormDocumentHelper.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>

#include <algorithm>
#include <exception>
#include <map>
#include <string>
#include <utility>
#endif

namespace pk::render {

#ifdef PK_WITH_QPDF

namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::render)
};

// A number as a content stream writes it: no exponent, no more digits than it needs.
std::string pdfNumber(double value)
{
    QString text = QString::number(value, 'f', 8);
    while (text.endsWith(u'0'))
        text.chop(1);
    if (text.endsWith(u'.'))
        text.chop(1);
    if (text == u"-0")
        text = QStringLiteral("0");
    return text.toStdString();
}

std::string pdfRectangle(const QRectF &r)
{
    return pdfNumber(r.x()) + ' ' + pdfNumber(r.y()) + ' ' + pdfNumber(r.width()) + ' '
           + pdfNumber(r.height()) + " re";
}

std::string pdfMatrix(const QTransform &m)
{
    return pdfNumber(m.m11()) + ' ' + pdfNumber(m.m12()) + ' ' + pdfNumber(m.m21()) + ' '
           + pdfNumber(m.m22()) + ' ' + pdfNumber(m.dx()) + ' ' + pdfNumber(m.dy()) + " cm";
}

// A PDF file read for its pages, and the pages already copied into the PDF being written.
struct Source
{
    QByteArray name; // as qpdf opened it
    std::unique_ptr<QPDF> pdf;
    std::vector<QPDFPageObjectHelper> pages;
    std::map<int, QPDFObjectHandle> forms; // by page number, in the PDF being written
};

} // namespace

QByteArray qpdfFileName(const QString &path)
{
#ifdef Q_OS_WIN
    return QDir::toNativeSeparators(path).toUtf8();
#else
    return QFile::encodeName(path);
#endif
}

QRectF pdfBoxRect(QPDFObjectHandle box)
{
    const QPDFObjectHandle::Rectangle r = box.getArrayAsRectangle();
    return QRectF(QPointF(std::min(r.llx, r.urx), std::min(r.lly, r.ury)),
                  QPointF(std::max(r.llx, r.urx), std::max(r.lly, r.ury)));
}

QRectF pdfShownBox(QPDFPageObjectHelper &page)
{
    QPDFObjectHandle mediaBox = page.getAttribute("/MediaBox", false);
    if (!mediaBox.isRectangle())
        return {};
    QRectF shown = pdfBoxRect(mediaBox);
    if (QPDFObjectHandle cropBox = page.getAttribute("/CropBox", false); cropBox.isRectangle())
        shown = shown.intersected(pdfBoxRect(cropBox));
    return shown;
}

int pdfPageRotation(QPDFPageObjectHelper &page)
{
    QPDFObjectHandle rotate = page.getAttribute("/Rotate", false);
    if (rotate.isInteger())
        return normalizedPageRotation(rotate.getIntValue());
    if (rotate.isNumber())
        return normalizedPageRotation(static_cast<long long>(rotate.getNumericValue()));
    return 0;
}

void readPdfForPlacing(QPDF &pdf, const char *name)
{
    pdf.setSuppressWarnings(true);
    pdf.processFile(name);
    // What qpdf repairs in the file's structure, such as a damaged cross-reference table or
    // a page without resources, it writes out sound; only what it warns of from here on
    // stays for checkPdfPageForCmyk() to see.
    QPDFPageDocumentHelper(pdf).getAllPages();
    pdf.getWarnings();
    // Annotations belong on paper, as Qt PDF renders them: into the content of their
    // pages, before anything is copied. A page whose annotations do not flatten shows
    // without them.
    try {
        QPDFAcroFormDocumentHelper(pdf).generateAppearancesIfNeeded();
        QPDFPageDocumentHelper(pdf).flattenAnnotations(0, an_invisible | an_hidden | an_no_view);
    } catch (const std::exception &) {
    }
}

std::optional<QSizeF> pdfPageSize(const QString &path, int page)
{
    if (page < 1)
        return std::nullopt;
    try {
        const QByteArray name = qpdfFileName(path);
        QPDF pdf;
        pdf.setSuppressWarnings(true);
        pdf.processFile(name.constData());
        std::vector<QPDFPageObjectHelper> pages = QPDFPageDocumentHelper(pdf).getAllPages();
        if (static_cast<size_t>(page) > pages.size())
            return std::nullopt;
        QPDFPageObjectHelper &helper = pages[static_cast<size_t>(page - 1)];
        const QRectF shown = pdfShownBox(helper);
        if (shown.isEmpty())
            return std::nullopt;
        return pdfPageRotation(helper) % 180 != 0 ? shown.size().transposed() : shown.size();
    } catch (const std::exception &) {
        return std::nullopt;
    }
}

struct PdfPageUnderlay::Private
{
    QPDF &pdf;
    std::map<QString, Source> sources; // by file

    Source &source(const QString &file)
    {
        if (const auto found = sources.find(file); found != sources.end())
            return found->second;
        Source opened;
        opened.name = qpdfFileName(file);
        opened.pdf = std::make_unique<QPDF>();
        readPdfForPlacing(*opened.pdf, opened.name.constData());
        opened.pages = QPDFPageDocumentHelper(*opened.pdf).getAllPages();
        return sources.emplace(file, std::move(opened)).first->second;
    }

    // The page as a form XObject in the PDF being written, copied once however often it is
    // placed, and the box it shows and its turn, which place it.
    QPDFObjectHandle form(const PlacedPdfPage &placed, QRectF &shown, int &rotate)
    {
        Source &from = source(placed.file);
        if (placed.page < 1 || static_cast<size_t>(placed.page) > from.pages.size())
            throw std::runtime_error("no such page");
        QPDFPageObjectHelper &page = from.pages[static_cast<size_t>(placed.page - 1)];
        shown = pdfShownBox(page);
        rotate = pdfPageRotation(page);
        if (shown.isEmpty())
            throw std::runtime_error("the page has no size");
        if (const auto found = from.forms.find(placed.page); found != from.forms.end())
            return found->second;
        // The page's own user space, turned and placed by the matrix in the content, and
        // all it shows, bleed included: qpdf would cut it to the TrimBox.
        QPDFObjectHandle foreign = page.getFormXObjectForPage(false);
        foreign.getDict().replaceKey(
            "/BBox", QPDFObjectHandle::newArray(QPDFObjectHandle::Rectangle(
                         shown.left(), shown.top(), shown.right(), shown.bottom())));
        QPDFObjectHandle copied = pdf.copyForeignObject(foreign);
        from.forms.emplace(placed.page, copied);
        return copied;
    }
};

PdfPageUnderlay::PdfPageUnderlay(QPDF &pdf)
    : d(new Private{pdf, {}})
{
}

PdfPageUnderlay::~PdfPageUnderlay() = default;

void PdfPageUnderlay::place(QPDFPageObjectHelper &page, const QTransform &toUser,
                            const std::vector<const PlacedPdfPage *> &placed)
{
    if (placed.empty())
        return;
    QPDFObjectHandle object = page.getObjectHandle();
    QPDFObjectHandle resources = page.getAttribute("/Resources", true);
    if (!resources.isDictionary()) {
        resources = QPDFObjectHandle::newDictionary();
        object.replaceKey("/Resources", resources);
    }
    QPDFObjectHandle xobjects = resources.getKey("/XObject");
    if (!xobjects.isDictionary()) {
        xobjects = QPDFObjectHandle::newDictionary();
        resources.replaceKey("/XObject", xobjects);
    } else if (xobjects.isIndirect()) {
        xobjects = xobjects.shallowCopy();
        resources.replaceKey("/XObject", xobjects);
    }

    std::string content;
    int suffix = 1;
    std::map<std::pair<QString, int>, std::string> names; // of the forms on this page
    for (const PlacedPdfPage *one : placed) {
        QRectF shown;
        int rotate = 0;
        QPDFObjectHandle form;
        try {
            form = d->form(*one, shown, rotate);
        } catch (const std::exception &e) {
            throw PdfPageError(Tr::tr("Cannot place %1 into the PDF: %2")
                                   .arg(sourceName(pageSource(one->file, one->page)),
                                        QString::fromUtf8(e.what()))
                                   .toStdString());
        }
        std::string &name = names[{one->file, one->page}];
        if (name.empty()) {
            name = resources.getUniqueResourceName("/Fx", suffix);
            ++suffix;
            xobjects.replaceKey(name, form);
        }
        // The page's user space to the picture, the picture to the sheet, the sheet to the
        // user space of this page.
        const QTransform matrix = pdfPageTransform(shown, rotate, one->size) * one->transform
                                  * toUser;
        const std::string clip = pdfRectangle(toUser.mapRect(one->clip));
        content += "q " + clip + " W n 1 g " + clip + " f " + pdfMatrix(matrix) + ' ' + name
                   + " Do Q\n";
    }
    // First, so that the marks, the text and every other picture lie over it.
    page.addPageContents(QPDFObjectHandle::newStream(&d->pdf, content), true);
}

#else // PK_WITH_QPDF

std::optional<QSizeF> pdfPageSize(const QString &, int)
{
    return std::nullopt;
}

#endif // PK_WITH_QPDF

} // namespace pk::render
