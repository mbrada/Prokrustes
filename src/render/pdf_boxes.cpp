// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/pdf_boxes.h"

#ifdef PK_WITH_QPDF
#include "render/pdf_pages.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QTemporaryFile>
#include <QTransform>

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <exception>
#endif

namespace pk::render {

#ifdef PK_WITH_QPDF

namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::render)
};

using Rectangle = QPDFObjectHandle::Rectangle;

// Sheet coordinates (points, y down from the top-left corner) in the PDF's user space.
// QPdfWriter flips y against the height of the MediaBox it wrote, which is rounded to
// whole points, so the sheet lies between `top - height` and `top`, not from 0.
struct PageSpace
{
    double top = 0.0;
    double userUnit = 1.0; // points per unit; above 1 only on very large pages

    Rectangle map(const QRectF &r) const
    {
        return {r.left() / userUnit, top - r.bottom() / userUnit, r.right() / userUnit,
                top - r.top() / userUnit};
    }

    QTransform toUser() const
    {
        return QTransform(1.0 / userUnit, 0.0, 0.0, -1.0 / userUnit, 0.0, top);
    }
};

// The page's space as QPdfWriter wrote it, before its boxes change.
PageSpace pageSpace(QPDFPageObjectHelper &page)
{
    PageSpace space;
    space.top = page.getMediaBox().getArrayAsRectangle().ury;
    // Not const: qpdf before 11 has no const accessors.
    if (QPDFObjectHandle unit = page.getObjectHandle().getKey("/UserUnit"); unit.isNumber())
        space.userUnit = unit.getNumericValue();
    return space;
}

void setBoxes(QPDFPageObjectHelper &page, const core::Sheet &sheet, const PageSpace &space)
{
    QPDFObjectHandle object = page.getObjectHandle();
    const QRectF whole(QPointF(0.0, 0.0), sheet.size);
    const Rectangle media = space.map(whole);
    object.replaceKey("/MediaBox", QPDFObjectHandle::newArray(media));
    if (object.hasKey("/CropBox"))
        object.replaceKey("/CropBox", QPDFObjectHandle::newArray(media));

    // TrimBox within BleedBox within MediaBox, as PDF requires.
    const QRectF trim = sheet.trimBox.isEmpty() ? whole : sheet.trimBox.intersected(whole);
    object.replaceKey("/TrimBox", QPDFObjectHandle::newArray(space.map(trim)));
    if (sheet.bleedBox.isEmpty()) {
        object.removeKey("/BleedBox");
    } else {
        const QRectF bleed = sheet.bleedBox.united(trim).intersected(whole);
        object.replaceKey("/BleedBox", QPDFObjectHandle::newArray(space.map(bleed)));
    }
}

// QPdfWriter's page resources name DeviceRGB "/CSp" and a pattern on it "/PCSp", and
// every page starts by selecting "/CSp"; in the CMYK colour model nothing paints in it.
void useCmykForRgb(QPDFPageObjectHelper &page)
{
    QPDFObjectHandle resources = page.getAttribute("/Resources", false);
    if (!resources.isDictionary())
        return;
    QPDFObjectHandle spaces = resources.getKey("/ColorSpace");
    if (!spaces.isDictionary())
        return;
    if (spaces.getKey("/CSp").isNameAndEquals("/DeviceRGB"))
        spaces.replaceKey("/CSp", QPDFObjectHandle::newName("/DeviceCMYK"));
    QPDFObjectHandle pattern = spaces.getKey("/PCSp");
    if (pattern.isArray() && pattern.getArrayNItems() == 2
        && pattern.getArrayItem(1).isNameAndEquals("/DeviceRGB"))
        pattern.setArrayItem(1, QPDFObjectHandle::newName("/DeviceCMYK"));
}

// Asks PDF viewers to print the document on both sides of the paper, turning it over on
// `flip`: /Duplex in the viewer preferences, from PDF 1.7.
void setDuplex(QPDF &pdf, QPDFWriter &writer, core::DuplexFlip flip)
{
    QPDFObjectHandle root = pdf.getRoot();
    QPDFObjectHandle preferences = root.getKey("/ViewerPreferences");
    if (!preferences.isDictionary())
        preferences = QPDFObjectHandle::newDictionary();
    preferences.replaceKey("/Duplex", QPDFObjectHandle::newName(
                                          flip == core::DuplexFlip::LongEdge
                                              ? "/DuplexFlipLongEdge"
                                              : "/DuplexFlipShortEdge"));
    root.replaceKey("/ViewerPreferences", preferences);
    writer.setMinimumPDFVersion("1.7");
}

// `share` (0..1, y down) of a page turned `degrees` clockwise, as it is shown.
QRectF turnedShare(const QRectF &share, int degrees)
{
    const double x = share.x();
    const double y = share.y();
    const double w = share.width();
    const double h = share.height();
    switch ((degrees % 360 + 360) % 360) {
    case 90:
        return QRectF(1.0 - y - h, x, h, w);
    case 180:
        return QRectF(1.0 - x - w, 1.0 - y - h, w, h);
    case 270:
        return QRectF(y, 1.0 - x - w, h, w);
    default:
        return share;
    }
}

} // namespace

bool canWritePageBoxes()
{
    return true;
}

std::optional<QRectF> pdfTrimShare(const QString &path, int page)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || page < 1)
        return std::nullopt;
    // Mapped, so that only the parts qpdf reads come from the disk.
    const qint64 size = file.size();
    QByteArray copy;
    const char *data = reinterpret_cast<const char *>(file.map(0, size));
    if (!data) {
        copy = file.readAll();
        data = copy.constData();
    }
    try {
        QPDF pdf;
        pdf.setSuppressWarnings(true);
        pdf.processMemoryFile(path.toUtf8().constData(), data, static_cast<size_t>(size));
        std::vector<QPDFPageObjectHelper> pages = QPDFPageDocumentHelper(pdf).getAllPages();
        if (static_cast<size_t>(page) > pages.size())
            return std::nullopt;
        QPDFPageObjectHelper &helper = pages[static_cast<size_t>(page - 1)];
        // Not const: qpdf before 11 has no const accessors.
        QPDFObjectHandle object = helper.getObjectHandle();
        QPDFObjectHandle trimBox = object.getKey("/TrimBox");
        if (!trimBox.isRectangle())
            return std::nullopt;
        // What is shown, and rendered: the CropBox within the MediaBox.
        const QRectF shown = pdfShownBox(helper);
        const QRectF trim = pdfBoxRect(trimBox).intersected(shown);
        if (shown.isEmpty() || trim.isEmpty())
            return std::nullopt;
        // User space has y up; shares have it down from the top.
        const QRectF share((trim.left() - shown.left()) / shown.width(),
                           (shown.bottom() - trim.bottom()) / shown.height(),
                           trim.width() / shown.width(), trim.height() / shown.height());
        constexpr double kWhole = 1e-4;
        if (share.width() > 1.0 - kWhole && share.height() > 1.0 - kWhole)
            return std::nullopt;
        return turnedShare(share, pdfPageRotation(helper));
    } catch (const std::exception &) {
        return std::nullopt;
    }
}

bool writePageBoxes(const QString &path, const core::Layout &layout, QString *error, bool cmyk,
                    const std::vector<PlacedPdfPage> &pdfPages)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };

    // qpdf reads the file from the disk and writes the finished one beside it, so that
    // neither has to fit in memory, however large the pictures in it; the finished file
    // then takes the place of the first.
    QString finished;
    {
        QTemporaryFile file(QFileInfo(path).absoluteDir().filePath(QStringLiteral("XXXXXX.pdf")));
        file.setAutoRemove(false);
        if (!file.open())
            return fail(file.errorString());
        finished = file.fileName();
    }
    auto removeFinished = qScopeGuard([&finished] { QFile::remove(finished); });
    // qpdf keeps the names as they are given, to the end.
    const QByteArray from = qpdfFileName(path);
    const QByteArray to = qpdfFileName(finished);
    try {
        // Both files are closed when the QPDF object goes.
        QPDF pdf;
        pdf.setSuppressWarnings(true);
        pdf.processFile(from.constData());
        std::vector<QPDFPageObjectHelper> pages = QPDFPageDocumentHelper(pdf).getAllPages();
        if (pages.size() != layout.sheets.size())
            return fail(Tr::tr("The PDF has %1 pages instead of %2.")
                            .arg(pages.size())
                            .arg(layout.sheets.size()));
        std::vector<std::vector<const PlacedPdfPage *>> placed(pages.size());
        for (const PlacedPdfPage &page : pdfPages) {
            if (page.sheet >= 0 && static_cast<size_t>(page.sheet) < placed.size())
                placed[static_cast<size_t>(page.sheet)].push_back(&page);
        }
        // The files of the pages placed stay open until the writer below has finished.
        PdfPageUnderlay underlay(pdf);
        for (size_t i = 0; i < pages.size(); ++i) {
            const PageSpace space = pageSpace(pages[i]);
            setBoxes(pages[i], layout.sheets[i], space);
            if (cmyk)
                useCmykForRgb(pages[i]);
            underlay.place(pages[i], space.toUser(), placed[i]);
        }

        QPDFWriter writer(pdf, to.constData());
        // PDF/X-4 predates the preference, and a press prints both sides its own way.
        if (layout.duplex && !cmyk)
            setDuplex(pdf, writer, *layout.duplex);
        writer.write();
    } catch (const PdfPageError &e) {
        return fail(QString::fromUtf8(e.what()));
    } catch (const std::exception &e) {
        return fail(Tr::tr("Cannot set the page boxes: %1").arg(QString::fromUtf8(e.what())));
    }
    QFile replaced(path);
    if (!replaced.remove())
        return fail(replaced.errorString());
    QFile file(finished);
    if (!file.rename(path))
        return fail(file.errorString());
    removeFinished.dismiss();
    return true;
}

#else // PK_WITH_QPDF

bool canWritePageBoxes()
{
    return false;
}

std::optional<QRectF> pdfTrimShare(const QString &, int)
{
    return std::nullopt;
}

bool writePageBoxes(const QString &, const core::Layout &, QString *, bool,
                    const std::vector<PlacedPdfPage> &)
{
    return true;
}

#endif // PK_WITH_QPDF

} // namespace pk::render
