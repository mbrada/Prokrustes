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
#include <optional>
#include <set>
#include <utility>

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

// The part of the sheet a page may take: its half, inside the margins and `room` (the bleed
// and the room for marks) on its outer edges, with both halves alike. Here the right half;
// the left one mirrors it about the fold.
QRectF pageArea(QSizeF sheetSize, const QMarginsF &margins, double room)
{
    const double fold = sheetSize.width() / 2.0;
    const double face = std::max(margins.left(), margins.right()) + room;
    return QRectF(QPointF(fold, margins.top() + room),
                  QPointF(sheetSize.width() - face, sheetSize.height() - margins.bottom() - room));
}

BookletPlan planFor(const BookletSpec &spec, Orientation orientation, QSizeF portraitPaper,
                    double aspectRatio)
{
    BookletPlan plan;
    plan.orientation = orientation;
    plan.sheetSize = orientedSize(portraitPaper, orientation);
    plan.margins = spec.margins;
    plan.binding = spec.binding;
    plan.bleed = spec.bleed;
    plan.paperThickness = spec.paperThickness;

    const QRectF area = pageArea(plan.sheetSize, spec.margins, spec.bleed + spec.markRoom);
    if (area.width() <= kEpsilon || area.height() <= kEpsilon) {
        plan.error = spec.bleed > 0.0 || spec.markRoom > 0.0
                         ? Tr::tr("The margins, the bleed and the marks leave no room for the "
                                  "pages.")
                         : Tr::tr("The margins leave no room for the pages on the sheet.");
        return plan;
    }
    plan.pageSize = fitRect(aspectRatio, area).size();
    return plan;
}

// The trim, bleed and share of image `index` as a page in `frame` (the page moved by its
// creep, which may reach past the fold), turned `turns` quarters more: fitted whole and
// centred, cut off at the fold, bleeding past the frame's other edges where it reaches them.
// nullopt when nothing of it shows.
std::optional<Placement> placePage(int index, const GridImage &image, int turns,
                                   const QRectF &frame, double fold, double bleed)
{
    const ImageAdjust adjust = turned(image.adjust, turns);
    const QSizeF size = adjustedSize(image.size, adjust);
    if (size.isEmpty() || !std::isfinite(size.width() / size.height()))
        return std::nullopt;
    const QRectF picture = fitRect(size.width() / size.height(), frame);

    // The fold is on the frame's left when the frame lies right of it.
    const bool foldOnLeft = frame.center().x() >= fold;
    QRectF trim = picture;
    if (foldOnLeft)
        trim.setLeft(std::max(trim.left(), fold));
    else
        trim.setRight(std::min(trim.right(), fold));
    if (trim.width() <= kEpsilon)
        return std::nullopt;
    const QRectF share((trim.left() - picture.left()) / picture.width(), 0.0,
                       trim.width() / picture.width(), 1.0);

    const auto at = [](double a, double b) { return std::abs(a - b) <= kEpsilon; };
    QMarginsF edges(at(picture.left(), frame.left()) ? bleed : 0.0,
                    at(picture.top(), frame.top()) ? bleed : 0.0,
                    at(picture.right(), frame.right()) ? bleed : 0.0,
                    at(picture.bottom(), frame.bottom()) ? bleed : 0.0);
    if (foldOnLeft)
        edges.setLeft(0.0);
    else
        edges.setRight(0.0);
    const QRectF drawn = bleedShare(share, trim.size(), edges, uncroppedArea(adjust));
    return Placement{index, storedShare(drawn, adjust), trim, edges, adjust.quarterTurns,
                     adjust.straighten};
}

// Short dashed lines in line with the fold, beyond the bleed above and below the pages of
// `spread`, as far as `room` lets them reach; left out where there is none.
std::vector<QLineF> foldMarks(double fold, const QRectF &spread, const QMarginsF &room,
                              double bleed)
{
    const double start = bleed + kCropMarkOffset;
    std::vector<QLineF> marks;
    if (const double length = std::min(kCropMarkLength, room.top() - start); length > 0.0) {
        const double y = spread.top() - start;
        marks.emplace_back(fold, y - length, fold, y);
    }
    if (const double length = std::min(kCropMarkLength, room.bottom() - start); length > 0.0) {
        const double y = spread.bottom() + start;
        marks.emplace_back(fold, y, fold, y + length);
    }
    return marks;
}

} // namespace

std::vector<int> bookletPages(int pageCount)
{
    if (pageCount <= 0)
        return {};
    const int pages = (pageCount + 3) / 4 * 4;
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

std::vector<BookletSheet> imposeBooklet(int pages, int sheetsPerSignature)
{
    const int sheetCount = std::max(0, pages / 4);
    const int perSignature = sheetsPerSignature <= 0 ? sheetCount
                                                      : std::min(sheetsPerSignature, sheetCount);
    std::vector<BookletSheet> sheets;
    sheets.reserve(static_cast<size_t>(sheetCount));
    for (int first = 0, signature = 0; first < sheetCount; first += perSignature, ++signature) {
        const int count = std::min(perSignature, sheetCount - first);
        const int base = 4 * first;    // the signature's first page
        const int last = base + 4 * count - 1; // and its last
        for (int depth = 0; depth < count; ++depth) {
            BookletSheet sheet;
            sheet.signature = signature;
            sheet.depth = depth;
            sheet.frontLeft = last - 2 * depth;
            sheet.frontRight = base + 2 * depth;
            sheet.backLeft = base + 2 * depth + 1;
            sheet.backRight = last - 2 * depth - 1;
            sheets.push_back(sheet);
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

double BookletPlan::creep(const BookletSheet &sheet) const
{
    return bookletCreep(sheet.depth, paperThickness);
}

double BookletPlan::largestCreep() const
{
    double largest = 0.0;
    for (const BookletSheet &sheet : sheets)
        largest = std::max(largest, creep(sheet));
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
    if (!error.isEmpty())
        return failedPlan(std::move(error));

    const QSizeF portrait = portraitSize(spec.paperSize);
    BookletPlan plan = pickOrientation(
        spec.orientation,
        [&](Orientation orientation) {
            return planFor(spec, orientation, portrait, aspectRatio);
        },
        [](const BookletPlan &a, const BookletPlan &b) {
            const double areaA = a.pageSize.width() * a.pageSize.height();
            const double areaB = b.pageSize.width() * b.pageSize.height();
            return areaA > areaB * (1.0 + 1e-9);
        });
    if (!plan.isValid())
        return plan;

    plan.givenPages = pageCount;
    plan.pages = bookletPages(pageCount);
    plan.sheets = imposeBooklet(plan.pageCount(),
                                spec.binding == Binding::Signatures ? spec.sheetsPerSignature : 0);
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
    const double fold = plan.fold();
    const double width = plan.pageSize.width();
    const double height = plan.pageSize.height();
    const double b = plan.bleed;
    const QMarginsF bleed(b, b, b, b);
    // Pages lie against the fold, centred from top to bottom between the margins.
    const double top =
        (plan.margins.top() + size.height() - plan.margins.bottom() - height) / 2.0;
    // Marks must stay inside the margins, where the printer reaches.
    const QRectF area = printableArea(size, plan.margins);
    // Each back reads upright as the paper turns over (backTurns()); on a booklet's own flip
    // that is no turn at all.
    const int turnsOfBacks = backTurns(0, size, flip);

    // Image `page` of the booklet's pages, if any, in `frame` on `sheet`.
    const auto place = [&](Sheet &sheet, int page, const QRectF &frame, int turns) {
        const int index = plan.pages[static_cast<size_t>(page)];
        if (index < 0)
            return;
        const std::optional<Placement> placement =
            placePage(index, images[static_cast<size_t>(index)], turns, frame, fold, b);
        if (placement)
            sheet.placements.push_back(*placement);
    };

    for (const BookletSheet &booklet : plan.sheets) {
        // Each page moved toward the fold by the creep, past it if need be.
        const double creep = plan.creep(booklet);
        const QRectF left(fold - width + creep, top, width, height);
        const QRectF right(fold - creep, top, width, height);
        // The two pages of a side, each cut off at the fold, are one piece to trim.
        const QRectF spread(QPointF(left.left(), top), QPointF(right.right(), top + height));

        Sheet front;
        front.size = size;
        place(front, booklet.frontLeft, left, 0);
        place(front, booklet.frontRight, right, 0);
        const QMarginsF room = roomIn(area, spread);
        if (marks.cropMarks)
            front.cropMarks = cropMarks(spread, room, bleed);
        if (marks.registrationMarks)
            front.registrationMarks = registrationMarks(spread, room, bleed);
        if (marks.guides)
            front.guides = foldMarks(fold, spread, room, b);
        front.trimBox = spread;
        front.bleedBox = spread.marginsAdded(bleed);

        // Each page of the back lies behind the page of the front it backs.
        Sheet back = backSheet(front, flip, QPointF());
        place(back, booklet.backLeft, behind(right, size, flip), turnsOfBacks);
        place(back, booklet.backRight, behind(left, size, flip), turnsOfBacks);
        layout.sheets.push_back(std::move(front));
        layout.sheets.push_back(std::move(back));
    }
    layout.duplex = flip;
    return layout;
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
