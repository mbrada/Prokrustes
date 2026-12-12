// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/grid.h"

#include "core/fit.h"
#include "core/marks.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <limits>

namespace bb::core {
namespace {

// Tolerance for lengths coming out of unit conversions (0.001 pt is ~0.35 µm).
constexpr double kEpsilon = 1e-3;

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(bb::core::GridPlan)
};

GridPlan failedPlan(QString error)
{
    GridPlan plan;
    plan.error = std::move(error);
    return plan;
}

// How many cells of `cell` with `gap` between them fit in `length`.
int cellsThatFit(double length, double cell, double gap)
{
    return static_cast<int>(std::floor((length + gap + kEpsilon) / (cell + gap)));
}

// A gap of 0 is one cut; a wider one is two, with the bleed of both cells between them.
bool isOneCut(double gap)
{
    return gap <= kEpsilon;
}

bool gapFitsBleed(double gap, double bleed)
{
    return isOneCut(gap) || gap >= 2.0 * bleed - kEpsilon;
}

GridPlan planFor(const GridSpec &spec, Orientation orientation, QSizeF portraitPaper)
{
    GridPlan plan;
    plan.orientation = orientation;
    plan.sheetSize = orientedSize(portraitPaper, orientation);
    plan.margins = spec.margins;
    plan.columnGap = spec.columnGap;
    plan.rowGap = spec.rowGap;
    plan.sizing = spec.sizing;
    plan.bleed = spec.bleed;
    plan.autoRotate = spec.autoRotate;

    // The bleed round the outside of the grid has to print too.
    const double b = spec.bleed;
    const QRectF area = printableArea(plan.sheetSize, spec.margins).marginsRemoved({b, b, b, b});
    if (area.width() <= kEpsilon || area.height() <= kEpsilon) {
        plan.error = b > 0.0 ? Tr::tr("The margins and the bleed leave no room for the grid.")
                             : Tr::tr("The margins leave no room for the grid on the sheet.");
        return plan;
    }

    if (spec.cells == GridCells::Count) {
        plan.columns = spec.columns;
        plan.rows = spec.rows;
        plan.cellSize = QSizeF((area.width() - (plan.columns - 1) * spec.columnGap) / plan.columns,
                               (area.height() - (plan.rows - 1) * spec.rowGap) / plan.rows);
        if (plan.cellSize.width() <= kEpsilon || plan.cellSize.height() <= kEpsilon) {
            plan.error = Tr::tr("The cells do not fit on the sheet: use fewer of them or smaller "
                            "gaps.");
            return plan;
        }
    } else {
        plan.cellSize = spec.cellSize;
        plan.columns = cellsThatFit(area.width(), spec.cellSize.width(), spec.columnGap);
        plan.rows = cellsThatFit(area.height(), spec.cellSize.height(), spec.rowGap);
        if (plan.columns < 1 || plan.rows < 1) {
            plan.error = b > 0.0 ? Tr::tr("A cell and its bleed are larger than the sheet inside "
                                      "its margins.")
                                 : Tr::tr("A cell is larger than the sheet inside its margins.");
            return plan;
        }
    }

    const QSizeF cell = plan.cellSize;
    const QSizeF block(plan.columns * cell.width() + (plan.columns - 1) * spec.columnGap,
                       plan.rows * cell.height() + (plan.rows - 1) * spec.rowGap);
    const QPointF origin = alignedRect(block, area).topLeft();
    plan.cells.reserve(static_cast<size_t>(plan.cellsPerSheet()));
    for (int row = 0; row < plan.rows; ++row) {
        for (int column = 0; column < plan.columns; ++column) {
            const QPointF topLeft(origin.x() + column * (cell.width() + spec.columnGap),
                                  origin.y() + row * (cell.height() + spec.rowGap));
            plan.cells.emplace_back(topLeft, cell);
        }
    }
    return plan;
}

// The trim of a photo in `cell` and the part of the photo in it.
struct CellFill
{
    QRectF trim;
    QRectF share;
};

CellFill fillCell(const QRectF &cell, CellSizing sizing, double aspectRatio)
{
    if (sizing == CellSizing::Fit)
        return {fitRect(aspectRatio, cell), QRectF(0.0, 0.0, 1.0, 1.0)};
    return {cell, fillShare(aspectRatio, cell.width() / cell.height())};
}

// A photo turned to lie like its cell when the plan turns photos.
bool turnsPhoto(const GridPlan &plan, double aspectRatio, QSizeF cell)
{
    return plan.autoRotate && orientationsDiffer(aspectRatio, cell);
}

// How much of a photo shows, and how large: what the better orientation maximises.
double printedArea(const GridPlan &plan, double aspectRatio)
{
    if (turnsPhoto(plan, aspectRatio, plan.cellSize))
        aspectRatio = 1.0 / aspectRatio;
    const CellFill fill = fillCell(QRectF(QPointF(), plan.cellSize), plan.sizing, aspectRatio);
    return fill.trim.width() * fill.trim.height() * fill.share.width() * fill.share.height();
}

// Whether plan `a` is better than `b`: more cells, then a larger print of a photo.
bool isBetter(const GridPlan &a, const GridPlan &b, double aspectRatio)
{
    if (a.cellsPerSheet() != b.cellsPerSheet())
        return a.cellsPerSheet() > b.cellsPerSheet();
    return printedArea(a, aspectRatio) > printedArea(b, aspectRatio) * (1.0 + 1e-9);
}

// The plan for one orientation of the sheet, with cells of a given size also turned
// when the spec allows it and that is better.
GridPlan bestPlanFor(const GridSpec &spec, Orientation orientation, QSizeF portraitPaper,
                     double aspectRatio)
{
    GridPlan plan = planFor(spec, orientation, portraitPaper);
    const QSizeF cell = spec.cellSize;
    if (spec.cells != GridCells::Size || !spec.autoRotate || cell.width() == cell.height())
        return plan;
    GridSpec turnedSpec = spec;
    turnedSpec.cellSize = cell.transposed();
    GridPlan turned = planFor(turnedSpec, orientation, portraitPaper);
    if (!turned.isValid())
        return plan;
    return !plan.isValid() || isBetter(turned, plan, aspectRatio) ? turned : plan;
}

// Which cells of one sheet hold a photo.
class Occupancy
{
public:
    explicit Occupancy(const GridPlan &plan)
        : m_columns(plan.columns), m_rows(plan.rows),
          m_cells(static_cast<size_t>(plan.cellsPerSheet()), false)
    {}

    void fill(int index) { m_cells[static_cast<size_t>(index)] = true; }

    // False outside the grid.
    bool at(int column, int row) const
    {
        return column >= 0 && column < m_columns && row >= 0 && row < m_rows
            && m_cells[static_cast<size_t>(row * m_columns + column)];
    }

private:
    int m_columns;
    int m_rows;
    std::vector<bool> m_cells;
};

// The bleed past each edge of the cell in `column` and `row`: on every edge between two
// cuts, and where neighbours share one cut, only on edges with no photo beyond them.
QMarginsF cellBleed(const GridPlan &plan, const Occupancy &occupied, int column, int row)
{
    const double b = plan.bleed;
    const bool columnCuts = !isOneCut(plan.columnGap);
    const bool rowCuts = !isOneCut(plan.rowGap);
    return QMarginsF(columnCuts || !occupied.at(column - 1, row) ? b : 0.0,
                     rowCuts || !occupied.at(column, row - 1) ? b : 0.0,
                     columnCuts || !occupied.at(column + 1, row) ? b : 0.0,
                     rowCuts || !occupied.at(column, row + 1) ? b : 0.0);
}

// Where the cuts go across cells `first` to `last` of a row or column, whose edges
// `startOf` and `endOf` give: between neighbours once with no gap, twice with one.
template <typename StartOf, typename EndOf>
std::vector<double> cutsAcross(int first, int last, bool oneCut, StartOf startOf, EndOf endOf)
{
    std::vector<double> cuts;
    for (int i = first; i <= last; ++i) {
        cuts.push_back(startOf(i));
        if (!oneCut)
            cuts.push_back(endOf(i));
    }
    if (oneCut)
        cuts.push_back(endOf(last));
    return cuts;
}

// Crop marks, registration marks and cut lines around the cells in use.
void addMarks(Sheet &sheet, const GridPlan &plan, const Occupancy &occupied,
              const MarkOptions &marks)
{
    int firstColumn = plan.columns, lastColumn = -1, firstRow = plan.rows, lastRow = -1;
    for (int row = 0; row < plan.rows; ++row) {
        for (int column = 0; column < plan.columns; ++column) {
            if (!occupied.at(column, row))
                continue;
            firstColumn = std::min(firstColumn, column);
            lastColumn = std::max(lastColumn, column);
            firstRow = std::min(firstRow, row);
            lastRow = std::max(lastRow, row);
        }
    }
    if (lastColumn < 0)
        return;

    const auto cell = [&plan](int column, int row) -> const QRectF & {
        return plan.cells[static_cast<size_t>(row * plan.columns + column)];
    };
    const std::vector<double> xs = cutsAcross(
        firstColumn, lastColumn, isOneCut(plan.columnGap),
        [&](int column) { return cell(column, 0).left(); },
        [&](int column) { return cell(column, 0).right(); });
    const std::vector<double> ys = cutsAcross(
        firstRow, lastRow, isOneCut(plan.rowGap), [&](int row) { return cell(0, row).top(); },
        [&](int row) { return cell(0, row).bottom(); });

    const QRectF block = cell(firstColumn, firstRow).united(cell(lastColumn, lastRow));
    const double b = plan.bleed;
    const QMarginsF bleed(b, b, b, b);
    // Marks must stay inside the margins, where the printer reaches.
    const QRectF area = printableArea(plan.sheetSize, plan.margins);
    const QMarginsF room(block.left() - area.left(), block.top() - area.top(),
                         area.right() - block.right(), area.bottom() - block.bottom());
    if (marks.cropMarks)
        sheet.cropMarks = cutMarks(xs, ys, block, room, bleed);
    if (marks.registrationMarks)
        sheet.registrationMarks = registrationMarks(block, room, bleed);
    if (marks.cutLines)
        sheet.cutLines = cutLines(xs, ys, block.marginsAdded(bleed));
}

// The bleed of the cell on the edges the photo reaches: a photo fitted inside its cell
// has paper, not picture, at the cut on the other edges.
QMarginsF photoBleed(const QMarginsF &cellBleed, const QRectF &trim, const QRectF &cell)
{
    const auto at = [](double a, double b) { return qAbs(a - b) <= kEpsilon; };
    return QMarginsF(at(trim.left(), cell.left()) ? cellBleed.left() : 0.0,
                     at(trim.top(), cell.top()) ? cellBleed.top() : 0.0,
                     at(trim.right(), cell.right()) ? cellBleed.right() : 0.0,
                     at(trim.bottom(), cell.bottom()) ? cellBleed.bottom() : 0.0);
}

} // namespace

GridPlan planGrid(const GridSpec &spec, double aspectRatio)
{
    const bool counted = spec.cells == GridCells::Count;
    QString error = checkSheet(spec.paperSize, spec.margins);
    if (error.isEmpty() && !(aspectRatio > 0.0 && std::isfinite(aspectRatio)))
        error = Tr::tr("The image aspect ratio must be positive.");
    if (error.isEmpty() && counted && (spec.columns < 1 || spec.rows < 1))
        error = Tr::tr("A grid needs at least one column and one row.");
    if (error.isEmpty() && !counted
        && !(spec.cellSize.width() > 0.0 && spec.cellSize.height() > 0.0))
        error = Tr::tr("The cell size must be positive.");
    if (error.isEmpty() && (spec.columnGap < 0.0 || spec.rowGap < 0.0))
        error = Tr::tr("The gaps between cells cannot be negative.");
    if (error.isEmpty() && spec.bleed < 0.0)
        error = Tr::tr("The bleed cannot be negative.");
    // A gap matters only between two cells; a counted grid may have just one.
    if (error.isEmpty() && (!counted || spec.columns > 1)
        && !gapFitsBleed(spec.columnGap, spec.bleed))
        error = Tr::tr("The gap between columns must be 0, for one cut, or at least twice the "
                   "bleed, for two cuts.");
    if (error.isEmpty() && (!counted || spec.rows > 1) && !gapFitsBleed(spec.rowGap, spec.bleed))
        error = Tr::tr("The gap between rows must be 0, for one cut, or at least twice the "
                   "bleed, for two cuts.");
    if (!error.isEmpty())
        return failedPlan(std::move(error));

    const QSizeF portrait = portraitSize(spec.paperSize);
    return pickOrientation(
        spec.orientation,
        [&](Orientation orientation) {
            return bestPlanFor(spec, orientation, portrait, aspectRatio);
        },
        [aspectRatio](const GridPlan &a, const GridPlan &b) {
            return isBetter(a, b, aspectRatio);
        });
}

int copiesPerImage(const GridPlan &plan, int copies)
{
    return copies == kFillSheet ? plan.cellsPerSheet() : copies;
}

Layout gridLayout(const GridPlan &plan, const std::vector<GridImage> &images,
                  const MarkOptions &marks, int copies)
{
    Layout layout;
    if (!plan.isValid()) {
        layout.error = plan.error;
        return layout;
    }
    if (images.empty()) {
        layout.error = Tr::tr("There are no photos to place.");
        return layout;
    }
    if (copies < 0) {
        layout.error = Tr::tr("The number of copies cannot be negative.");
        return layout;
    }

    // Cell n of the job holds image n / each.
    const int each = copiesPerImage(plan, copies);
    const int perSheet = plan.cellsPerSheet();
    const qint64 total = static_cast<qint64>(images.size()) * each;
    if (total > std::numeric_limits<int>::max()) {
        layout.error = Tr::tr("So many copies do not fit in one job.");
        return layout;
    }
    const int count = static_cast<int>(total);
    const auto imageOf = [&images, each](int cell) -> const GridImage & {
        return images[static_cast<size_t>(cell / each)];
    };
    const auto hasSize = [](const GridImage &image) {
        const QSizeF size = adjustedSize(image.size, image.adjust);
        return !size.isEmpty() && std::isfinite(size.width() / size.height());
    };
    for (int first = 0; first < count; first += perSheet) {
        const int onSheet = std::min(perSheet, count - first);
        Occupancy occupied(plan);
        for (int index = 0; index < onSheet; ++index) {
            if (hasSize(imageOf(first + index)))
                occupied.fill(index);
        }

        Sheet sheet;
        sheet.size = plan.sheetSize;
        for (int index = 0; index < onSheet; ++index) {
            const int column = index % plan.columns;
            const int row = index / plan.columns;
            if (!occupied.at(column, row))
                continue;
            const GridImage &image = imageOf(first + index);
            ImageAdjust adjust = image.adjust;
            QSizeF size = adjustedSize(image.size, adjust);
            const QRectF &cell = plan.cells[static_cast<size_t>(index)];
            if (turnsPhoto(plan, size.width() / size.height(), cell.size())) {
                adjust = turned(adjust, 1);
                size = size.transposed();
            }

            const CellFill fill = fillCell(cell, plan.sizing, size.width() / size.height());
            const QMarginsF bleed = photoBleed(cellBleed(plan, occupied, column, row),
                                               fill.trim, cell);
            const QRectF share = bleedShare(fill.share, fill.trim.size(), bleed,
                                            uncroppedArea(adjust));
            sheet.placements.push_back({(first + index) / each, storedShare(share, adjust),
                                        fill.trim, bleed, adjust.quarterTurns,
                                        adjust.straighten});
        }
        addMarks(sheet, plan, occupied, marks);
        layout.sheets.push_back(std::move(sheet));
    }
    return layout;
}

double typicalAspectRatio(const std::vector<GridImage> &images)
{
    for (const GridImage &image : images) {
        const QSizeF size = adjustedSize(image.size, image.adjust);
        if (!size.isEmpty())
            return size.width() / size.height();
    }
    return 1.5;
}

} // namespace bb::core
