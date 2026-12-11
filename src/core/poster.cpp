// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/poster.h"

#include "core/marks.h"
#include "core/units.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <limits>

namespace bb::core {
namespace {

// Tolerance for lengths coming out of unit conversions (0.001 pt is ~0.35 µm).
constexpr double kEpsilon = 1e-3;

// A narrower bottom margin has no room for the assembly label.
constexpr double kMinLabelMargin = mmToPt(4.0);

QString tr(const char *text)
{
    return QCoreApplication::translate("bb::core::PosterPlan", text);
}

QString marginsError()
{
    return tr("The margins leave no room for the image on the sheet.");
}

QString overlapError()
{
    return tr("The overlap must be smaller than the printable area of a sheet.");
}

PosterPlan failedPlan(QString error)
{
    PosterPlan plan;
    plan.error = std::move(error);
    return plan;
}

QSizeF portraitSize(QSizeF paper)
{
    return {std::min(paper.width(), paper.height()), std::max(paper.width(), paper.height())};
}

QSizeF orientedSize(QSizeF portraitPaper, Orientation orientation)
{
    return orientation == Orientation::Portrait ? portraitPaper : portraitPaper.transposed();
}

// The part of a sheet the image may use.
QSizeF contentSize(QSizeF sheet, const QMarginsF &margins)
{
    return {sheet.width() - margins.left() - margins.right(),
            sheet.height() - margins.top() - margins.bottom()};
}

// Sheets needed along one axis. Each sheet shows `content`; neighbours share
// `overlap`, so every sheet after the first adds `content - overlap`.
double sheetsAlong(double length, double content, double overlap)
{
    if (length <= content + kEpsilon)
        return 1.0;
    return 1.0 + std::ceil((length - content - kEpsilon) / (content - overlap));
}

// Length that `count` sheets cover along one axis: the inverse of sheetsAlong().
double coverage(int count, double content, double overlap)
{
    return content + (count - 1) * (content - overlap);
}

PosterPlan planFor(const PosterSpec &spec, Orientation orientation, QSizeF portraitPaper)
{
    PosterPlan plan;
    plan.orientation = orientation;
    plan.sheetSize = orientedSize(portraitPaper, orientation);
    plan.margins = spec.margins;
    plan.overlap = spec.overlap;
    plan.posterSize = spec.posterSize;

    const QSizeF content = contentSize(plan.sheetSize, spec.margins);
    if (content.width() <= kEpsilon || content.height() <= kEpsilon) {
        plan.error = marginsError();
        return plan;
    }

    const QSizeF poster = spec.posterSize;
    const bool splitsHorizontally = poster.width() > content.width() + kEpsilon;
    const bool splitsVertically = poster.height() > content.height() + kEpsilon;
    if ((splitsHorizontally && spec.overlap >= content.width() - kEpsilon)
        || (splitsVertically && spec.overlap >= content.height() - kEpsilon)) {
        plan.error = overlapError();
        return plan;
    }

    const double columns = sheetsAlong(poster.width(), content.width(), spec.overlap);
    const double rows = sheetsAlong(poster.height(), content.height(), spec.overlap);
    if (columns * rows > kMaxPosterSheets) {
        plan.error = tr("The poster would need more than %1 sheets.").arg(kMaxPosterSheets);
        return plan;
    }
    plan.columns = static_cast<int>(columns);
    plan.rows = static_cast<int>(rows);

    const double stepX = content.width() - spec.overlap;
    const double stepY = content.height() - spec.overlap;
    const QPointF contentOrigin(spec.margins.left(), spec.margins.top());
    plan.tiles.reserve(static_cast<size_t>(plan.columns * plan.rows));
    for (int row = 0; row < plan.rows; ++row) {
        for (int column = 0; column < plan.columns; ++column) {
            const double x = column * stepX;
            const double y = row * stepY;
            const QRectF source(x, y, std::min(content.width(), poster.width() - x),
                                std::min(content.height(), poster.height() - y));
            plan.tiles.push_back({row, column, source, QRectF(contentOrigin, source.size())});
        }
    }
    return plan;
}

PosterPlan fitFor(const PosterSpec &spec, Orientation orientation, QSizeF portraitPaper,
                  double aspectRatio, int columns, int rows)
{
    const QSizeF content = contentSize(orientedSize(portraitPaper, orientation), spec.margins);
    if (content.width() <= kEpsilon || content.height() <= kEpsilon)
        return failedPlan(marginsError());
    if ((columns > 1 && spec.overlap >= content.width() - kEpsilon)
        || (rows > 1 && spec.overlap >= content.height() - kEpsilon))
        return failedPlan(overlapError());

    constexpr double unlimited = std::numeric_limits<double>::infinity();
    const double maxWidth =
        columns > 0 ? coverage(columns, content.width(), spec.overlap) : unlimited;
    const double maxHeight =
        rows > 0 ? coverage(rows, content.height(), spec.overlap) : unlimited;
    const double width = std::min(maxWidth, maxHeight * aspectRatio);

    PosterSpec fitted = spec;
    fitted.posterSize = QSizeF(width, width / aspectRatio);
    return planFor(fitted, orientation, portraitPaper);
}

// Paper, margins and overlap; the poster size is checked by the caller.
QString validateSheet(const PosterSpec &spec)
{
    if (!(spec.paperSize.width() > 0.0 && spec.paperSize.height() > 0.0))
        return tr("The paper size must be positive.");
    const QMarginsF &m = spec.margins;
    if (m.left() < 0.0 || m.top() < 0.0 || m.right() < 0.0 || m.bottom() < 0.0)
        return tr("Margins cannot be negative.");
    if (spec.overlap < 0.0)
        return tr("The overlap cannot be negative.");
    return {};
}

// Applies the orientation mode: a fixed orientation, or both and the better one.
template <typename MakePlan, typename IsBetter>
PosterPlan pickOrientation(OrientationMode mode, MakePlan makePlan, IsBetter isBetter)
{
    switch (mode) {
    case OrientationMode::Portrait:
        return makePlan(Orientation::Portrait);
    case OrientationMode::Landscape:
        return makePlan(Orientation::Landscape);
    case OrientationMode::Auto:
        break;
    }
    PosterPlan portrait = makePlan(Orientation::Portrait);
    PosterPlan landscape = makePlan(Orientation::Landscape);
    if (!portrait.isValid())
        return landscape.isValid() ? landscape : portrait;
    if (!landscape.isValid())
        return portrait;
    return isBetter(landscape, portrait) ? landscape : portrait;
}

// The right and bottom strips of a sheet lie under the next sheet; the guides mark
// where that sheet's edge goes.
std::vector<QLineF> overlapGuides(const PosterPlan &plan, const PosterTile &tile)
{
    std::vector<QLineF> lines;
    if (plan.overlap <= 0.0)
        return lines;
    const QRectF &area = tile.target;
    if (tile.column + 1 < plan.columns) {
        const double x = area.right() - plan.overlap;
        lines.emplace_back(x, area.top(), x, area.bottom());
    }
    if (tile.row + 1 < plan.rows) {
        const double y = area.bottom() - plan.overlap;
        lines.emplace_back(area.left(), y, area.right(), y);
    }
    return lines;
}

// Below the image and between the bottom crop marks, so the two never collide.
SheetLabel assemblyLabel(const PosterPlan &plan, const PosterTile &tile, int tileIndex)
{
    const double inset = kCropMarkOffset;
    const QRectF box(tile.target.left() + inset, tile.target.bottom(),
                     tile.target.width() - 2.0 * inset,
                     plan.sheetSize.height() - tile.target.bottom());
    const QString text = QStringLiteral("%1  ·  %2 / %3")
                             .arg(tileLabel(tile.row, tile.column))
                             .arg(tileIndex + 1)
                             .arg(plan.sheetCount());
    return {box, text};
}

} // namespace

double PosterPlan::lastColumnUsage() const
{
    if (columns < 2 || tiles.empty())
        return 1.0;
    return tiles[static_cast<size_t>(columns - 1)].source.width() / tiles.front().source.width();
}

double PosterPlan::lastRowUsage() const
{
    if (rows < 2 || tiles.empty())
        return 1.0;
    return tiles.back().source.height() / tiles.front().source.height();
}

PosterPlan planPoster(const PosterSpec &spec)
{
    QString error = validateSheet(spec);
    if (error.isEmpty() && !(spec.posterSize.width() > 0.0 && spec.posterSize.height() > 0.0))
        error = tr("The poster size must be positive.");
    if (!error.isEmpty())
        return failedPlan(std::move(error));

    const QSizeF portrait = portraitSize(spec.paperSize);
    return pickOrientation(
        spec.orientation,
        [&](Orientation orientation) { return planFor(spec, orientation, portrait); },
        [](const PosterPlan &a, const PosterPlan &b) { return a.sheetCount() < b.sheetCount(); });
}

PosterPlan planPosterToFit(const PosterSpec &spec, double aspectRatio, int columns, int rows)
{
    QString error = validateSheet(spec);
    if (error.isEmpty() && !(aspectRatio > 0.0 && std::isfinite(aspectRatio)))
        error = tr("The image aspect ratio must be positive.");
    if (error.isEmpty() && (columns < 0 || rows < 0 || (columns == 0 && rows == 0)))
        error = tr("Give the number of sheets across, down, or both.");
    if (!error.isEmpty())
        return failedPlan(std::move(error));

    const QSizeF portrait = portraitSize(spec.paperSize);
    return pickOrientation(
        spec.orientation,
        [&](Orientation orientation) {
            return fitFor(spec, orientation, portrait, aspectRatio, columns, rows);
        },
        [](const PosterPlan &a, const PosterPlan &b) {
            return a.posterSize.width() > b.posterSize.width() + kEpsilon;
        });
}

Layout posterLayout(const PosterPlan &plan, const MarkOptions &marks)
{
    Layout layout;
    if (!plan.isValid()) {
        layout.error = plan.error;
        return layout;
    }
    const QSizeF poster = plan.posterSize;
    const bool labels = marks.labels && plan.margins.bottom() >= kMinLabelMargin;
    layout.sheets.reserve(plan.tiles.size());
    for (int i = 0; i < plan.sheetCount(); ++i) {
        const PosterTile &tile = plan.tiles[static_cast<size_t>(i)];
        Sheet sheet;
        sheet.size = plan.sheetSize;
        const QRectF source(tile.source.x() / poster.width(), tile.source.y() / poster.height(),
                            tile.source.width() / poster.width(),
                            tile.source.height() / poster.height());
        sheet.placements.push_back({0, source, tile.target});
        if (marks.cropMarks)
            sheet.cropMarks = cropMarks(tile.target, plan.margins);
        if (marks.guides)
            sheet.guides = overlapGuides(plan, tile);
        if (labels)
            sheet.labels.push_back(assemblyLabel(plan, tile, i));
        layout.sheets.push_back(std::move(sheet));
    }
    return layout;
}

QString tileLabel(int row, int column)
{
    QString letters;
    for (int n = row + 1; n > 0; n = (n - 1) / 26)
        letters.prepend(QChar(char16_t(u'A' + (n - 1) % 26)));
    return letters + QString::number(column + 1);
}

} // namespace bb::core
