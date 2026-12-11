// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/sheet_renderer.h"

#include "core/adjust.h"
#include "core/marks.h"
#include "core/units.h"
#include "render/pdf_boxes.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QList>
#include <QPagedPaintDevice>
#include <QPainter>
#include <QPdfWriter>
#include <QStringList>

#include <algorithm>

namespace bb::render {
namespace {

constexpr double kMarkWidthPt = 0.25;
constexpr double kGuideWidthPt = 0.6;
constexpr int kPdfResolution = 1200;

QString tr(const char *text)
{
    return QCoreApplication::translate("bb::render", text);
}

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
void drawHairlines(QPainter &painter, const std::vector<QLineF> &lines)
{
    if (lines.empty())
        return;
    QPen pen(Qt::black, kMarkWidthPt);
    pen.setCapStyle(Qt::FlatCap);
    painter.setPen(pen);
    painter.drawLines(toList(lines));
}

// A circle with a cross through it, for lining up separations on a press.
void drawRegistrationMarks(QPainter &painter, const std::vector<QPointF> &centres)
{
    if (centres.empty())
        return;
    const double radius = core::kRegistrationMarkRadius;
    const double inner = radius * 0.6;
    painter.setPen(QPen(Qt::black, kMarkWidthPt));
    painter.setBrush(Qt::NoBrush);
    for (const QPointF &c : centres) {
        painter.drawEllipse(c, inner, inner);
        painter.drawLine(QPointF(c.x() - radius, c.y()), QPointF(c.x() + radius, c.y()));
        painter.drawLine(QPointF(c.x(), c.y() - radius), QPointF(c.x(), c.y() + radius));
    }
}

// Dashed, with white underneath, so guides stay visible on dark images.
void drawGuides(QPainter &painter, const std::vector<QLineF> &guides)
{
    if (guides.empty())
        return;
    const QList<QLineF> lines = toList(guides);
    painter.setPen(QPen(Qt::white, kGuideWidthPt));
    painter.drawLines(lines);
    painter.setPen(QPen(Qt::black, kGuideWidthPt, Qt::DashLine));
    painter.drawLines(lines);
}

void drawLabels(QPainter &painter, const std::vector<core::SheetLabel> &labels)
{
    if (labels.empty())
        return;
    painter.setPen(Qt::black);
    QFont font = painter.font();
    for (const core::SheetLabel &label : labels) {
        font.setPointSizeF(fontSizeFor(painter, label.fontSize));
        painter.setFont(font);
        // Measured before the painter's scale, which fontSizeFor() makes points.
        const QFontMetricsF metrics(font, painter.device());
        QStringList lines = label.text.split(u'\n');
        for (QString &line : lines)
            line = metrics.elidedText(line, Qt::ElideMiddle, label.box.width());
        painter.drawText(label.box, static_cast<int>(label.alignment), lines.join(u'\n'));
    }
}

void drawPlacement(QPainter &painter, const core::Placement &placement, const QImage &image)
{
    const QRectF &share = placement.source;
    const QRectF pixels(share.x() * image.width(), share.y() * image.height(),
                        share.width() * image.width(), share.height() * image.height());
    const QRectF target = placement.drawn();
    const int turns = core::normalizedTurns(placement.quarterTurns);
    if (turns == 0) {
        painter.drawImage(target, image, pixels);
        return;
    }
    // Draw upright into a frame turned back by the same amount, then turn it into place.
    const QSizeF size = core::turnedSize(target.size(), turns);
    painter.save();
    painter.translate(target.center());
    painter.rotate(90.0 * turns);
    painter.drawImage(QRectF(QPointF(-size.width() / 2.0, -size.height() / 2.0), size), image,
                      pixels);
    painter.restore();
}

} // namespace

ImageSource singleImage(const QImage &image)
{
    return [image](int index) { return index == 0 ? image : QImage(); };
}

bool paintSheet(QPainter &painter, const core::Sheet &sheet, const ImageSource &images)
{
    bool complete = true;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    for (const core::Placement &placement : sheet.placements) {
        const QImage image = images ? images(placement.image) : QImage();
        if (image.isNull()) {
            complete = false;
            continue;
        }
        drawPlacement(painter, placement, image);
    }
    drawHairlines(painter, sheet.cutLines);
    drawGuides(painter, sheet.guides);
    drawHairlines(painter, sheet.cropMarks);
    drawRegistrationMarks(painter, sheet.registrationMarks);
    drawLabels(painter, sheet.labels);

    painter.restore();
    return complete;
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
                  const ImageSource &images, QString *error, const SheetProgress &progress)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (!layout.isValid())
        return fail(layout.error);
    if (layout.sheets.empty())
        return fail(tr("There is nothing to render."));

    QPageLayout pageLayout = pageLayoutFor(layout.sheets.front());
    if (!device.setPageLayout(pageLayout))
        return fail(tr("The output device does not accept the page size."));

    QPainter painter;
    if (!painter.begin(&device))
        return fail(tr("Cannot start writing to the output device."));
    const auto abort = [&](const QString &message) {
        painter.end();
        return fail(message);
    };

    const qreal scaleX = device.logicalDpiX() / core::kPointsPerInch;
    const qreal scaleY = device.logicalDpiY() / core::kPointsPerInch;
    for (int i = 0; i < layout.sheetCount(); ++i) {
        const core::Sheet &sheet = layout.sheets[static_cast<size_t>(i)];
        if (progress && !progress(i))
            return abort(tr("Stopped before sheet %1.").arg(i + 1));
        if (i > 0) {
            // A new page size applies from the next page on.
            const QPageLayout next = pageLayoutFor(sheet);
            if (!next.isEquivalentTo(pageLayout)) {
                if (!device.setPageLayout(next))
                    return abort(tr("The output device cannot change the page size "
                                    "between pages."));
                pageLayout = next;
            }
            if (!device.newPage())
                return abort(tr("Cannot start a new page."));
        }
        painter.resetTransform();
        painter.scale(scaleX, scaleY);
        if (!paintSheet(painter, sheet, images))
            return abort(tr("An image for sheet %1 is missing.").arg(i + 1));
    }
    if (!painter.end())
        return fail(tr("Writing to the output device failed."));
    return true;
}

bool exportPdf(const QString &path, const core::Layout &layout, const ImageSource &images,
               QString *error, const SheetProgress &progress)
{
    bool rendered = false;
    {
        // The writer finishes the file when it goes out of scope.
        QPdfWriter writer(path);
        writer.setResolution(kPdfResolution);
        writer.setCreator(QStringLiteral("BleedBuddy " BLEEDBUDDY_VERSION));
        writer.setTitle(QFileInfo(path).completeBaseName());
        rendered = renderLayout(writer, layout, images, error, progress);
    }
    if (!rendered) {
        QFile::remove(path);
        return false;
    }
    return writePageBoxes(path, layout, error);
}

} // namespace bb::render
