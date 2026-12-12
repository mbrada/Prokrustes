// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/pdf_boxes.h"

#ifdef BB_WITH_QPDF
#include <QCoreApplication>
#include <QFile>
#include <QSaveFile>

#include <qpdf/Buffer.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <exception>
#endif

namespace bb::render {

#ifdef BB_WITH_QPDF

namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(bb::render)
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

} // namespace

bool canWritePageBoxes()
{
    return true;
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

#else // BB_WITH_QPDF

bool canWritePageBoxes()
{
    return false;
}

bool writePageBoxes(const QString &, const core::Layout &, QString *, bool)
{
    return true;
}

#endif // BB_WITH_QPDF

} // namespace bb::render
