// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/poster_renderer.h"

#include "core/units.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLineF>
#include <QList>
#include <QPagedPaintDevice>
#include <QPainter>
#include <QPdfWriter>

#include <algorithm>

namespace bb::render {
namespace {

using core::mmToPt;

constexpr double kMarkOffsetMm = 1.5; // gap between the image edge and a crop mark
constexpr double kMarkLengthMm = 5.0;
constexpr double kMarkWidthPt = 0.25;
constexpr double kGuideWidthPt = 0.6;
constexpr double kLabelSizePt = 7.0;
constexpr double kMinLabelMarginMm = 4.0;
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

void drawCropMarks(QPainter &painter, const QRectF &area, const QMarginsF &margins)
{
    const double offset = mmToPt(kMarkOffsetMm);
    const auto lengthIn = [offset](double margin) {
        return std::min(mmToPt(kMarkLengthMm), margin - offset);
    };
    const double left = lengthIn(margins.left());
    const double right = lengthIn(margins.right());
    const double top = lengthIn(margins.top());
    const double bottom = lengthIn(margins.bottom());

    QList<QLineF> lines;
    if (left > 0.0) {
        for (double y : {area.top(), area.bottom()})
            lines << QLineF(area.left() - offset - left, y, area.left() - offset, y);
    }
    if (right > 0.0) {
        for (double y : {area.top(), area.bottom()})
            lines << QLineF(area.right() + offset, y, area.right() + offset + right, y);
    }
    if (top > 0.0) {
        for (double x : {area.left(), area.right()})
            lines << QLineF(x, area.top() - offset - top, x, area.top() - offset);
    }
    if (bottom > 0.0) {
        for (double x : {area.left(), area.right()})
            lines << QLineF(x, area.bottom() + offset, x, area.bottom() + offset + bottom);
    }
    if (lines.isEmpty())
        return;

    QPen pen(Qt::black, kMarkWidthPt);
    pen.setCapStyle(Qt::FlatCap);
    painter.setPen(pen);
    painter.drawLines(lines);
}

// The right and bottom strips of a sheet lie under the next sheet. A dashed line
// shows where that sheet's edge goes; white underneath keeps it visible on dark images.
void drawOverlapGuides(QPainter &painter, const core::PosterPlan &plan,
                       const core::PosterTile &tile)
{
    if (plan.overlap <= 0.0)
        return;
    const QRectF &area = tile.target;
    QList<QLineF> lines;
    if (tile.column + 1 < plan.columns) {
        const double x = area.right() - plan.overlap;
        lines << QLineF(x, area.top(), x, area.bottom());
    }
    if (tile.row + 1 < plan.rows) {
        const double y = area.bottom() - plan.overlap;
        lines << QLineF(area.left(), y, area.right(), y);
    }
    if (lines.isEmpty())
        return;

    painter.setPen(QPen(Qt::white, kGuideWidthPt));
    painter.drawLines(lines);
    painter.setPen(QPen(Qt::black, kGuideWidthPt, Qt::DashLine));
    painter.drawLines(lines);
}

// Centred between the bottom crop marks, so the two never collide.
void drawLabel(QPainter &painter, const core::PosterPlan &plan, const core::PosterTile &tile,
               int tileIndex)
{
    if (plan.margins.bottom() < mmToPt(kMinLabelMarginMm))
        return;
    QFont font = painter.font();
    font.setPointSizeF(fontSizeFor(painter, kLabelSizePt));
    painter.setFont(font);
    painter.setPen(Qt::black);

    const double inset = mmToPt(kMarkOffsetMm);
    const QRectF box(tile.target.left() + inset, tile.target.bottom(),
                     tile.target.width() - 2.0 * inset,
                     plan.sheetSize.height() - tile.target.bottom());
    const QString text = QStringLiteral("%1  ·  %2 / %3")
                             .arg(core::tileLabel(tile.row, tile.column))
                             .arg(tileIndex + 1)
                             .arg(plan.sheetCount());
    painter.drawText(box, Qt::AlignHCenter | Qt::AlignVCenter, text);
}

} // namespace

void paintPosterSheet(QPainter &painter, const QImage &image, const core::PosterPlan &plan,
                      int tileIndex, const PosterRenderOptions &options)
{
    if (!plan.isValid() || tileIndex < 0 || tileIndex >= plan.sheetCount())
        return;
    const core::PosterTile &tile = plan.tiles[static_cast<size_t>(tileIndex)];

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    if (!image.isNull()) {
        const double sx = image.width() / plan.posterSize.width();
        const double sy = image.height() / plan.posterSize.height();
        const QRectF sourcePixels(tile.source.x() * sx, tile.source.y() * sy,
                                  tile.source.width() * sx, tile.source.height() * sy);
        painter.drawImage(tile.target, image, sourcePixels);
    }
    if (options.overlapGuides)
        drawOverlapGuides(painter, plan, tile);
    if (options.cropMarks)
        drawCropMarks(painter, tile.target, plan.margins);
    if (options.labels)
        drawLabel(painter, plan, tile, tileIndex);

    painter.restore();
}

QPageLayout pageLayoutFor(const core::PosterPlan &plan)
{
    const QSizeF sheet = plan.sheetSize;
    const QSizeF portrait(std::min(sheet.width(), sheet.height()),
                          std::max(sheet.width(), sheet.height()));
    // FuzzyMatch turns 595.28 x 841.89 pt back into a named A4, which printers prefer.
    const QPageSize pageSize(portrait, QPageSize::Point, QString(), QPageSize::FuzzyMatch);
    QPageLayout layout(pageSize,
                       plan.orientation == core::Orientation::Landscape ? QPageLayout::Landscape
                                                                        : QPageLayout::Portrait,
                       QMarginsF(), QPageLayout::Point);
    layout.setMode(QPageLayout::FullPageMode);
    return layout;
}

bool renderPoster(QPagedPaintDevice &device, const QImage &image, const core::PosterPlan &plan,
                  const PosterRenderOptions &options, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (!plan.isValid())
        return fail(plan.error);
    if (image.isNull())
        return fail(tr("There is no image to render."));
    if (!device.setPageLayout(pageLayoutFor(plan)))
        return fail(tr("The output device does not accept the page size."));

    QPainter painter;
    if (!painter.begin(&device))
        return fail(tr("Cannot start writing to the output device."));

    const qreal scaleX = device.logicalDpiX() / core::kPointsPerInch;
    const qreal scaleY = device.logicalDpiY() / core::kPointsPerInch;
    for (int i = 0; i < plan.sheetCount(); ++i) {
        if (i > 0 && !device.newPage()) {
            painter.end();
            return fail(tr("Cannot start a new page."));
        }
        painter.resetTransform();
        painter.scale(scaleX, scaleY);
        paintPosterSheet(painter, image, plan, i, options);
    }
    if (!painter.end())
        return fail(tr("Writing to the output device failed."));
    return true;
}

bool exportPosterPdf(const QString &path, const QImage &image, const core::PosterPlan &plan,
                     const PosterRenderOptions &options, QString *error)
{
    QPdfWriter writer(path);
    writer.setResolution(kPdfResolution);
    writer.setCreator(QStringLiteral("BleedBuddy " BLEEDBUDDY_VERSION));
    writer.setTitle(QFileInfo(path).completeBaseName());
    return renderPoster(writer, image, plan, options, error);
}

} // namespace bb::render
