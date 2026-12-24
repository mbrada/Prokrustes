// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/grid.h"

#include "core/fit.h"
#include "core/marks.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace pk::core {
namespace {

// Tolerance for lengths coming out of unit conversions (0.001 pt is ~0.35 µm).
constexpr double kEpsilon = 1e-3;

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::core::GridPlan)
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

// A plan with the settings of `spec` for `orientation`, without cells yet.
GridPlan emptyPlan(const GridSpec &spec, Orientation orientation, QSizeF portraitPaper)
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
    return plan;
}

// Where the cells of `plan` go: inside the margins, less the bleed round the outside of
// the grid, which has to print too. Empty, with the plan's error set, without room.
QRectF cellArea(GridPlan &plan)
{
    const double b = plan.bleed;
    const QRectF area = printableArea(plan.sheetSize, plan.margins).marginsRemoved({b, b, b, b});
    if (area.width() <= kEpsilon || area.height() <= kEpsilon) {
        plan.error = b > 0.0 ? Tr::tr("The margins and the bleed leave no room for the grid.")
                             : Tr::tr("The margins leave no room for the grid on the sheet.");
        return {};
    }
    return area;
}

// The size of `columns` × `rows` cells of `cell` with the gaps between them.
QSizeF blockSize(const GridPlan &plan, int columns, int rows, QSizeF cell)
{
    return QSizeF(columns * cell.width() + (columns - 1) * plan.columnGap,
                  rows * cell.height() + (rows - 1) * plan.rowGap);
}

// Adds a block of cells to the plan with its top-left corner at `topLeft`.
void addBlock(GridPlan &plan, QPointF topLeft, int columns, int rows, QSizeF cell)
{
    plan.blocks.push_back({columns, rows, cell, plan.cellsPerSheet()});
    plan.cells.reserve(static_cast<size_t>(plan.cellsPerSheet() + columns * rows));
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            plan.cells.emplace_back(QPointF(topLeft.x() + column * (cell.width() + plan.columnGap),
                                            topLeft.y() + row * (cell.height() + plan.rowGap)),
                                    cell);
        }
    }
}

GridPlan planFor(const GridSpec &spec, Orientation orientation, QSizeF portraitPaper)
{
    GridPlan plan = emptyPlan(spec, orientation, portraitPaper);
    const QRectF area = cellArea(plan);
    if (!plan.isValid())
        return plan;

    const double b = spec.bleed;
    if (spec.cells == GridCells::Placed) {
        plan.columns = spec.columns;
        plan.rows = spec.rows;
        plan.cellSize = spec.cellSize;
        const QRectF block(spec.firstCell,
                           blockSize(plan, plan.columns, plan.rows, plan.cellSize));
        if (block.left() < area.left() - kEpsilon || block.top() < area.top() - kEpsilon
            || block.right() > area.right() + kEpsilon
            || block.bottom() > area.bottom() + kEpsilon) {
            plan.error = b > 0.0 ? Tr::tr("The cells and their bleed do not fit inside the "
                                          "margins where they are placed: move them, use fewer "
                                          "of them or narrower margins.")
                                 : Tr::tr("The cells do not fit inside the margins where they "
                                          "are placed: move them, use fewer of them or "
                                          "narrower margins.");
            return plan;
        }
        addBlock(plan, spec.firstCell, plan.columns, plan.rows, plan.cellSize);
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

    const QSizeF block = blockSize(plan, plan.columns, plan.rows, plan.cellSize);
    addBlock(plan, alignedRect(block, area).topLeft(), plan.columns, plan.rows, plan.cellSize);
    return plan;
}

// Two blocks of cells lying different ways, the first above the second or left of it.
struct Split
{
    bool stacked = true; // the first above the second; side by side otherwise
    QSizeF firstCell;    // the second block's cells are these turned
    int firstColumns = 0;
    int firstRows = 0;
    int secondColumns = 0;
    int secondRows = 0;

    int cellCount() const { return firstColumns * firstRows + secondColumns * secondRows; }
};

// Paper between the two blocks of a split across `gap`: the gap, or with none twice the
// bleed, as the cells on either side of that cut do not line up and bleed in full.
double splitGap(double gap, double bleed)
{
    return isOneCut(gap) ? 2.0 * bleed : gap;
}

// The split of an area into a block of `first` cells above a block of them turned that
// holds the most cells, the first block as large as possible; nullopt without room for
// both.
std::optional<Split> stackedSplit(QSizeF area, QSizeF first, double columnGap, double rowGap,
                                  double bleed)
{
    const QSizeF second = first.transposed();
    const int firstColumns = cellsThatFit(area.width(), first.width(), columnGap);
    const int secondColumns = cellsThatFit(area.width(), second.width(), columnGap);
    if (firstColumns < 1 || secondColumns < 1)
        return std::nullopt;
    std::optional<Split> best;
    for (int firstRows = cellsThatFit(area.height(), first.height(), rowGap); firstRows >= 1;
         --firstRows) {
        const double rest = area.height() - firstRows * first.height()
                            - (firstRows - 1) * rowGap - splitGap(rowGap, bleed);
        const int secondRows = cellsThatFit(rest, second.height(), rowGap);
        if (secondRows < 1)
            continue;
        const Split split{true, first, firstColumns, firstRows, secondColumns, secondRows};
        if (!best || split.cellCount() > best->cellCount())
            best = split;
    }
    return best;
}

// The split of `area` into two blocks of the spec's cells, lying different ways, that
// holds the most cells: one block above the other before side by side, and the cells as
// given before turned for the first block, win a tie.
std::optional<Split> bestSplit(const GridSpec &spec, QSizeF area)
{
    std::optional<Split> best;
    const auto consider = [&best](const std::optional<Split> &split) {
        if (split && (!best || split->cellCount() > best->cellCount()))
            best = split;
    };
    const QSizeF cell = spec.cellSize;
    for (const QSizeF first : {cell, cell.transposed()})
        consider(stackedSplit(area, first, spec.columnGap, spec.rowGap, spec.bleed));
    // Side by side is one above the other with width and height swapped.
    for (const QSizeF first : {cell, cell.transposed()}) {
        const std::optional<Split> turned = stackedSplit(
            area.transposed(), first.transposed(), spec.rowGap, spec.columnGap, spec.bleed);
        if (turned) {
            consider(Split{false, first, turned->firstRows, turned->firstColumns,
                           turned->secondRows, turned->secondColumns});
        }
    }
    return best;
}

// The plan of `spec` for `orientation` with two blocks of cells lying different ways that
// holds the most cells; nullopt when no two blocks fit.
std::optional<GridPlan> mixedPlanFor(const GridSpec &spec, Orientation orientation,
                                     QSizeF portraitPaper)
{
    GridPlan plan = emptyPlan(spec, orientation, portraitPaper);
    const QRectF area = cellArea(plan);
    if (!plan.isValid())
        return std::nullopt;
    const std::optional<Split> split = bestSplit(spec, area.size());
    if (!split)
        return std::nullopt;

    const QSizeF firstCell = split->firstCell;
    const QSizeF secondCell = firstCell.transposed();
    const QSizeF first = blockSize(plan, split->firstColumns, split->firstRows, firstCell);
    const QSizeF second = blockSize(plan, split->secondColumns, split->secondRows, secondCell);
    QPointF firstAt, secondAt;
    if (split->stacked) {
        const double gap = splitGap(spec.rowGap, spec.bleed);
        const QSizeF whole(std::max(first.width(), second.width()),
                           first.height() + gap + second.height());
        const QRectF box = alignedRect(whole, area);
        firstAt = QPointF(box.left() + (whole.width() - first.width()) / 2.0, box.top());
        secondAt = QPointF(box.left() + (whole.width() - second.width()) / 2.0,
                           box.top() + first.height() + gap);
    } else {
        const double gap = splitGap(spec.columnGap, spec.bleed);
        const QSizeF whole(first.width() + gap + second.width(),
                           std::max(first.height(), second.height()));
        const QRectF box = alignedRect(whole, area);
        firstAt = QPointF(box.left(), box.top() + (whole.height() - first.height()) / 2.0);
        secondAt = QPointF(box.left() + first.width() + gap,
                           box.top() + (whole.height() - second.height()) / 2.0);
    }
    plan.columns = split->firstColumns;
    plan.rows = split->firstRows;
    plan.cellSize = firstCell;
    addBlock(plan, firstAt, split->firstColumns, split->firstRows, firstCell);
    addBlock(plan, secondAt, split->secondColumns, split->secondRows, secondCell);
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
// when the spec allows it and that is better, and in two blocks when the spec mixes
// orientations and they hold more cells.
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
    if (turned.isValid() && (!plan.isValid() || isBetter(turned, plan, aspectRatio)))
        plan = std::move(turned);
    if (!spec.mixedOrientation || !plan.isValid())
        return plan;
    std::optional<GridPlan> mixed = mixedPlanFor(spec, orientation, portraitPaper);
    return mixed && mixed->cellsPerSheet() > plan.cellsPerSheet() ? std::move(*mixed) : plan;
}

// Which cells of one sheet hold a photo.
class Occupancy
{
public:
    explicit Occupancy(const GridPlan &plan)
        : m_cells(static_cast<size_t>(plan.cellsPerSheet()), false)
    {}

    void fill(int index) { m_cells[static_cast<size_t>(index)] = true; }

    // False outside the block.
    bool at(const GridBlock &block, int column, int row) const
    {
        return column >= 0 && column < block.columns && row >= 0 && row < block.rows
            && m_cells[static_cast<size_t>(block.firstCell + row * block.columns + column)];
    }

private:
    std::vector<bool> m_cells;
};

// Where cell `index` of a sheet lies.
struct CellPosition
{
    const GridBlock &block;
    int column;
    int row;
};

CellPosition positionOf(const GridPlan &plan, int index)
{
    const auto block = std::find_if(plan.blocks.rbegin(), plan.blocks.rend(),
                                    [index](const GridBlock &b) { return b.firstCell <= index; });
    const int inBlock = index - block->firstCell;
    return {*block, inBlock % block->columns, inBlock / block->columns};
}

const QRectF &cellAt(const GridPlan &plan, const GridBlock &block, int column, int row)
{
    return plan.cells[static_cast<size_t>(block.firstCell + row * block.columns + column)];
}

// The bleed past each edge of the cell at `at`: on every edge between two cuts, and
// where neighbours share one cut, only on edges with no photo beyond them. The cut
// between the blocks of a mixed plan is always two, or one without a bleed.
QMarginsF cellBleed(const GridPlan &plan, const Occupancy &occupied, const CellPosition &at)
{
    const double b = plan.bleed;
    const bool columnCuts = !isOneCut(plan.columnGap);
    const bool rowCuts = !isOneCut(plan.rowGap);
    const GridBlock &block = at.block;
    const int column = at.column;
    const int row = at.row;
    return QMarginsF(columnCuts || !occupied.at(block, column - 1, row) ? b : 0.0,
                     rowCuts || !occupied.at(block, column, row - 1) ? b : 0.0,
                     columnCuts || !occupied.at(block, column + 1, row) ? b : 0.0,
                     rowCuts || !occupied.at(block, column, row + 1) ? b : 0.0);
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

// The cells of a block in use, as the trims of its corner cells; empty without any.
struct UsedCells
{
    int firstColumn = 0;
    int lastColumn = -1;
    int firstRow = 0;
    int lastRow = -1;
    QRectF box;

    bool isEmpty() const { return lastColumn < 0; }
};

UsedCells usedCells(const GridPlan &plan, const GridBlock &block, const Occupancy &occupied)
{
    UsedCells used{block.columns, -1, block.rows, -1, {}};
    for (int row = 0; row < block.rows; ++row) {
        for (int column = 0; column < block.columns; ++column) {
            if (!occupied.at(block, column, row))
                continue;
            used.firstColumn = std::min(used.firstColumn, column);
            used.lastColumn = std::max(used.lastColumn, column);
            used.firstRow = std::min(used.firstRow, row);
            used.lastRow = std::max(used.lastRow, row);
        }
    }
    if (!used.isEmpty()) {
        used.box = cellAt(plan, block, used.firstColumn, used.firstRow)
                       .united(cellAt(plan, block, used.lastColumn, used.lastRow));
    }
    return used;
}

// The free space from `box` to the edges of `area`.
QMarginsF roomIn(const QRectF &area, const QRectF &box)
{
    return QMarginsF(box.left() - area.left(), box.top() - area.top(), area.right() - box.right(),
                     area.bottom() - box.bottom());
}

// Whether a mark comes nearer to the picture of `box` and its bleed than marks come to
// their own: one in line with the cut between two blocks may run along the other.
bool crowds(const QLineF &mark, const QRectF &box, double bleed)
{
    const double clearance = bleed + kCropMarkOffset;
    const QRectF zone = box.marginsAdded({clearance, clearance, clearance, clearance});
    return std::min(mark.x1(), mark.x2()) < zone.right() - kEpsilon
        && std::max(mark.x1(), mark.x2()) > zone.left() + kEpsilon
        && std::min(mark.y1(), mark.y2()) < zone.bottom() - kEpsilon
        && std::max(mark.y1(), mark.y2()) > zone.top() + kEpsilon;
}

// Appends the lines not there yet; two blocks may give the same mark.
void appendNew(std::vector<QLineF> &lines, const std::vector<QLineF> &more)
{
    const auto near = [](QPointF a, QPointF b) {
        return qAbs(a.x() - b.x()) <= kEpsilon && qAbs(a.y() - b.y()) <= kEpsilon;
    };
    for (const QLineF &line : more) {
        if (std::none_of(lines.begin(), lines.end(), [&](const QLineF &other) {
                return near(line.p1(), other.p1()) && near(line.p2(), other.p2());
            }))
            lines.push_back(line);
    }
}

// Crop marks, registration marks and cut lines around the cells in use, for each block
// on its own. The cut between two blocks comes first, so each block's marks stay on its
// side of it: none in the space between them, and none along the other block.
void addMarks(Sheet &sheet, const GridPlan &plan, const Occupancy &occupied,
              const MarkOptions &marks)
{
    std::vector<UsedCells> used;
    for (const GridBlock &block : plan.blocks)
        used.push_back(usedCells(plan, block, occupied));

    const double b = plan.bleed;
    const QMarginsF bleed(b, b, b, b);
    // Marks must stay inside the margins, where the printer reaches.
    const QRectF area = printableArea(plan.sheetSize, plan.margins);
    QRectF all;
    for (size_t i = 0; i < plan.blocks.size(); ++i) {
        const GridBlock &block = plan.blocks[i];
        const UsedCells &cells = used[i];
        if (cells.isEmpty())
            continue;
        const std::vector<double> xs = cutsAcross(
            cells.firstColumn, cells.lastColumn, isOneCut(plan.columnGap),
            [&](int column) { return cellAt(plan, block, column, 0).left(); },
            [&](int column) { return cellAt(plan, block, column, 0).right(); });
        const std::vector<double> ys = cutsAcross(
            cells.firstRow, cells.lastRow, isOneCut(plan.rowGap),
            [&](int row) { return cellAt(plan, block, 0, row).top(); },
            [&](int row) { return cellAt(plan, block, 0, row).bottom(); });

        const QRectF &box = cells.box;
        QMarginsF room = roomIn(area, box);
        std::vector<QRectF> others;
        for (size_t j = 0; j < used.size(); ++j) {
            const QRectF &other = used[j].box;
            if (j == i || used[j].isEmpty())
                continue;
            others.push_back(other);
            if (other.top() >= box.bottom() - kEpsilon)
                room.setBottom(0.0);
            if (other.bottom() <= box.top() + kEpsilon)
                room.setTop(0.0);
            if (other.left() >= box.right() - kEpsilon)
                room.setRight(0.0);
            if (other.right() <= box.left() + kEpsilon)
                room.setLeft(0.0);
        }
        if (marks.cropMarks) {
            std::vector<QLineF> lines = cutMarks(xs, ys, box, room, bleed);
            std::erase_if(lines, [&](const QLineF &mark) {
                return std::any_of(others.begin(), others.end(),
                                   [&](const QRectF &other) { return crowds(mark, other, b); });
            });
            appendNew(sheet.cropMarks, lines);
        }
        if (marks.cutLines)
            appendNew(sheet.cutLines, cutLines(xs, ys, box.marginsAdded(bleed)));
        all = all.isNull() ? box : all.united(box);
    }
    if (marks.registrationMarks && !all.isNull())
        sheet.registrationMarks = registrationMarks(all, roomIn(area, all), bleed);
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

// Which way a photo or a cell lies; a square photo, or one without a size, either way.
enum class Lie {
    Either,
    Upright,
    Across,
};

Lie lieOf(QSizeF size)
{
    if (size.isEmpty() || !std::isfinite(size.width() / size.height())
        || size.width() == size.height())
        return Lie::Either;
    return size.width() < size.height() ? Lie::Upright : Lie::Across;
}

// The photo in each cell of a sheet, by its place among the sheet's photos (which lie as
// `photos` says), or -1 for none. The photos take the first cells in their order, except
// in a plan that mixes orientations: there a photo lying the other way than its cell
// trades places with the first cell lying its way that holds no photo lying right there
// (one lying wrong too, a square one, or none), so that as few photos turn as can be.
std::vector<int> photosInCells(const GridPlan &plan, const std::vector<Lie> &photos)
{
    const auto cellCount = static_cast<size_t>(plan.cellsPerSheet());
    std::vector<int> photoIn(cellCount, -1);
    std::vector<size_t> cellOf(photos.size());
    for (size_t photo = 0; photo < photos.size(); ++photo) {
        photoIn[photo] = static_cast<int>(photo);
        cellOf[photo] = photo;
    }
    if (!plan.mixesOrientations())
        return photoIn;

    std::vector<Lie> cellLies;
    for (const QRectF &cell : plan.cells)
        cellLies.push_back(lieOf(cell.size()));
    const auto liesRight = [&](int photo, size_t cell) {
        return photo >= 0 && photos[static_cast<size_t>(photo)] == cellLies[cell];
    };
    for (size_t photo = 0; photo < photos.size(); ++photo) {
        const Lie lie = photos[photo];
        if (lie == Lie::Either || lie == cellLies[cellOf[photo]])
            continue;
        for (size_t cell = 0; cell < cellCount; ++cell) {
            if (cellLies[cell] != lie || liesRight(photoIn[cell], cell))
                continue;
            const int other = photoIn[cell];
            const size_t from = cellOf[photo];
            photoIn[cell] = static_cast<int>(photo);
            cellOf[photo] = cell;
            photoIn[from] = other;
            if (other >= 0)
                cellOf[static_cast<size_t>(other)] = from;
            break;
        }
    }
    return photoIn;
}

// A photo in a cell, and whether it turned to lie like the cell.
struct CellPhoto
{
    Placement placement;
    bool turnedToFit = false;
};

// Image `index` of the job in `cell`: first turned `turns` quarters clockwise, then once
// more when it lies differently from the cell and the plan turns photos, and bleeding as
// far as `cellBleed` lets it past the edges of the cell it reaches.
CellPhoto placeInCell(const GridPlan &plan, int index, const GridImage &image, int turns,
                      const QRectF &cell, const QMarginsF &cellBleed)
{
    ImageAdjust adjust = turned(image.adjust, turns);
    QSizeF size = adjustedSize(image.size, adjust);
    const bool turnedToFit = turnsPhoto(plan, size.width() / size.height(), cell.size());
    if (turnedToFit) {
        adjust = turned(adjust, 1);
        size = size.transposed();
    }
    const CellFill fill = fillCell(cell, plan.sizing, size.width() / size.height());
    const QMarginsF bleed = photoBleed(cellBleed, fill.trim, cell);
    const QRectF share = bleedShare(fill.share, fill.trim.size(), bleed, uncroppedArea(adjust));
    return {{index, storedShare(share, adjust), fill.trim, bleed, adjust.quarterTurns,
             adjust.straighten, adjust.mirror},
            turnedToFit};
}

} // namespace

GridPlan planGrid(const GridSpec &spec, double aspectRatio)
{
    // Columns and rows are given for a counted or placed grid, a cell size for a sized or
    // placed one.
    const bool counted = spec.cells != GridCells::Size;
    const bool sized = spec.cells != GridCells::Count;
    QString error = checkSheet(spec.paperSize, spec.margins);
    if (error.isEmpty() && !(aspectRatio > 0.0 && std::isfinite(aspectRatio)))
        error = Tr::tr("The image aspect ratio must be positive.");
    if (error.isEmpty() && counted && (spec.columns < 1 || spec.rows < 1))
        error = Tr::tr("A grid needs at least one column and one row.");
    if (error.isEmpty() && sized
        && !(spec.cellSize.width() > 0.0 && spec.cellSize.height() > 0.0))
        error = Tr::tr("The cell size must be positive.");
    if (error.isEmpty() && spec.cells == GridCells::Placed
        && !(spec.firstCell.x() >= 0.0 && spec.firstCell.y() >= 0.0))
        error = Tr::tr("The first cell cannot lie beyond the sheet's top or left edge.");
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
                  const MarkOptions &marks, int copies, const BackSettings &backs)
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
    const DuplexImages sides = duplexImages(static_cast<int>(images.size()), backs.images);
    if (sides.fronts.empty()) {
        layout.error = Tr::tr("The last image prints on the backs: add the fronts before it.");
        return layout;
    }

    // Photo n of the job is front n / each; photosInCells() gives it a cell of its sheet.
    const int each = copiesPerImage(plan, copies);
    const int perSheet = plan.cellsPerSheet();
    const qint64 total = static_cast<qint64>(sides.fronts.size()) * each;
    if (total > std::numeric_limits<int>::max()) {
        layout.error = Tr::tr("So many copies do not fit in one job.");
        return layout;
    }
    const int count = static_cast<int>(total);
    const auto frontOf = [&sides, each](int photo) {
        return sides.fronts[static_cast<size_t>(photo / each)];
    };
    const auto backOf = [&sides, each](int photo) {
        return sides.backs[static_cast<size_t>(photo / each)];
    };
    const auto imageOf = [&images, &frontOf](int photo) -> const GridImage & {
        return images[static_cast<size_t>(frontOf(photo))];
    };
    const auto hasSize = [](const GridImage &image) {
        const QSizeF size = adjustedSize(image.size, image.adjust);
        return !size.isEmpty() && std::isfinite(size.width() / size.height());
    };
    const QSizeF sheetSize = plan.sheetSize;
    for (int first = 0; first < count; first += perSheet) {
        const int onSheet = std::min(perSheet, count - first);
        std::vector<Lie> lies;
        for (int photo = first; photo < first + onSheet; ++photo) {
            const GridImage &image = imageOf(photo);
            lies.push_back(lieOf(adjustedSize(image.size, image.adjust)));
        }
        const std::vector<int> photoIn = photosInCells(plan, lies);
        Occupancy occupied(plan);
        for (int index = 0; index < perSheet; ++index) {
            const int photo = photoIn[static_cast<size_t>(index)];
            if (photo >= 0 && hasSize(imageOf(first + photo)))
                occupied.fill(index);
        }

        Sheet sheet;
        sheet.size = sheetSize;
        std::vector<Placement> backPlacements;
        for (int index = 0; index < perSheet; ++index) {
            const CellPosition at = positionOf(plan, index);
            if (!occupied.at(at.block, at.column, at.row))
                continue;
            const int photo = first + photoIn[static_cast<size_t>(index)];
            const QRectF &cell = plan.cells[static_cast<size_t>(index)];
            const QMarginsF bleed = cellBleed(plan, occupied, at);
            const CellPhoto front = placeInCell(plan, frontOf(photo), imageOf(photo), 0, cell,
                                                bleed);
            sheet.placements.push_back(front.placement);

            // The back lies behind the front's cell and bleeds where the front does.
            const int back = backOf(photo);
            if (back < 0 || !hasSize(images[static_cast<size_t>(back)]))
                continue;
            const int turns = backTurns(front.turnedToFit ? 1 : 0, sheetSize, backs.flip);
            const CellPhoto behindFront = placeInCell(
                plan, back, images[static_cast<size_t>(back)], turns,
                behind(cell, sheetSize, backs.flip), behind(bleed, sheetSize, backs.flip));
            backPlacements.push_back(shifted(behindFront.placement, backs.offset));
        }
        addMarks(sheet, plan, occupied, marks);
        if (backs.isOn()) {
            Sheet back = backSheet(sheet, backs.flip, backs.offset);
            back.placements = std::move(backPlacements);
            layout.sheets.push_back(std::move(sheet));
            layout.sheets.push_back(std::move(back));
        } else {
            layout.sheets.push_back(std::move(sheet));
        }
    }
    if (backs.isOn())
        layout.duplex = backs.flip;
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

} // namespace pk::core
