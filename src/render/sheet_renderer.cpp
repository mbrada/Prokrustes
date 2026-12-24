// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/sheet_renderer.h"

#include "core/adjust.h"
#include "core/marks.h"
#include "core/units.h"
#include "render/pdf_boxes.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QList>
#include <QPagedPaintDevice>
#include <QPainter>
#include <QPdfOutputIntent>
#include <QPdfWriter>
#include <QStringList>
#include <QTransform>
#include <QUrl>

#include <algorithm>
#include <vector>

namespace pk::render {
namespace {

constexpr double kMarkWidthPt = 0.25;
constexpr double kGuideWidthPt = 0.6;
constexpr int kPdfResolution = 1200;

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::render)
};

// QFont sizes are applied at the device resolution, but the painter is already
// scaled to points; compensate so the text really is `points` tall.
qreal fontSizeFor(const QPainter &painter, qreal points)
{
    const QPaintDevice *device = painter.device();
    const int dpi = device ? device->logicalDpiY() : static_cast<int>(core::kPointsPerInch);
    return points * core::kPointsPerInch / dpi;
}

QList<QLineF> toList(const std::vector<QLineF> &lines)
{
    return QList<QLineF>(lines.begin(), lines.end());
}

// Crop marks and cut lines: thin and solid, since anything wider would show on the
// edge of a cut piece.
void drawHairlines(QPainter &painter, const std::vector<QLineF> &lines, const QColor &colour)
{
    if (lines.empty())
        return;
    QPen pen(colour, kMarkWidthPt);
    pen.setCapStyle(Qt::FlatCap);
    painter.setPen(pen);
    painter.drawLines(toList(lines));
}

// A circle with a cross through it, for lining up separations on a press.
void drawRegistrationMarks(QPainter &painter, const std::vector<QPointF> &centres,
                           const QColor &colour)
{
    if (centres.empty())
        return;
    const double radius = core::kRegistrationMarkRadius;
    const double inner = radius * 0.6;
    painter.setPen(QPen(colour, kMarkWidthPt));
    painter.setBrush(Qt::NoBrush);
    for (const QPointF &c : centres) {
        painter.drawEllipse(c, inner, inner);
        painter.drawLine(QPointF(c.x() - radius, c.y()), QPointF(c.x() + radius, c.y()));
        painter.drawLine(QPointF(c.x(), c.y() - radius), QPointF(c.x(), c.y() + radius));
    }
}

// Dashed, with white underneath, so guides stay visible on dark images.
void drawGuides(QPainter &painter, const std::vector<QLineF> &guides,
                const SheetColours &colours)
{
    if (guides.empty())
        return;
    const QList<QLineF> lines = toList(guides);
    painter.setPen(QPen(colours.paper, kGuideWidthPt));
    painter.drawLines(lines);
    painter.setPen(QPen(colours.ink, kGuideWidthPt, Qt::DashLine));
    painter.drawLines(lines);
}

// Labels over a picture get a patch of paper behind them, a quarter of their size wider.
void drawLabels(QPainter &painter, const std::vector<core::SheetLabel> &labels,
                const SheetColours &colours)
{
    if (labels.empty())
        return;
    QFont font = painter.font();
    for (const core::SheetLabel &label : labels) {
        font.setPointSizeF(fontSizeFor(painter, label.fontSize));
        painter.setFont(font);
        // Measured before the painter's scale, which fontSizeFor() makes points.
        const QFontMetricsF metrics(font, painter.device());
        QStringList lines = label.text.split(u'\n');
        for (QString &line : lines)
            line = metrics.elidedText(line, Qt::ElideMiddle, label.box.width());
        const QString text = lines.join(u'\n');
        const int flags = static_cast<int>(label.alignment);
        if (label.onPicture) {
            const double pad = label.fontSize * 0.25;
            const QRectF behind = painter.boundingRect(label.box, flags, text)
                                      .adjusted(-pad, -pad / 2.0, pad, pad / 2.0);
            painter.setPen(Qt::NoPen);
            painter.setBrush(colours.paper);
            painter.drawRect(behind);
            painter.setBrush(Qt::NoBrush);
        }
        painter.setPen(colours.ink);
        painter.drawText(label.box, flags, text);
    }
}

// The colour text is drawn in: its own, black as ink and white as the paper, or the ink
// it names.
QColor textColour(const core::PictureText &text, const SheetColours &colours)
{
    if (!text.colour)
        return text.ink == core::TextInk::White ? colours.paper : colours.ink;
    const quint32 rgb = *text.colour & 0xffffffU;
    if (rgb == 0x000000)
        return colours.ink;
    if (rgb == 0xffffff)
        return colours.paper;
    const QColor colour = QColor::fromRgb(static_cast<QRgb>(rgb) | 0xff000000U);
    return colours.convert ? colours.convert(colour) : colour;
}

// The size, from `points` down, at which the lines of `text` fit into `box`: as they are
// for TextFit::Shrink, broken between words for TextFit::Wrap. `font` is `points` large.
double fittedSize(const QPainter &painter, QFont font, const QStringList &lines,
                  const QString &text, const QSizeF &box, core::TextFit fit, double points)
{
    const auto fits = [&](double size) {
        font.setPointSizeF(fontSizeFor(painter, size));
        // Measured before the painter's scale, which fontSizeFor() makes points.
        const QFontMetricsF metrics(font, painter.device());
        if (fit == core::TextFit::Wrap) {
            const QRectF needed = metrics.boundingRect(QRectF(QPointF(), box),
                                                       Qt::TextWordWrap, text);
            return needed.width() <= box.width() + 1e-6 && needed.height() <= box.height() + 1e-6;
        }
        double widest = 0.0;
        for (const QString &line : lines)
            widest = std::max(widest, metrics.horizontalAdvance(line));
        return widest <= box.width()
               && metrics.height() * static_cast<double>(lines.size()) <= box.height();
    };
    if (fits(points))
        return points;
    if (fit == core::TextFit::Shrink) {
        // Lines keep their shape at any size: one measurement says how much smaller.
        font.setPointSizeF(fontSizeFor(painter, points));
        const QFontMetricsF metrics(font, painter.device());
        double widest = 0.0;
        for (const QString &line : lines)
            widest = std::max(widest, metrics.horizontalAdvance(line));
        const double tall = metrics.height() * static_cast<double>(lines.size());
        if (widest <= 0.0 || tall <= 0.0)
            return points;
        return points * std::min(box.width() / widest, box.height() / tall);
    }
    // Wrapped lines break anew at each size: halve the range a dozen times.
    double low = 0.0;
    double high = points;
    for (int i = 0; i < 12; ++i) {
        const double middle = (low + high) / 2.0;
        (fits(middle) ? low : high) = middle;
    }
    return std::max(low, points / 100.0);
}

// Text over a picture, turned with it and never past its trim. Black on paper gets a patch
// of paper behind it, as labels on pictures do; text of no given size fills its box.
void drawPictureTexts(QPainter &painter, const std::vector<core::PictureText> &texts,
                      const SheetColours &colours)
{
    for (const core::PictureText &text : texts) {
        if (text.text.isEmpty() || text.size.isEmpty())
            continue;
        painter.save();
        painter.setClipRect(text.clip, Qt::IntersectClip);
        painter.translate(text.centre);
        painter.rotate(text.angle);
        painter.setOpacity(text.opacity);
        QFont font = painter.font();
        if (!text.family.isEmpty())
            font.setFamily(text.family);
        font.setBold(text.bold);
        font.setItalic(text.italic);
        QStringList lines = text.text.split(u'\n');
        double points = text.fontSize;
        if (points <= 0.0) {
            // Measured at 100 points, before the painter's scale, then scaled to the box.
            constexpr double kMeasured = 100.0;
            font.setPointSizeF(fontSizeFor(painter, kMeasured));
            const QFontMetricsF metrics(font, painter.device());
            double widest = 0.0;
            for (const QString &line : lines)
                widest = std::max(widest, metrics.horizontalAdvance(line));
            const double tall = metrics.height() * static_cast<double>(lines.size());
            if (widest <= 0.0 || tall <= 0.0) {
                painter.restore();
                continue;
            }
            points = kMeasured * std::min(text.size.width() / widest, text.size.height() / tall);
        } else if (text.fit == core::TextFit::Shrink || text.fit == core::TextFit::Wrap) {
            points = fittedSize(painter, font, lines, text.text, text.size, text.fit, points);
        }
        font.setPointSizeF(fontSizeFor(painter, points));
        painter.setFont(font);
        const QFontMetricsF metrics(font, painter.device());
        const QRectF box(QPointF(-text.size.width() / 2.0, -text.size.height() / 2.0), text.size);
        int flags = static_cast<int>(text.alignment);
        if (text.fit == core::TextFit::Elide) {
            for (QString &line : lines)
                line = metrics.elidedText(line, Qt::ElideMiddle, text.size.width());
        } else if (text.fit == core::TextFit::Wrap) {
            flags |= Qt::TextWordWrap;
        } else if (text.fit == core::TextFit::Clip) {
            painter.setClipRect(box, Qt::IntersectClip);
        }
        const QString shown = lines.join(u'\n');
        if (!text.colour && text.ink == core::TextInk::BlackOnPaper) {
            const double pad = points * 0.25;
            const QRectF behind =
                painter.boundingRect(box, flags, shown).adjusted(-pad, -pad / 2.0, pad, pad / 2.0);
            painter.setPen(Qt::NoPen);
            painter.setBrush(colours.paper);
            painter.drawRect(behind);
            painter.setBrush(Qt::NoBrush);
        }
        painter.setPen(textColour(text, colours));
        painter.drawText(box, flags, shown);
        painter.restore();
    }
}

// The printing condition of a PDF/X file, with the profile embedded.
QPdfOutputIntent outputIntent(const OutputProfile &profile)
{
    QPdfOutputIntent intent;
    intent.setOutputConditionIdentifier(profile.identifier);
    intent.setOutputCondition(profile.condition);
    if (!profile.registry.isEmpty())
        intent.setRegistryName(QUrl(profile.registry));
    intent.setOutputProfile(QColorSpace::fromIccProfile(profile.icc));
    return intent;
}

// Draws the share `pixels` of the image straightened by `degrees` into `frame`: the image
// turned about its centre, with the frame as the window onto it.
void drawStraightened(QPainter &painter, const QRectF &frame, const QImage &image,
                      const QRectF &pixels, QSizeF straightened, double degrees)
{
    // The image's pixels to those of the straightened image.
    QTransform turn;
    turn.translate(straightened.width() / 2.0, straightened.height() / 2.0);
    turn.rotate(degrees);
    turn.translate(-image.width() / 2.0, -image.height() / 2.0);
    // Only the part of the image the frame shows, and a pixel around it for smoothing, so
    // that a PDF holds no more of it than it needs.
    const QRectF part = turn.inverted()
                            .mapRect(pixels)
                            .adjusted(-1.0, -1.0, 1.0, 1.0)
                            .intersected(QRectF(QPointF(), image.size()));
    painter.save();
    painter.setClipRect(frame, Qt::IntersectClip);
    painter.translate(frame.topLeft());
    painter.scale(frame.width() / pixels.width(), frame.height() / pixels.height());
    painter.translate(-pixels.topLeft());
    painter.setTransform(turn, true);
    painter.drawImage(part, image, part);
    painter.restore();
}

void drawPlacement(QPainter &painter, const core::Placement &placement, const PicturePart &part)
{
    const QImage &image = part.image;
    const QRectF &share = placement.source;
    // The whole picture at the resolution of the part; a straightened placement gets the
    // whole picture.
    const QSizeF scaled(image.width() / part.share.width(), image.height() / part.share.height());
    const QSizeF whole = core::straightenedSize(scaled, placement.straighten);
    const QRectF pixels((share.x() - part.share.x()) * whole.width(),
                        (share.y() - part.share.y()) * whole.height(),
                        share.width() * whole.width(), share.height() * whole.height());
    const QRectF target = placement.drawn();
    const int turns = core::normalizedTurns(placement.quarterTurns);
    // Draw upright into a frame turned back by the same amount, then mirror it about its
    // middle and turn it into place.
    const QSizeF size = core::turnedSize(target.size(), turns);
    painter.save();
    painter.translate(target.center());
    painter.rotate(90.0 * turns);
    if (!placement.mirror.isNone())
        painter.scale(placement.mirror.horizontal ? -1.0 : 1.0,
                      placement.mirror.vertical ? -1.0 : 1.0);
    const QRectF frame(QPointF(-size.width() / 2.0, -size.height() / 2.0), size);
    if (placement.straighten == 0.0)
        painter.drawImage(frame, image, pixels);
    else
        drawStraightened(painter, frame, image, pixels, whole, placement.straighten);
    painter.restore();
}

} // namespace

QStringList missingFontFamilies(const std::vector<core::PictureText> &texts)
{
    QStringList missing;
    for (const core::PictureText &text : texts) {
        if (!text.family.isEmpty() && !missing.contains(text.family)
            && !QFontDatabase::hasFamily(text.family)) {
            missing << text.family;
        }
    }
    return missing;
}

QStringList missingFontFamilies(const core::FieldSettings &fields)
{
    std::vector<core::PictureText> texts;
    for (const core::TextField &field : fields.fields) {
        core::PictureText text;
        text.family = field.family;
        texts.push_back(text);
    }
    return missingFontFamilies(texts);
}

ImageSource singleImage(const QImage &image)
{
    return [image](int index) { return index == 0 ? image : QImage(); };
}

PartSource wholePictures(const ImageSource &images)
{
    return [images](const core::Placement &placement) {
        return PicturePart{images ? images(placement.image) : QImage()};
    };
}

QImage straightenedImage(const QImage &image, double degrees)
{
    if (image.isNull() || degrees == 0.0)
        return image;
    const QSizeF size = core::straightenedSize(QSizeF(image.size()), degrees);
    QImage result(std::max(1, qRound(size.width())), std::max(1, qRound(size.height())),
                  image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied
                                          : QImage::Format_RGB32);
    result.fill(Qt::white);
    core::Placement placement;
    placement.source = QRectF(0.0, 0.0, 1.0, 1.0);
    placement.trim = QRectF(QPointF(), QSizeF(result.size()));
    placement.straighten = degrees;
    QPainter painter(&result);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    drawPlacement(painter, placement, PicturePart{image});
    return result;
}

QImage turnedImage(const QImage &image, int quarterTurns, const core::Mirror &mirror)
{
    const int turns = core::normalizedTurns(quarterTurns);
    if (image.isNull() || (turns == 0 && mirror.isNone()))
        return image;
    QTransform transform;
    transform.rotate(90.0 * turns);
    transform.scale(mirror.horizontal ? -1.0 : 1.0, mirror.vertical ? -1.0 : 1.0);
    return image.transformed(transform);
}

namespace {

// Receives the pages of PDF files that the output puts into the PDF itself (exportPdf()).
using PdfPageSink = std::function<void(const PlacedPdfPage &page)>;

// paintSheet(), handing pages of PDF files to `pdfPages` when given, instead of rendering
// them.
bool paintSheetWith(QPainter &painter, const core::Sheet &sheet, const PartSource &parts,
                    const SheetColours &colours, const PdfPageSink &pdfPages)
{
    bool complete = true;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    for (const core::Placement &placement : sheet.placements) {
        PicturePart part = parts ? parts(placement) : PicturePart{};
        if (part.vector) {
            const VectorPicture &picture = *part.vector;
            if (!picture.isPdfPage()) {
                complete = drawSvgPicture(painter, placement, picture, colours.paper) && complete;
                continue;
            }
            if (pdfPages) {
                pdfPages({0, picture.file, picture.page, picture.size, placement.drawn(),
                          pictureTransform(placement, picture.size)});
                continue;
            }
            // Qt cannot paint the vectors of a PDF page: rendered, for printers.
            part.image = picture.raster ? picture.raster() : QImage();
            part.share = QRectF(0.0, 0.0, 1.0, 1.0);
        }
        if (part.image.isNull() || part.share.isEmpty()) {
            complete = false;
            continue;
        }
        drawPlacement(painter, placement, part);
    }
    drawPictureTexts(painter, sheet.texts, colours);
    drawHairlines(painter, sheet.cutLines, colours.marks);
    drawGuides(painter, sheet.guides, colours);
    drawHairlines(painter, sheet.cropMarks, colours.marks);
    drawRegistrationMarks(painter, sheet.registrationMarks, colours.marks);
    drawLabels(painter, sheet.labels, colours);

    painter.restore();
    return complete;
}

} // namespace

bool paintSheet(QPainter &painter, const core::Sheet &sheet, const PartSource &parts,
                const SheetColours &colours)
{
    return paintSheetWith(painter, sheet, parts, colours, {});
}

bool paintSheet(QPainter &painter, const core::Sheet &sheet, const ImageSource &images,
                const SheetColours &colours)
{
    return paintSheet(painter, sheet, wholePictures(images), colours);
}

QPageLayout pageLayoutFor(const core::Sheet &sheet)
{
    const QSizeF size = sheet.size;
    const QSizeF portrait(std::min(size.width(), size.height()),
                          std::max(size.width(), size.height()));
    // FuzzyMatch turns 595.28 x 841.89 pt back into a named A4, which printers prefer.
    const QPageSize pageSize(portrait, QPageSize::Point, QString(), QPageSize::FuzzyMatch);
    QPageLayout layout(pageSize,
                       size.width() > size.height() ? QPageLayout::Landscape
                                                    : QPageLayout::Portrait,
                       QMarginsF(), QPageLayout::Point);
    layout.setMode(QPageLayout::FullPageMode);
    return layout;
}

bool renderLayout(QPagedPaintDevice &device, const core::Layout &layout,
                  const ImageSource &images, QString *error, const SheetProgress &progress,
                  const SheetColours &colours)
{
    return renderLayout(device, layout, wholePictures(images), error, progress, colours);
}

namespace {

// renderLayout(), collecting the pages of PDF files in `pdfPages` when given.
bool renderSheets(QPagedPaintDevice &device, const core::Layout &layout, const PartSource &parts,
                  QString *error, const SheetProgress &progress, const SheetColours &colours,
                  std::vector<PlacedPdfPage> *pdfPages)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (!layout.isValid())
        return fail(layout.error);
    if (layout.sheets.empty())
        return fail(Tr::tr("There is nothing to render."));

    QPageLayout pageLayout = pageLayoutFor(layout.sheets.front());
    if (!device.setPageLayout(pageLayout))
        return fail(Tr::tr("The output device does not accept the page size."));

    QPainter painter;
    if (!painter.begin(&device))
        return fail(Tr::tr("Cannot start writing to the output device."));
    const auto abort = [&](const QString &message) {
        painter.end();
        return fail(message);
    };

    const qreal scaleX = device.logicalDpiX() / core::kPointsPerInch;
    const qreal scaleY = device.logicalDpiY() / core::kPointsPerInch;
    for (int i = 0; i < layout.sheetCount(); ++i) {
        const core::Sheet &sheet = layout.sheets[static_cast<size_t>(i)];
        if (progress && !progress(i))
            return abort(Tr::tr("Stopped before sheet %1.").arg(i + 1));
        if (i > 0) {
            // A new page size applies from the next page on.
            const QPageLayout next = pageLayoutFor(sheet);
            if (!next.isEquivalentTo(pageLayout)) {
                if (!device.setPageLayout(next))
                    return abort(Tr::tr("The output device cannot change the page size "
                                    "between pages."));
                pageLayout = next;
            }
            if (!device.newPage())
                return abort(Tr::tr("Cannot start a new page."));
        }
        painter.resetTransform();
        painter.scale(scaleX, scaleY);
        PdfPageSink sink;
        if (pdfPages) {
            sink = [pdfPages, i](const PlacedPdfPage &page) {
                pdfPages->push_back(page);
                pdfPages->back().sheet = i;
            };
        }
        if (!paintSheetWith(painter, sheet, parts, colours, sink))
            return abort(Tr::tr("An image for sheet %1 is missing.").arg(i + 1));
    }
    if (!painter.end())
        return fail(Tr::tr("Writing to the output device failed."));
    return true;
}

} // namespace

bool renderLayout(QPagedPaintDevice &device, const core::Layout &layout,
                  const PartSource &parts, QString *error, const SheetProgress &progress,
                  const SheetColours &colours)
{
    return renderSheets(device, layout, parts, error, progress, colours, nullptr);
}

bool exportPdf(const QString &path, const core::Layout &layout, const ImageSource &images,
               const ColourConverter &cmyk, QString *error, const SheetProgress &progress)
{
    return exportPdf(path, layout, wholePictures(images), cmyk, error, progress);
}

bool exportPdf(const QString &path, const core::Layout &layout, const PartSource &parts,
               const ColourConverter &cmyk, QString *error, const SheetProgress &progress)
{
    const bool isCmyk = cmyk.isValid();
    const bool placesPages = canWritePageBoxes();
    // Pictures already in the output profile come back from toCmyk() as they are, and so
    // do the PDF pages that printImages() found can pass into a PDF/X-4 unchanged
    // (VectorPicture::cmyk), which stay vectors. Other drawings are rendered and converted
    // like any other picture.
    const PartSource pictures =
        isCmyk ? PartSource([parts, cmyk, placesPages](const core::Placement &placement) {
            PicturePart part = parts ? parts(placement) : PicturePart{};
            if (part.vector && part.vector->isPdfPage() && part.vector->cmyk && placesPages)
                return part;
            if (part.vector) {
                part.image = part.vector->raster ? part.vector->raster() : QImage();
                part.share = QRectF(0.0, 0.0, 1.0, 1.0);
                part.vector.reset();
            }
            part.image = cmyk.toCmyk(part.image);
            return part;
        })
               : parts;
    // The vectors of PDF pages: qpdf puts them in once Qt has written the file.
    std::vector<PlacedPdfPage> pdfPages;
    bool rendered = false;
    {
        // The writer finishes the file when it goes out of scope.
        QPdfWriter writer(path);
        writer.setResolution(kPdfResolution);
        writer.setCreator(QStringLiteral("Prokrustes " PROKRUSTES_VERSION));
        writer.setTitle(QFileInfo(path).completeBaseName());
        if (isCmyk) {
            writer.setPdfVersion(QPagedPaintDevice::PdfVersion_X4);
            writer.setColorModel(QPdfWriter::ColorModel::CMYK);
            writer.setOutputIntent(outputIntent(cmyk.settings().profile));
        }
        rendered = renderSheets(writer, layout, pictures, error, progress,
                                isCmyk ? SheetColours::cmyk(cmyk) : SheetColours::rgb(),
                                placesPages ? &pdfPages : nullptr);
    }
    if (!rendered || !writePageBoxes(path, layout, error, isCmyk, pdfPages)) {
        QFile::remove(path);
        return false;
    }
    return true;
}

} // namespace pk::render
