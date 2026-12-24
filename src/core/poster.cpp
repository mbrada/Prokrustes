// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/poster.h"

#include "core/marks.h"
#include "core/sheet.h"
#include "core/units.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <limits>

namespace pk::core {
namespace {

// Tolerance for lengths coming out of unit conversions (0.001 pt is ~0.35 µm).
constexpr double kEpsilon = 1e-3;

// A narrower bottom margin has no room for the assembly label.
constexpr double kMinLabelMargin = mmToPt(4.0);

// The assembly sheet: its title, and the sheet names on the poster, which grow with the
// parts they name between these sizes.
constexpr double kAssemblyTitleSize = 9.0;
constexpr double kAssemblyTitleLines = 2.0;
constexpr double kAssemblyTitleGap = mmToPt(3.0); // between the title and the poster
constexpr double kMinSheetNameSize = 6.0;
constexpr double kMaxSheetNameSize = 28.0;
constexpr double kSheetNameShare = 0.3; // of the shorter side of a sheet's part

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::core::PosterPlan)
};

QString marginsError()
{
    return Tr::tr("The margins leave no room for the image on the sheet.");
}

QString overlapError()
{
    return Tr::tr("The overlap must be smaller than the printable area of a sheet.");
}

PosterPlan failedPlan(QString error)
{
    PosterPlan plan;
    plan.error = std::move(error);
    return plan;
}

// The part of a sheet the image may use.
QSizeF contentSize(QSizeF sheet, const QMarginsF &margins)
{
    return printableArea(sheet, margins).size();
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
    plan.bleed = spec.bleed;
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
        plan.error = Tr::tr("The poster would need more than %1 sheets.").arg(kMaxPosterSheets);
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
    if (QString error = checkSheet(spec.paperSize, spec.margins); !error.isEmpty())
        return error;
    if (spec.overlap < 0.0)
        return Tr::tr("The overlap cannot be negative.");
    if (spec.bleed < 0.0)
        return Tr::tr("The bleed cannot be negative.");
    const QMarginsF &m = spec.margins;
    if (spec.bleed > std::min({m.left(), m.top(), m.right(), m.bottom()}))
        return Tr::tr("The bleed of the poster's outer edges must fit in the margins.");
    return {};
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

// Bleed only where the tile is at the edge of the poster.
QMarginsF tileBleed(const PosterPlan &plan, const PosterTile &tile)
{
    const double b = plan.bleed;
    return {tile.column == 0 ? b : 0.0, tile.row == 0 ? b : 0.0,
            tile.column + 1 == plan.columns ? b : 0.0, tile.row + 1 == plan.rows ? b : 0.0};
}

// Below the image and its bleed, between the bottom crop marks, so they never collide.
SheetLabel assemblyLabel(const PosterPlan &plan, const PosterTile &tile, int tileIndex,
                         double bleed)
{
    const double inset = kCropMarkOffset;
    const double top = tile.target.bottom() + bleed;
    const QRectF box(tile.target.left() + inset, top, tile.target.width() - 2.0 * inset,
                     plan.sheetSize.height() - top);
    const QString text = QStringLiteral("%1  ·  %2 / %3")
                             .arg(tileLabel(tile.row, tile.column))
                             .arg(tileIndex + 1)
                             .arg(plan.sheetCount());
    return {box, text};
}

// Maps rectangles in poster points to shares of the adjusted image, with room for the
// bleed: the whole poster and its bleed take one part of the image, so the outer edges
// grow the same on every sheet and the tiles still line up.
class PosterShares
{
public:
    PosterShares(const PosterPlan &plan, const ImageAdjust &adjust)
        : m_bleed(plan.bleed)
        , m_width(plan.posterSize.width() + 2.0 * plan.bleed)
        , m_height(plan.posterSize.height() + 2.0 * plan.bleed)
    {
        const double b = plan.bleed;
        m_whole = bleedShare(QRectF(0.0, 0.0, 1.0, 1.0), plan.posterSize, QMarginsF(b, b, b, b),
                             uncroppedArea(adjust));
    }

    // Dividing first keeps posters without bleed exactly where they were.
    QRectF operator()(const QRectF &r) const
    {
        return QRectF(m_whole.x() + (r.x() + m_bleed) / m_width * m_whole.width(),
                      m_whole.y() + (r.y() + m_bleed) / m_height * m_whole.height(),
                      r.width() / m_width * m_whole.width(),
                      r.height() / m_height * m_whole.height());
    }

private:
    double m_bleed;
    double m_width;
    double m_height;
    QRectF m_whole;
};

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

std::optional<double> PosterPlan::thinLastColumn() const
{
    if (lastColumnUsage() >= kThinStripUsage)
        return std::nullopt;
    return tiles[static_cast<size_t>(columns - 1)].source.width();
}

std::optional<double> PosterPlan::thinLastRow() const
{
    if (lastRowUsage() >= kThinStripUsage)
        return std::nullopt;
    return tiles.back().source.height();
}

PosterPlan planPoster(const PosterSpec &spec)
{
    QString error = validateSheet(spec);
    if (error.isEmpty() && !(spec.posterSize.width() > 0.0 && spec.posterSize.height() > 0.0))
        error = Tr::tr("The poster size must be positive.");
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
        error = Tr::tr("The image aspect ratio must be positive.");
    if (error.isEmpty() && (columns < 0 || rows < 0 || (columns == 0 && rows == 0)))
        error = Tr::tr("Give the number of sheets across, down, or both.");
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

Layout posterLayout(const PosterPlan &plan, const MarkOptions &marks, const ImageAdjust &adjust,
                    bool assemblySheet)
{
    Layout layout;
    if (!plan.isValid()) {
        layout.error = plan.error;
        return layout;
    }
    const PosterShares shareOf(plan, adjust);

    layout.sheets.reserve(plan.tiles.size() + 1);
    for (int i = 0; i < plan.sheetCount(); ++i) {
        const PosterTile &tile = plan.tiles[static_cast<size_t>(i)];
        const QMarginsF bleed = tileBleed(plan, tile);
        Sheet sheet;
        sheet.size = plan.sheetSize;
        sheet.name = tileLabel(tile.row, tile.column);
        const QRectF share = shareOf(tile.source.marginsAdded(bleed));
        sheet.placements.push_back({0, storedShare(share, adjust), tile.target, bleed,
                                    adjust.quarterTurns, adjust.straighten, adjust.mirror});
        sheet.trimBox = tile.target;
        sheet.bleedBox = tile.target.marginsAdded(bleed);
        if (marks.cropMarks)
            sheet.cropMarks = cropMarks(tile.target, plan.margins, bleed);
        if (marks.guides)
            sheet.guides = overlapGuides(plan, tile);
        const double labelRoom = plan.margins.bottom() - bleed.bottom();
        if (marks.labels && labelRoom >= kMinLabelMargin)
            sheet.labels.push_back(assemblyLabel(plan, tile, i, bleed.bottom()));
        layout.sheets.push_back(std::move(sheet));
    }
    if (assemblySheet)
        layout.sheets.push_back(posterAssemblySheet(plan, adjust));
    return layout;
}

Sheet posterAssemblySheet(const PosterPlan &plan, const ImageAdjust &adjust)
{
    Sheet sheet;
    if (!plan.isValid() || plan.tiles.empty())
        return sheet;
    const QSizeF poster = plan.posterSize;
    const QMarginsF &margins = plan.margins;
    const double titleHeight = kAssemblyTitleLines * kAssemblyTitleSize * 1.4;
    const double titleRoom = titleHeight + kAssemblyTitleGap;

    // The room below the title on paper lying either way; the larger poster wins.
    const QSizeF upright = portraitSize(plan.sheetSize);
    const auto roomOn = [&](QSizeF paper) {
        return QRectF(margins.left(), margins.top() + titleRoom,
                      paper.width() - margins.left() - margins.right(),
                      paper.height() - margins.top() - margins.bottom() - titleRoom);
    };
    const auto scaleIn = [&](const QRectF &room) {
        return std::max(0.0, std::min(room.width() / poster.width(),
                                      room.height() / poster.height()));
    };
    const QRectF portraitRoom = roomOn(upright);
    const QRectF landscapeRoom = roomOn(upright.transposed());
    const bool landscape = scaleIn(landscapeRoom) > scaleIn(portraitRoom) + kEpsilon;
    sheet.size = landscape ? upright.transposed() : upright;
    const QRectF room = landscape ? landscapeRoom : portraitRoom;
    const double scale = scaleIn(room);
    if (!(scale > 0.0))
        return sheet;

    // Centred across, just under the title.
    const QSizeF shown = poster * scale;
    const QRectF frame(room.left() + (room.width() - shown.width()) / 2.0, room.top(),
                       shown.width(), shown.height());
    const PosterShares shareOf(plan, adjust);
    sheet.placements.push_back({0, storedShare(shareOf(QRectF(QPointF(), poster)), adjust), frame,
                                {}, adjust.quarterTurns, adjust.straighten, adjust.mirror});

    const auto onSheet = [&](const QRectF &r) {
        return QRectF(frame.x() + r.x() * scale, frame.y() + r.y() * scale, r.width() * scale,
                      r.height() * scale);
    };
    // Each sheet's part, outlined. Without overlap neighbours share an edge: draw it once.
    const bool overlapping = plan.overlap > kEpsilon;
    sheet.guides = {QLineF(frame.topLeft(), frame.topRight()),
                    QLineF(frame.topRight(), frame.bottomRight()),
                    QLineF(frame.bottomRight(), frame.bottomLeft()),
                    QLineF(frame.bottomLeft(), frame.topLeft())};
    for (const PosterTile &tile : plan.tiles) {
        const QRectF part = onSheet(tile.source);
        if (tile.column + 1 < plan.columns)
            sheet.guides.emplace_back(part.topRight(), part.bottomRight());
        if (tile.row + 1 < plan.rows)
            sheet.guides.emplace_back(part.bottomLeft(), part.bottomRight());
        if (overlapping && tile.column > 0)
            sheet.guides.emplace_back(part.topLeft(), part.bottomLeft());
        if (overlapping && tile.row > 0)
            sheet.guides.emplace_back(part.topLeft(), part.topRight());

        SheetLabel name{part, tileLabel(tile.row, tile.column)};
        name.fontSize = std::clamp(std::min(part.width(), part.height()) * kSheetNameShare,
                                   kMinSheetNameSize, kMaxSheetNameSize);
        name.onPicture = true;
        sheet.labels.push_back(std::move(name));
    }

    QString title = Tr::tr("Putting the poster together: %1 × %2 sheets, A1 at the top left.")
                        .arg(plan.columns)
                        .arg(plan.rows);
    if (overlapping)
        title += u'\n' + Tr::tr("Where two outlines run side by side, the sheets overlap.");
    SheetLabel heading{QRectF(margins.left(), margins.top(), sheet.size.width() - margins.left()
                                                                 - margins.right(),
                              titleHeight),
                       title, Qt::AlignLeft | Qt::AlignTop};
    heading.fontSize = kAssemblyTitleSize;
    sheet.labels.push_back(std::move(heading));
    return sheet;
}

QString tileLabel(int row, int column)
{
    QString letters;
    for (int n = row + 1; n > 0; n = (n - 1) / 26)
        letters.prepend(QChar(char16_t(u'A' + (n - 1) % 26)));
    return letters + QString::number(column + 1);
}

} // namespace pk::core
