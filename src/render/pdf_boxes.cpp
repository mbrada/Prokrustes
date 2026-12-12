// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/pdf_boxes.h"

#ifdef PK_WITH_QPDF
#include <QCoreApplication>
#include <QFile>
#include <QSaveFile>

#include <qpdf/Buffer.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <algorithm>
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
};

void setBoxes(QPDFPageObjectHelper &page, const core::Sheet &sheet)
{
    QPDFObjectHandle object = page.getObjectHandle();
    PageSpace space;
    space.top = page.getMediaBox().getArrayAsRectangle().ury;
    // Not const: qpdf before 11 has no const accessors.
    if (QPDFObjectHandle unit = object.getKey("/UserUnit"); unit.isNumber())
        space.userUnit = unit.getNumericValue();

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

// A box of a page as a rectangle in user space, whichever corners the PDF gives.
QRectF boxRect(QPDFObjectHandle box)
{
    const Rectangle r = box.getArrayAsRectangle();
    return QRectF(QPointF(std::min(r.llx, r.urx), std::min(r.lly, r.ury)),
                  QPointF(std::max(r.llx, r.urx), std::max(r.lly, r.ury)));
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
        QPDFObjectHandle mediaBox = helper.getAttribute("/MediaBox", false);
        if (!trimBox.isRectangle() || !mediaBox.isRectangle())
            return std::nullopt;
        // What is shown, and rendered: the CropBox within the MediaBox.
        QRectF shown = boxRect(mediaBox);
        if (QPDFObjectHandle cropBox = helper.getAttribute("/CropBox", false);
            cropBox.isRectangle())
            shown = shown.intersected(boxRect(cropBox));
        const QRectF trim = boxRect(trimBox).intersected(shown);
        if (shown.isEmpty() || trim.isEmpty())
            return std::nullopt;
        // User space has y up; shares have it down from the top.
        const QRectF share((trim.left() - shown.left()) / shown.width(),
                           (shown.bottom() - trim.bottom()) / shown.height(),
                           trim.width() / shown.width(), trim.height() / shown.height());
        constexpr double kWhole = 1e-4;
        if (share.width() > 1.0 - kWhole && share.height() > 1.0 - kWhole)
            return std::nullopt;
        int degrees = 0;
        if (QPDFObjectHandle rotate = helper.getAttribute("/Rotate", false); rotate.isInteger())
            degrees = static_cast<int>(rotate.getIntValue());
        return turnedShare(share, degrees);
    } catch (const std::exception &) {
        return std::nullopt;
    }
}

bool writePageBoxes(const QString &path, const core::Layout &layout, QString *error, bool cmyk)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };

    // Read it all first: the file is replaced below, which an open file would block on
    // Windows.
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(file.errorString());
    const QByteArray data = file.readAll();
    file.close();

    try {
        QPDF pdf;
        pdf.setSuppressWarnings(true);
        pdf.processMemoryFile(path.toUtf8().constData(), data.constData(),
                              static_cast<size_t>(data.size()));
        std::vector<QPDFPageObjectHelper> pages = QPDFPageDocumentHelper(pdf).getAllPages();
        if (pages.size() != layout.sheets.size())
            return fail(Tr::tr("The PDF has %1 pages instead of %2.")
                            .arg(pages.size())
                            .arg(layout.sheets.size()));
        for (size_t i = 0; i < pages.size(); ++i) {
            setBoxes(pages[i], layout.sheets[i]);
            if (cmyk)
                useCmykForRgb(pages[i]);
        }

        QPDFWriter writer(pdf);
        // PDF/X-4 predates the preference, and a press prints both sides its own way.
        if (layout.duplex && !cmyk)
            setDuplex(pdf, writer, *layout.duplex);
        writer.setOutputMemory();
        writer.write();
        // A std::shared_ptr, or a PointerHolder before qpdf 11.
        const auto buffer = writer.getBufferSharedPointer();

        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly))
            return fail(out.errorString());
        out.write(reinterpret_cast<const char *>(buffer->getBuffer()),
                  static_cast<qint64>(buffer->getSize()));
        if (!out.commit())
            return fail(out.errorString());
    } catch (const std::exception &e) {
        return fail(Tr::tr("Cannot set the page boxes: %1").arg(QString::fromUtf8(e.what())));
    }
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

bool writePageBoxes(const QString &, const core::Layout &, QString *, bool)
{
    return true;
}

#endif // PK_WITH_QPDF

} // namespace pk::render
