// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/booklet.h"

#include "core/adjust.h"
#include "core/duplex.h"
#include "core/fit.h"
#include "core/marks.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace pk::core {
namespace {

// Tolerance for lengths coming out of unit conversions (0.001 pt is ~0.35 µm).
constexpr double kEpsilon = 1e-3;

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::core::BookletPlan)
};

BookletPlan failedPlan(QString error)
{
    BookletPlan plan;
    plan.error = std::move(error);
    return plan;
}

// The free space from `box` to the edges of `area`.
QMarginsF roomIn(const QRectF &area, const QRectF &box)
{
    return QMarginsF(box.left() - area.left(), box.top() - area.top(), area.right() - box.right(),
                     area.bottom() - box.bottom());
}

// A leaf of a folded sheet as unfolding finds it (foldScheme()).
struct Layer
{
    int leaf = 0;         // from 0, from the top of the folded sheet: in reading order
    bool turnedX = false; // turned over left to right since the sheet lay folded
    bool turnedY = false; // turned over top to bottom
};

// One face of a leaf of a folded sheet.
struct Face
{
    int leaf = 0;
    bool verso = false; // its back, an even page; the front is an odd one
};

// Where the leaves of a sheet folded `folds` times go, bound at the left.
struct FoldScheme
{
    int columns = 1;
    int rows = 1;
    std::vector<Face> front; // row by row, as imposeBooklet() describes the sides
    std::vector<Face> back;
    std::vector<int> spineDepth; // for each leaf: the leaves of the sheet round it there
    std::vector<int> headDepth;
};

// Unfolds a sheet folded `folds` times, a stack of leaves read from the top with the spine at
// the left, back to the flat sheet: the last fold opens at the left edge, the one before it at
// the top, the first of three at the right. Each opening leaves the bottom half of the leaves
// of every place where they lie and turns the top half over the edge onto the paper beyond
// it, mirrored, in reverse order. The leaves that a fold joins wrap round each other there,
// the middle two innermost.
FoldScheme foldScheme(int folds)
{
    const int leaves = 1 << folds;
    int width = 1;
    int height = 1;
    std::vector<std::vector<Layer>> stacks(1); // by place, row by row; each from the top
    for (int leaf = 0; leaf < leaves; ++leaf)
        stacks[0].push_back({leaf});

    FoldScheme scheme;
    scheme.spineDepth.assign(static_cast<size_t>(leaves), 0);
    scheme.headDepth.assign(static_cast<size_t>(leaves), 0);
    for (int step = 0; step < folds; ++step) {
        const bool down = step % 2 == 0; // a fold down the sheet, opening sideways
        const bool atStart = step < 2;   // at the left or top edge; the third at the right
        if (step < 2) {
            std::vector<int> &depths = step == 0 ? scheme.spineDepth : scheme.headDepth;
            for (const std::vector<Layer> &stack : stacks) {
                const int size = static_cast<int>(stack.size());
                for (int i = 0; i < size; ++i)
                    depths[static_cast<size_t>(stack[static_cast<size_t>(i)].leaf)] =
                        std::min(i, size - 1 - i);
            }
        }
        const int newWidth = down ? 2 * width : width;
        const int newHeight = down ? height : 2 * height;
        std::vector<std::vector<Layer>> opened(static_cast<size_t>(newWidth * newHeight));
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const std::vector<Layer> &stack = stacks[static_cast<size_t>(y * width + x)];
                int stayX = x, stayY = y, turnX = x, turnY = y;
                if (down) {
                    stayX = atStart ? x + width : x;
                    turnX = atStart ? width - 1 - x : 2 * width - 1 - x;
                } else {
                    stayY = atStart ? y + height : y;
                    turnY = atStart ? height - 1 - y : 2 * height - 1 - y;
                }
                const auto half = static_cast<std::ptrdiff_t>(stack.size() / 2);
                opened[static_cast<size_t>(stayY * newWidth + stayX)].assign(stack.begin() + half,
                                                                             stack.end());
                std::vector<Layer> &over = opened[static_cast<size_t>(turnY * newWidth + turnX)];
                for (std::ptrdiff_t i = half - 1; i >= 0; --i) {
                    Layer layer = stack[static_cast<size_t>(i)];
                    bool &turnedOver = down ? layer.turnedX : layer.turnedY;
                    turnedOver = !turnedOver;
                    over.push_back(layer);
                }
            }
        }
        stacks = std::move(opened);
        width = newWidth;
        height = newHeight;
    }

    // Flat, a leaf on each place. Seen from above is the back: a leaf shows its front where
    // it is turned over both ways or neither, as folded it lay with its front up. The front
    // is the other side, turned over left to right.
    scheme.columns = width;
    scheme.rows = height;
    scheme.front.resize(static_cast<size_t>(width * height));
    scheme.back.resize(static_cast<size_t>(width * height));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const Layer &layer = stacks[static_cast<size_t>(y * width + x)].front();
            scheme.back[static_cast<size_t>(y * width + x)] = {layer.leaf,
                                                               layer.turnedX != layer.turnedY};
            scheme.front[static_cast<size_t>(y * width + width - 1 - x)] = {
                layer.leaf, layer.turnedX == layer.turnedY};
        }
    }
    return scheme;
}

// The room a page has in its part of the sheet of `plan` (foldedSize()) with `markRoom` kept
// for marks: inside the margins and the bleed on the outer edges, the bleed at a head fold,
// nothing at the spine. Without two rows the page is centred between the top and bottom
// margins, with them its foot faces the sheet's top or bottom edge.
QSizeF pageRoom(const BookletPlan &plan, double markRoom)
{
    const QSizeF folded = plan.foldedSize();
    const QMarginsF &m = plan.margins;
    const double b = plan.bleed;
    const double width = folded.width() - std::max(m.left(), m.right()) - b - markRoom;
    const double height = plan.rows == 1
                              ? folded.height() - m.top() - m.bottom() - 2.0 * (b + markRoom)
                              : folded.height() - b - std::max(m.top(), m.bottom()) - b - markRoom;
    return QSizeF(width, height);
}

BookletPlan planFor(const BookletSpec &spec, Orientation orientation, QSizeF portraitPaper,
                    double aspectRatio)
{
    BookletPlan plan;
    plan.orientation = orientation;
    plan.sheetSize = orientedSize(portraitPaper, orientation);
    plan.margins = spec.margins;
    plan.binding = spec.binding;
    plan.edge = spec.edge;
    plan.folds = spec.folds;
    const QSize grid = foldedPages(spec.folds);
    plan.columns = grid.width();
    plan.rows = grid.height();
    plan.bleed = spec.bleed;
    plan.paperThickness = spec.paperThickness;

    const QSizeF folded = plan.foldedSize();
    if (spec.pageSize.isEmpty()) {
        const QSizeF room = pageRoom(plan, spec.markRoom);
        if (room.width() <= kEpsilon || room.height() <= kEpsilon) {
            plan.error = spec.bleed > 0.0 || spec.markRoom > 0.0
                             ? Tr::tr("The margins, the bleed and the marks leave no room for "
                                      "the pages.")
                             : Tr::tr("The margins leave no room for the pages on the sheet.");
            return plan;
        }
        plan.pageSize = fitRect(aspectRatio, QRectF(QPointF(), room)).size();
    } else {
        // Turned to the pages' shape, as print sizes are.
        plan.ownPageSize = true;
        plan.pageSize = orientationsDiffer(aspectRatio, spec.pageSize) ? spec.pageSize.transposed()
                                                                       : spec.pageSize;
        const QSizeF page = plan.pageSize;
        if (page.width() > folded.width() + kEpsilon
            || page.height() > folded.height() + kEpsilon) {
            plan.error = Tr::tr("The pages are larger than the folded sheet: choose smaller pages, "
                                "larger paper or fewer folds.");
            return plan;
        }
        // Marks fit where room is left, as with other pieces of a given size.
        const QSizeF room = pageRoom(plan, 0.0);
        if (page.width() > room.width() + kEpsilon || page.height() > room.height() + kEpsilon) {
            plan.error = spec.bleed > 0.0
                             ? Tr::tr("The pages and their bleed do not fit inside the margins "
                                      "of the folded sheet.")
                             : Tr::tr("The pages do not fit inside the margins of the folded "
                                      "sheet.");
            return plan;
        }
    }

    if (plan.rows == 2) {
        // Centred in their parts of the sheet where the feet leave room for the margins, the
        // bleed and the marks, and else nearer the head fold, at least the bleed away from it.
        const double b = spec.bleed;
        const double ends = std::max(spec.margins.top(), spec.margins.bottom()) + b;
        const double spare = folded.height() - plan.pageSize.height();
        double most = spare - ends - spec.markRoom;
        if (most < b - kEpsilon)
            most = spare - ends; // no room for the marks: they make do
        plan.headTrim = std::clamp(spare / 2.0, b, std::max(b, most));
    }
    return plan;
}

// The trim, bleed and share of image `index` as a page in `frame` (the page moved by its
// creep, which may reach past a fold), turned `turns` quarters more: fitted whole and
// centred, cut off where it passes `limit`, the folds round its part of the sheet, and
// bleeding past the frame's edges where it reaches them, as far as `limit` lets it (not at
// all at the spine, where the page lies against the fold). nullopt when nothing of it shows.
std::optional<Placement> placePage(int index, const GridImage &image, int turns,
                                   const QRectF &frame, const QRectF &limit, double bleed)
{
    const ImageAdjust adjust = turned(image.adjust, turns);
    const QSizeF size = adjustedSize(image.size, adjust);
    if (size.isEmpty() || !std::isfinite(size.width() / size.height()))
        return std::nullopt;
    const QRectF picture = fitRect(size.width() / size.height(), frame);

    const QRectF trim = picture.intersected(limit);
    if (trim.width() <= kEpsilon || trim.height() <= kEpsilon)
        return std::nullopt;
    const QRectF share((trim.left() - picture.left()) / picture.width(),
                       (trim.top() - picture.top()) / picture.height(),
                       trim.width() / picture.width(), trim.height() / picture.height());

    const auto edge = [&](double pictureEdge, double frameEdge, double room) {
        if (std::abs(pictureEdge - frameEdge) > kEpsilon || room <= kEpsilon)
            return 0.0;
        return std::min(room, bleed);
    };
    const QMarginsF edges(edge(picture.left(), frame.left(), trim.left() - limit.left()),
                          edge(picture.top(), frame.top(), trim.top() - limit.top()),
                          edge(picture.right(), frame.right(), limit.right() - trim.right()),
                          edge(picture.bottom(), frame.bottom(), limit.bottom() - trim.bottom()));
    const QRectF drawn = bleedShare(share, trim.size(), edges, uncroppedArea(adjust));
    return Placement{index, storedShare(drawn, adjust), trim, edges, adjust.quarterTurns,
                     adjust.straighten, adjust.mirror};
}

// `values` in order, those within kEpsilon of the one before left out.
std::vector<double> distinct(std::vector<double> values)
{
    std::sort(values.begin(), values.end());
    std::vector<double> kept;
    for (double value : values) {
        if (kept.empty() || value - kept.back() > kEpsilon)
            kept.push_back(value);
    }
    return kept;
}

bool contains(const std::vector<double> &values, double value)
{
    return std::any_of(values.begin(), values.end(),
                       [value](double v) { return std::abs(v - value) <= kEpsilon; });
}

// Where the pages of one side are cut, from their trims on the sheet (`trims`, row by row):
// the fore-edges of the top and bottom rows' pages, and the heads and feet of the left and
// right columns' pages. Pages lie against the spine on the left in odd columns.
struct Cuts
{
    std::vector<double> top;    // xs of cuts down the block, seen above it
    std::vector<double> bottom; // and below it
    std::vector<double> left;   // ys of cuts across it, seen left of it
    std::vector<double> right;  // and right of it
};

Cuts cutsOf(const std::vector<QRectF> &trims, int columns, int rows)
{
    const auto foreEdges = [&](int row) {
        std::vector<double> xs;
        for (int column = 0; column < columns; ++column) {
            const QRectF &trim = trims[static_cast<size_t>(row * columns + column)];
            xs.push_back(column % 2 == 1 ? trim.right() : trim.left());
        }
        return distinct(xs);
    };
    const auto ends = [&](int column) {
        std::vector<double> ys;
        for (int row = 0; row < rows; ++row) {
            const QRectF &trim = trims[static_cast<size_t>(row * columns + column)];
            ys.push_back(trim.top());
            ys.push_back(trim.bottom());
        }
        return distinct(ys);
    };
    return {foreEdges(0), foreEdges(rows - 1), ends(0), ends(columns - 1)};
}

// Crop marks beside `block` in line with `cuts`, as far as `room` lets them reach.
std::vector<QLineF> bookletCropMarks(const Cuts &cuts, const QRectF &block, const QMarginsF &room,
                                     const QMarginsF &bleed)
{
    std::vector<QLineF> marks;
    const auto add = [&](const std::vector<double> &xs, const std::vector<double> &ys,
                         const QMarginsF &side) {
        const std::vector<QLineF> lines = cutMarks(xs, ys, block, side, bleed);
        marks.insert(marks.end(), lines.begin(), lines.end());
    };
    add({}, cuts.left, QMarginsF(room.left(), 0.0, 0.0, 0.0));
    add({}, cuts.right, QMarginsF(0.0, 0.0, room.right(), 0.0));
    add(cuts.top, {}, QMarginsF(0.0, room.top(), 0.0, 0.0));
    add(cuts.bottom, {}, QMarginsF(0.0, 0.0, 0.0, room.bottom()));
    return marks;
}

// Short dashed lines in line with each fold of a sheet of `size` folded into `columns` ×
// `rows` parts, beyond the bleed round `block`, as far as `room` lets them reach; left out
// where there is none and for folds that are cut (in line with `cuts`), whose crop marks show
// them.
std::vector<QLineF> foldMarks(QSizeF size, int columns, int rows, const QRectF &block,
                              const QMarginsF &room, double bleed, const Cuts &cuts)
{
    const double start = bleed + kCropMarkOffset;
    const auto length = [start](double space) { return std::min(kCropMarkLength, space - start); };
    std::vector<QLineF> marks;
    for (int column = 1; column < columns; ++column) {
        const double x = column * size.width() / columns;
        if (contains(cuts.top, x) || contains(cuts.bottom, x))
            continue;
        if (const double up = length(room.top()); up > 0.0) {
            const double y = block.top() - start;
            marks.emplace_back(x, y - up, x, y);
        }
        if (const double down = length(room.bottom()); down > 0.0) {
            const double y = block.bottom() + start;
            marks.emplace_back(x, y, x, y + down);
        }
    }
    for (int row = 1; row < rows; ++row) {
        const double y = row * size.height() / rows;
        if (contains(cuts.left, y) || contains(cuts.right, y))
            continue;
        if (const double left = length(room.left()); left > 0.0) {
            const double x = block.left() - start;
            marks.emplace_back(x - left, y, x, y);
        }
        if (const double right = length(room.right()); right > 0.0) {
            const double x = block.right() + start;
            marks.emplace_back(x, y, x + right, y);
        }
    }
    return marks;
}

} // namespace

QSize foldedPages(int folds)
{
    const int n = std::clamp(folds, kMinFolds, kMaxFolds);
    return QSize(1 << ((n + 1) / 2), 1 << (n / 2));
}

int pagesPerSheet(int folds)
{
    const QSize grid = foldedPages(folds);
    return 2 * grid.width() * grid.height();
}

std::vector<int> bookletPages(int pageCount, int perSheet)
{
    if (pageCount <= 0)
        return {};
    const int multiple = std::max(1, perSheet);
    const int pages = (pageCount + multiple - 1) / multiple * multiple;
    std::vector<int> order;
    order.reserve(static_cast<size_t>(pages));
    if (pageCount == 1) {
        order.push_back(0);
        order.resize(static_cast<size_t>(pages), -1);
        return order;
    }
    for (int page = 0; page + 1 < pageCount; ++page)
        order.push_back(page);
    order.resize(static_cast<size_t>(pages - 1), -1);
    order.push_back(pageCount - 1);
    return order;
}

std::vector<BookletSheet> imposeBooklet(int pages, int sheetsPerSignature, int folds,
                                        BindingEdge edge)
{
    const int n = std::clamp(folds, kMinFolds, kMaxFolds);
    const FoldScheme scheme = foldScheme(n);
    const int perSheet = pagesPerSheet(n);
    const int leaves = perSheet / 2; // of a folded sheet
    const int half = leaves / 2;     // before and after the sheets nested inside it
    const int cells = scheme.columns * scheme.rows;
    const int sheetCount = std::max(0, pages / perSheet);
    const int perSignature = sheetsPerSignature <= 0 ? sheetCount
                                                      : std::min(sheetsPerSignature, sheetCount);
    std::vector<BookletSheet> sheets;
    sheets.reserve(static_cast<size_t>(sheetCount));
    for (int first = 0, signature = 0; first < sheetCount; first += perSignature, ++signature) {
        const int count = std::min(perSignature, sheetCount - first);
        const int base = perSheet * first; // the signature's first page
        const int total = count * leaves;  // and its leaves
        for (int depth = 0; depth < count; ++depth) {
            // The leaves of the folded sheet among the signature's: the first half before
            // the sheets inside it, the second after them.
            const auto leafOf = [&](int leaf) {
                return leaf < half ? depth * half + leaf : total - depth * half - (leaves - leaf);
            };
            const auto pageOf = [&](const Face &face) {
                return base + 2 * leafOf(face.leaf) + (face.verso ? 1 : 0);
            };
            BookletSheet sheet;
            sheet.signature = signature;
            sheet.depth = depth;
            for (int cell = 0; cell < cells; ++cell) {
                const Face &front = scheme.front[static_cast<size_t>(cell)];
                sheet.front.push_back(pageOf(front));
                sheet.back.push_back(pageOf(scheme.back[static_cast<size_t>(cell)]));
                sheet.spineDepth.push_back(depth * half
                                           + scheme.spineDepth[static_cast<size_t>(front.leaf)]);
                sheet.headDepth.push_back(scheme.headDepth[static_cast<size_t>(front.leaf)]);
            }
            if (edge == BindingEdge::Right) {
                // Mirrored: the spine on the other side of every page.
                for (std::vector<int> *values :
                     {&sheet.front, &sheet.back, &sheet.spineDepth, &sheet.headDepth}) {
                    for (int row = 0; row < scheme.rows; ++row) {
                        const auto begin = values->begin() + row * scheme.columns;
                        std::reverse(begin, begin + scheme.columns);
                    }
                }
            }
            sheets.push_back(std::move(sheet));
        }
    }
    return sheets;
}

double bookletMarkRoom(const MarkOptions &marks)
{
    if (!marks.cropMarks && !marks.registrationMarks)
        return 0.0;
    // A hair more, so that rounding never leaves a mark out that just fits.
    return kCropMarkOffset + std::max(kCropMarkLength, 2.0 * kRegistrationMarkRadius) + kEpsilon;
}

double bookletCreep(int depth, double paperThickness)
{
    return std::max(0, depth) * paperThickness;
}

DuplexFlip bookletFlip(QSizeF sheetSize)
{
    return turnsSideways(sheetSize, DuplexFlip::LongEdge) ? DuplexFlip::LongEdge
                                                          : DuplexFlip::ShortEdge;
}

int BookletPlan::signatureCount() const
{
    return sheets.empty() ? 0 : sheets.back().signature + 1;
}

QSizeF BookletPlan::foldedSize() const
{
    return QSizeF(sheetSize.width() / std::max(1, columns), sheetSize.height() / std::max(1, rows));
}

double BookletPlan::spineCreep(const BookletSheet &sheet, int cell) const
{
    return bookletCreep(sheet.spineDepth.at(static_cast<size_t>(cell)), paperThickness);
}

double BookletPlan::headCreep(const BookletSheet &sheet, int cell) const
{
    return bookletCreep(sheet.headDepth.at(static_cast<size_t>(cell)), paperThickness);
}

double BookletPlan::largestCreep() const
{
    double largest = 0.0;
    for (const BookletSheet &sheet : sheets) {
        for (int depth : sheet.spineDepth)
            largest = std::max(largest, bookletCreep(depth, paperThickness));
    }
    return largest;
}

BookletPlan planBooklet(const BookletSpec &spec, int pageCount, double aspectRatio)
{
    QString error = checkSheet(spec.paperSize, spec.margins);
    if (error.isEmpty() && pageCount < 1)
        error = Tr::tr("There are no pages to place.");
    if (error.isEmpty() && !(aspectRatio > 0.0 && std::isfinite(aspectRatio)))
        error = Tr::tr("The image aspect ratio must be positive.");
    if (error.isEmpty() && (spec.bleed < 0.0 || spec.markRoom < 0.0))
        error = Tr::tr("The bleed cannot be negative.");
    if (error.isEmpty() && spec.binding == Binding::Signatures && spec.sheetsPerSignature < 1)
        error = Tr::tr("A signature needs at least one sheet.");
    if (error.isEmpty() && !(spec.paperThickness >= 0.0 && std::isfinite(spec.paperThickness)))
        error = Tr::tr("The paper thickness cannot be negative.");
    if (error.isEmpty() && (spec.folds < kMinFolds || spec.folds > kMaxFolds))
        error = Tr::tr("A sheet folds once, twice or three times.");
    if (error.isEmpty() && !spec.pageSize.isEmpty()
        && !(std::isfinite(spec.pageSize.width()) && std::isfinite(spec.pageSize.height())))
        error = Tr::tr("The page size must be positive.");
    if (!error.isEmpty())
        return failedPlan(std::move(error));

    const QSizeF portrait = portraitSize(spec.paperSize);
    // How far the shape of the folded sheet is from the page's, which a page of a given size
    // leaves the least paper beside when it is nearest.
    const auto mismatch = [](const BookletPlan &plan) {
        const QSizeF folded = plan.foldedSize();
        return std::abs(std::log(folded.width() / folded.height() * plan.pageSize.height()
                                 / plan.pageSize.width()));
    };
    BookletPlan plan = pickOrientation(
        spec.orientation,
        [&](Orientation orientation) {
            return planFor(spec, orientation, portrait, aspectRatio);
        },
        [&](const BookletPlan &a, const BookletPlan &b) {
            if (a.ownPageSize)
                return mismatch(a) < mismatch(b) - 1e-9;
            const double areaA = a.pageSize.width() * a.pageSize.height();
            const double areaB = b.pageSize.width() * b.pageSize.height();
            return areaA > areaB * (1.0 + 1e-9);
        });
    if (!plan.isValid() && spec.orientation == OrientationMode::Auto && plan.ownPageSize) {
        // Neither way round holds the pages: say why for the one whose folded sheet does.
        for (Orientation orientation : {Orientation::Portrait, Orientation::Landscape}) {
            const BookletPlan other = planFor(spec, orientation, portrait, aspectRatio);
            const QSizeF folded = other.foldedSize();
            if (other.pageSize.width() <= folded.width() + kEpsilon
                && other.pageSize.height() <= folded.height() + kEpsilon)
                return other;
        }
    }
    if (!plan.isValid())
        return plan;

    plan.givenPages = pageCount;
    plan.pages = bookletPages(pageCount, pagesPerSheet(plan.folds));
    plan.sheets = imposeBooklet(plan.pageCount(),
                                spec.binding == Binding::Signatures ? spec.sheetsPerSignature : 0,
                                plan.folds, plan.edge);
    if (plan.largestCreep() >= plan.pageSize.width() / 2.0 - kEpsilon) {
        return failedPlan(Tr::tr("The creep would move the pages of the inner sheets half "
                                 "their width into the fold: the paper is too thick for so "
                                 "many sheets in one fold."));
    }
    return plan;
}

Layout bookletLayout(const BookletPlan &plan, const std::vector<GridImage> &images,
                     const MarkOptions &marks)
{
    Layout layout;
    if (!plan.isValid()) {
        layout.error = plan.error;
        return layout;
    }
    if (images.empty() || plan.givenPages > static_cast<int>(images.size())) {
        layout.error = Tr::tr("There are no pages to place.");
        return layout;
    }

    const QSizeF size = plan.sheetSize;
    const DuplexFlip flip = plan.flip();
    const QSizeF folded = plan.foldedSize();
    const double width = plan.pageSize.width();
    const double height = plan.pageSize.height();
    const double b = plan.bleed;
    const QMarginsF bleed(b, b, b, b);
    const int columns = plan.columns;
    const int rows = plan.rows;
    const int cells = columns * rows;
    // In one row, pages are centred from top to bottom between the margins.
    const double top =
        (plan.margins.top() + size.height() - plan.margins.bottom() - height) / 2.0;
    // Marks must stay inside the margins, where the printer reaches.
    const QRectF area = printableArea(size, plan.margins);
    // Beyond the sheet's edges nothing is cut off.
    constexpr double kFar = 1e6;

    // Image `page` of the booklet's pages, if any, in `frame` on `sheet`.
    const auto place = [&](Sheet &sheet, int page, const QRectF &frame, const QRectF &limit,
                           int turns) {
        const int index = plan.pages[static_cast<size_t>(page)];
        if (index < 0)
            return;
        const std::optional<Placement> placement =
            placePage(index, images[static_cast<size_t>(index)], turns, frame, limit, b);
        if (placement)
            sheet.placements.push_back(*placement);
    };

    for (const BookletSheet &booklet : plan.sheets) {
        // Each page of the front in its part of the sheet, against the spine (on the left in
        // odd columns), moved toward the spine and the head fold by its creep, past them if
        // need be; the folds round its part of the sheet cut off what passes them.
        std::vector<QRectF> frames(static_cast<size_t>(cells));
        std::vector<QRectF> limits(static_cast<size_t>(cells));
        std::vector<QRectF> trims(static_cast<size_t>(cells));
        for (int row = 0; row < rows; ++row) {
            for (int column = 0; column < columns; ++column) {
                const int cell = row * columns + column;
                const QRectF part(column * folded.width(), row * folded.height(), folded.width(),
                                  folded.height());
                const bool spineLeft = column % 2 == 1;
                const bool upsideDown = rows == 2 && row == 0;
                const double spine = plan.spineCreep(booklet, cell);
                double x = spineLeft ? part.left() - spine : part.right() - width + spine;
                double y = top;
                if (rows == 2) {
                    const double head = plan.headCreep(booklet, cell);
                    y = upsideDown ? part.bottom() - plan.headTrim - height + head
                                   : part.top() + plan.headTrim - head;
                }
                QRectF limit = part;
                if (column == 0)
                    limit.setLeft(-kFar);
                if (column == columns - 1)
                    limit.setRight(size.width() + kFar);
                if (row == 0)
                    limit.setTop(-kFar);
                if (row == rows - 1)
                    limit.setBottom(size.height() + kFar);
                frames[static_cast<size_t>(cell)] = QRectF(x, y, width, height);
                limits[static_cast<size_t>(cell)] = limit;
                trims[static_cast<size_t>(cell)] = QRectF(x, y, width, height).intersected(limit);
            }
        }
        // The pages of a side, each cut off at its folds, are one block to trim.
        QRectF block;
        for (const QRectF &trim : trims)
            block = block.united(trim);
        const Cuts cuts = cutsOf(trims, columns, rows);

        Sheet front;
        front.size = size;
        for (int cell = 0; cell < cells; ++cell) {
            const int turns = rows == 2 && cell < columns ? 2 : 0;
            place(front, booklet.front[static_cast<size_t>(cell)],
                  frames[static_cast<size_t>(cell)], limits[static_cast<size_t>(cell)], turns);
        }
        const QMarginsF room = roomIn(area, block);
        if (marks.cropMarks)
            front.cropMarks = bookletCropMarks(cuts, block, room, bleed);
        if (marks.registrationMarks)
            front.registrationMarks = registrationMarks(block, room, bleed);
        if (marks.guides)
            front.guides = foldMarks(size, columns, rows, block, room, b, cuts);
        front.trimBox = block;
        front.bleedBox = block.marginsAdded(bleed);

        // Each page of the back lies behind the page of the front on its leaf, reading
        // upright as the paper turns over (backTurns()), which on a booklet's own flip keeps
        // the pages of the top row upside down.
        Sheet back = backSheet(front, flip, QPointF());
        for (int cell = 0; cell < cells; ++cell) {
            const int row = cell / columns;
            const int ahead = row * columns + (columns - 1 - cell % columns);
            const int turns = rows == 2 && row == 0 ? 2 : 0;
            place(back, booklet.back[static_cast<size_t>(cell)],
                  behind(frames[static_cast<size_t>(ahead)], size, flip),
                  behind(limits[static_cast<size_t>(ahead)], size, flip),
                  backTurns(turns, size, flip));
        }
        layout.sheets.push_back(std::move(front));
        layout.sheets.push_back(std::move(back));
    }
    layout.duplex = flip;
    return layout;
}

QString foldingNote(int folds)
{
    switch (folds) {
    case 2:
        return Tr::tr("Fold each sheet across its middle with the first page outside and the "
                      "heads together, then at the spine; the head is cut open when the booklet "
                      "is trimmed.");
    case 3:
        return Tr::tr("Fold each sheet down its middle, then across with the first page outside "
                      "and the heads together, then at the spine; the head and the fore-edge "
                      "are cut open when the booklet is trimmed.");
    default:
        return {};
    }
}

std::vector<int> pagesOfAnotherShape(const BookletPlan &plan, const std::vector<GridImage> &images)
{
    if (!plan.isValid() || plan.pageSize.isEmpty())
        return {};
    const double page = plan.pageSize.width() / plan.pageSize.height();
    std::set<int> found;
    for (int index : plan.pages) {
        if (index < 0 || index >= static_cast<int>(images.size()))
            continue;
        const GridImage &image = images[static_cast<size_t>(index)];
        const QSizeF size = adjustedSize(image.size, image.adjust);
        if (size.isEmpty() || !std::isfinite(size.width() / size.height()))
            continue;
        if (std::abs(size.width() / size.height() / page - 1.0) > kPageShapeTolerance)
            found.insert(index);
    }
    return {found.begin(), found.end()};
}

} // namespace pk::core
