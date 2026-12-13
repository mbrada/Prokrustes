// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/grid.h"
#include "core/layout.h"
#include "core/sheet.h"

#include <QMarginsF>
#include <QSizeF>
#include <QString>

#include <vector>

// Booklets: the pages of a document two to each side of a sheet, for folding the sheets down
// their middle and binding them at the fold.
namespace pk::core {

// How the folded sheets of a booklet are bound.
enum class Binding {
    // Every sheet nested inside the one before it and stitched through the fold.
    SaddleStitch,
    // Sections (signatures) of a few sheets each: each nested and folded like a small saddle
    // stitched booklet, the sections stacked in order and sewn or glued at the spine.
    Signatures,
};

// Sheets in a signature unless told otherwise: four, sixteen pages.
inline constexpr int kDefaultSheetsPerSignature = 4;

// A page whose shape (width / height) differs from the booklet's page by more than this share
// prints noticeably smaller than the page: worth a warning (pagesOfAnotherShape()).
inline constexpr double kPageShapeTolerance = 0.01;

// Input for imposing a booklet. Lengths in points.
struct BookletSpec
{
    QSizeF paperSize; // either orientation; it is normalised
    // Kept free on the outer edges of each side of a sheet; none at the fold, where the pages
    // meet. The wider of the left and right margins keeps both pages of a side the same size.
    QMarginsF margins;
    OrientationMode orientation = OrientationMode::Auto;
    Binding binding = Binding::SaddleStitch;
    int sheetsPerSignature = kDefaultSheetsPerSignature; // for Binding::Signatures
    double paperThickness = 0.0; // for the creep (bookletCreep()); 0 for none
    // Picture past the top, bottom and outer edge of each page; none at the fold.
    double bleed = 0.0;
    // Kept free beyond the bleed on the outer edges for crop and registration marks
    // (bookletMarkRoom()), so that they fit beside pages that fill their half otherwise.
    double markRoom = 0.0;
};

// The room crop or registration marks of `marks` need beyond the bleed, or 0 without them.
double bookletMarkRoom(const MarkOptions &marks);

// One sheet of a booklet: where it goes in the binding and which pages it carries.
struct BookletSheet
{
    int signature = 0; // its signature, from 0; a saddle stitch is one
    int depth = 0;     // its place in its signature from the outside: 0 for the outermost
    // The booklet's pages, from 0 in reading order, left and right of the fold. The front is
    // the outside of the folded sheet; the back its inside as a reader opens it, seen after
    // turning the sheet over about its fold: backLeft is behind frontRight and backRight
    // behind frontLeft.
    int frontLeft = 0;
    int frontRight = 0;
    int backLeft = 0;
    int backRight = 0;
};

// The pages of a booklet of `pageCount` pages in reading order, made up to whole sheets of
// four pages: each page's index among the given ones, or -1 for a blank. The blanks go before
// the last page, so that it stays the back cover; a single page is the front cover alone,
// with the blanks after it. Empty without pages.
std::vector<int> bookletPages(int pageCount);

// The sheets of a booklet of `pages` pages (a multiple of four), in signatures of
// `sheetsPerSignature` sheets each, the last one with only the sheets the remaining pages
// need; 0 or less stands for one signature of every sheet, a saddle stitch. Every signature
// is a small saddle stitched booklet of the next pages: its outermost sheet carries its
// first two and last two pages, the next sheet in the two after and before those, and so
// on. Sheets come in the order they are stacked: each signature from its outermost sheet
// in, signature after signature.
std::vector<BookletSheet> imposeBooklet(int pages, int sheetsPerSignature);

// How far the pages of a sheet `depth` sheets inside the outermost one of its signature move
// toward the fold, for creep: `depth` × `paperThickness`.
//
// Folded and pressed flat, each sheet wraps round the sheets inside it: on each side of the
// spine its paper first spans half the thickness of the pile it wraps, one paper thickness
// for every sheet inside it, before running on toward the face. So a sheet with `inner`
// sheets inside it reaches `inner` × thickness less far toward the face than the innermost
// sheet, and the inner sheets stick out past the outer ones until the face is trimmed even
// with the outermost sheet. A page lying `x` from its sheet's fold then lies `x` - `inner` ×
// thickness from the spine, and to keep every page the same distance from the trimmed face,
// a page on the sheet at `depth` moves toward its fold by
// (inner of the outermost - inner of its sheet) × thickness = `depth` × thickness.
// The outermost sheet stays put; each sheet in moves one thickness more. Signatures are
// folded one by one, so `depth` counts within a signature.
double bookletCreep(int depth, double paperThickness);

// The edge a booklet's sheet of `sheetSize` turns over on between its sides: the one on which
// it turns left to right about its fold (turnsSideways()), so that both sides print upright
// as a reader opens the booklet: the short edge of a sheet lying across, the long edge of an
// upright one.
DuplexFlip bookletFlip(QSizeF sheetSize);

struct BookletPlan
{
    QString error; // empty when the plan is usable
    Orientation orientation = Orientation::Landscape;
    QSizeF sheetSize; // paper size in the chosen orientation; it folds down its middle
    QMarginsF margins;
    Binding binding = Binding::SaddleStitch;
    // The finished page, as large as half a sheet holds inside the margins, the bleed and the
    // room for marks with the shape of the first page.
    QSizeF pageSize;
    double bleed = 0.0;
    double paperThickness = 0.0;
    int givenPages = 0;            // the pages to print
    std::vector<int> pages;        // bookletPages(): the given ones, and blanks
    std::vector<BookletSheet> sheets; // imposeBooklet()

    bool isValid() const { return error.isEmpty(); }
    int pageCount() const { return static_cast<int>(pages.size()); } // blanks included
    int sheetCount() const { return static_cast<int>(sheets.size()); }
    int blankPages() const { return pageCount() - givenPages; }
    int signatureCount() const;
    // Where the sheet folds: down its middle.
    double fold() const { return sheetSize.width() / 2.0; }
    // How far the pages of `sheet` move toward the fold (bookletCreep()).
    double creep(const BookletSheet &sheet) const;
    // How far the pages of the innermost sheets move; 0 without creep.
    double largestCreep() const;
    DuplexFlip flip() const { return bookletFlip(sheetSize); }
};

// Plans a booklet of `pageCount` pages whose first page has `aspectRatio` (width / height):
// two pages side by side on each side of a sheet that folds down its middle. Each page is as
// large as fits in its half of the sheet inside the margins, the bleed and the room for marks,
// against the fold and centred from top to bottom, so a page of the size of half the sheet
// prints at its size without margins. With OrientationMode::Auto the orientation that prints
// the pages larger wins, portrait on a tie. Creep that would move pages half their width or
// more into the fold is an error.
BookletPlan planBooklet(const BookletSpec &spec, int pageCount, double aspectRatio);

// The sheets of a valid plan with `images` as its pages in order (Placement::image is an index
// into `images`), each sheet's front followed by its back (Sheet::back) for printing both
// sides, turned over on BookletPlan::flip() (Layout::duplex). Each page is fitted whole into
// its page and centred there; a page whose shape differs leaves paper beside it, and an image
// without a size leaves its page blank. Pages move toward the fold by their sheet's creep,
// and what passes the fold is cut off there. Pictures bleed past the top, bottom and outer
// edge of the page where they reach it, never at the fold. Crop marks go round the two pages
// of each side as one piece, the trim and bleed boxes with them; fold marks (Sheet::guides,
// with MarkOptions::guides) at both ends of the fold on the front. A back has the front's
// crop and registration marks and boxes behind them (backSheet()). An invalid plan gives a
// layout with its error.
Layout bookletLayout(const BookletPlan &plan, const std::vector<GridImage> &images,
                     const MarkOptions &marks = {});

// The images, laid out as pages by `plan`, whose shape differs from the page's by more than
// kPageShapeTolerance, so that they print smaller than the page, with paper beside them:
// their indices in `images`, in order. Images without a size are left out.
std::vector<int> pagesOfAnotherShape(const BookletPlan &plan, const std::vector<GridImage> &images);

} // namespace pk::core
