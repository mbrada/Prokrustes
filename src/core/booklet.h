// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/grid.h"
#include "core/layout.h"
#include "core/sheet.h"

#include <QMarginsF>
#include <QSize>
#include <QSizeF>
#include <QString>

#include <vector>

// Booklets: the pages of a document on both sides of sheets that are folded in half once or
// more and bound at the last fold, the spine.
namespace pk::core {

// How the folded sheets of a booklet are bound.
enum class Binding {
    // Every sheet nested inside the one before it and stitched through the fold.
    SaddleStitch,
    // Sections (signatures) of a few sheets each: each nested and folded like a small saddle
    // stitched booklet, the sections stacked in order and sewn or glued at the spine.
    Signatures,
};

// The edge a booklet is bound at as it lies before its reader: the left for books read left
// to right, the right for books read right to left, such as Hebrew, Arabic and manga, whose
// page order and sides mirror the others'.
enum class BindingEdge { Left, Right };

// How often each sheet is folded in half, every fold across the one before: once for two pages
// to each side (a folio, four pages a sheet), twice for four (a quarto, eight pages), three
// times for eight (an octavo, sixteen pages). The last fold is the spine; the others are cut
// open when the folded sheets are trimmed: the second at the head, the first of three at the
// fore-edge.
inline constexpr int kMinFolds = 1;
inline constexpr int kMaxFolds = 3;

// The pages on each side of a sheet folded `folds` times (kMinFolds to kMaxFolds), as columns
// × rows of pages standing as they read: 2 × 1, 2 × 2 and 4 × 2. The spine runs between
// columns 0 and 1 (and 2 and 3); with two rows the head fold runs between them.
QSize foldedPages(int folds);

// The pages on both sides of a sheet folded `folds` times: 4, 8 or 16.
int pagesPerSheet(int folds);

// Sheets in a signature unless told otherwise: four, sixteen pages folded once.
inline constexpr int kDefaultSheetsPerSignature = 4;

// A page whose shape (width / height) differs from the booklet's page by more than this share
// prints noticeably smaller than the page: worth a warning (pagesOfAnotherShape()).
inline constexpr double kPageShapeTolerance = 0.01;

// Input for imposing a booklet. Lengths in points.
struct BookletSpec
{
    QSizeF paperSize; // either orientation; it is normalised
    // Kept free on the outer edges of each side of a sheet; none at the folds inside it. The
    // wider of the left and right margins (and with two rows of the top and bottom ones) keeps
    // all pages of a side the same size.
    QMarginsF margins;
    OrientationMode orientation = OrientationMode::Auto;
    Binding binding = Binding::SaddleStitch;
    int sheetsPerSignature = kDefaultSheetsPerSignature; // for Binding::Signatures
    double paperThickness = 0.0; // for the creep (bookletCreep()); 0 for none
    BindingEdge edge = BindingEdge::Left;
    int folds = 1; // kMinFolds to kMaxFolds
    // The trimmed page, turned to the shape of the pages (portrait pages get an upright one);
    // empty for pages as large as the folded sheet holds.
    QSizeF pageSize;
    // Picture past the top, bottom and outer edge of each page; none at the spine.
    double bleed = 0.0;
    // Kept free beyond the bleed on the outer edges for crop and registration marks
    // (bookletMarkRoom()), so that they fit beside pages that fill their part otherwise.
    double markRoom = 0.0;
};

// The room crop or registration marks of `marks` need beyond the bleed, or 0 without them.
double bookletMarkRoom(const MarkOptions &marks);

// One sheet of a booklet: where it goes in the binding and which pages it carries.
struct BookletSheet
{
    int signature = 0; // its signature, from 0; a saddle stitch is one
    int depth = 0;     // its place in its signature from the outside: 0 for the outermost
    // The booklet's pages, from 0 in reading order, on each side: the columns × rows of
    // foldedPages(), row by row from the top left as the side prints. The front is the outside
    // of the folded sheet, which carries its signature's first page on the outermost sheet;
    // the back its inside, seen after turning the sheet over left to right: the page in column
    // c of the back lies behind the one in column columns - 1 - c of the front, in the same
    // row. With two rows the pages of the top row stand upside down, heads to heads with
    // those of the row below.
    std::vector<int> front;
    std::vector<int> back;
    // For each page of the front, and the one behind it on the same leaf: how many leaves
    // wrap round its leaf at the spine and at the head fold, the depth of its creep toward
    // each (bookletCreep()).
    std::vector<int> spineDepth;
    std::vector<int> headDepth;
};

// The pages of a booklet of `pageCount` pages in reading order, made up to whole sheets of
// `perSheet` pages (pagesPerSheet()): each page's index among the given ones, or -1 for a
// blank. The blanks go before the last page, so that it stays the back cover; a single page
// is the front cover alone, with the blanks after it. Empty without pages.
std::vector<int> bookletPages(int pageCount, int perSheet = 4);

// The sheets of a booklet of `pages` pages (a multiple of pagesPerSheet(folds)), each sheet
// folded `folds` times, bound at `edge`, in signatures of `sheetsPerSignature` sheets each,
// the last one with only the sheets the remaining pages need; 0 or less stands for one
// signature of every sheet, a saddle stitch. Every signature is a small booklet of the next
// pages, its folded sheets nested one inside the other: the outermost carries the first and
// the last of its pages, the next one in those after and before them, and so on. Sheets come
// in the order they are stacked: each signature from its outermost sheet in, signature after
// signature.
//
// Where each page of a sheet goes follows from unfolding the folded sheet, a stack of leaves
// read from the top, with the spine at the left: the last fold, the spine, opens at the left
// edge, the one before it, the head, at the top, and the first of three, the fore-edge, at
// the right; each opening turns the top half of the leaves over onto the paper beyond the
// edge, mirrored. This gives the common schemes: for a quarto 5 4 upside down over 8 1 on the
// front, 3 6 over 2 7 on the back; for an octavo 5 12 9 8 over 4 13 16 1, and 7 10 11 6 over
// 2 15 14 3. A booklet bound at the right has the columns of both sides mirrored.
std::vector<BookletSheet> imposeBooklet(int pages, int sheetsPerSignature, int folds = 1,
                                        BindingEdge edge = BindingEdge::Left);

// How far the pages of a leaf move toward a fold for creep, when `depth` leaves of their
// signature wrap round it there: `depth` × `paperThickness`.
//
// Folded and pressed flat, each leaf wraps round the leaves inside it: on each side of the
// spine its paper first spans half the thickness of the pile it wraps, one paper thickness
// for every pair of leaves inside it, before running on toward the face. So a sheet with
// `inner` sheets inside it reaches `inner` × thickness less far toward the face than the
// innermost sheet, and the inner sheets stick out past the outer ones until the face is
// trimmed even with the outermost sheet. A page lying `x` from its sheet's fold then lies `x`
// - `inner` × thickness from the spine, and to keep every page the same distance from the
// trimmed face, a page on the sheet at `depth` moves toward its fold by
// (inner of the outermost - inner of its sheet) × thickness = `depth` × thickness.
// The outermost leaves stay put; each pair in moves one thickness more. Signatures are folded
// one by one, so the depth counts within a signature. A sheet folded more than once is a
// pile of its own at its later folds: a quarto is two layers when it folds at the spine, so
// its inner pair of leaves moves one thickness, and the inner sheets of its signature two,
// four and so on; an octavo is four layers there and two at the head, whose inner pair of
// leaves moves one thickness toward the head for the same reason. The first fold of a sheet
// wraps a single layer and moves nothing; the creep of each fold grows with the layers it
// wraps (BookletSheet::spineDepth, headDepth).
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
    QSizeF sheetSize; // paper size in the chosen orientation; it folds in halves
    QMarginsF margins;
    Binding binding = Binding::SaddleStitch;
    BindingEdge edge = BindingEdge::Left;
    int folds = 1;
    int columns = 2; // pages across each side, standing as they read (foldedPages())
    int rows = 1;    // and down
    // The finished page: as large as the folded sheet holds inside the margins, the bleed and
    // the room for marks with the shape of the first page, or the size asked for.
    QSizeF pageSize;
    bool ownPageSize = false; // the size was asked for
    // With two rows: from the head of each page to the head fold, which is cut open there;
    // at least the bleed, the pages centred in their part of the sheet where the margins,
    // the bleed and the marks at their feet let them.
    double headTrim = 0.0;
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
    // The part of the sheet each page lies in, the size of the folded sheet before trimming.
    QSizeF foldedSize() const;
    // How far page `cell` of `sheet` (and the one behind it) moves toward the spine and
    // toward the head fold for creep (bookletCreep()).
    double spineCreep(const BookletSheet &sheet, int cell) const;
    double headCreep(const BookletSheet &sheet, int cell) const;
    // How far the pages of the innermost leaves move toward the spine; 0 without creep.
    double largestCreep() const;
    DuplexFlip flip() const { return bookletFlip(sheetSize); }
};

// Plans a booklet of `pageCount` pages whose first page has `aspectRatio` (width / height):
// the pages of foldedPages() on each side of a sheet that folds in halves `folds` times. Each
// page lies in its part of the sheet against the spine; without two rows it is centred from
// top to bottom between the margins, with them it lies `headTrim` from the head fold, and the
// row above mirrors the row below. Without a page size each page is as large as fits inside
// the margins (the wider of left and right, and of top and bottom with two rows, none at the
// folds), the bleed (none at the spine) and the room for marks, so a page of the size of the
// folded sheet prints at its size without margins; with OrientationMode::Auto the
// orientation that prints the pages larger wins. A page size of one's own must fit inside the
// margins and the bleed, marks or not, or the plan is an error; Auto takes the orientation
// whose folded sheet has the shape nearer the page's. Portrait wins a tie. Creep that would
// move pages half their width or more into the spine is an error.
BookletPlan planBooklet(const BookletSpec &spec, int pageCount, double aspectRatio);

// The sheets of a valid plan with `images` as its pages in order (Placement::image is an index
// into `images`), each sheet's front followed by its back (Sheet::back) for printing both
// sides, turned over on BookletPlan::flip() (Layout::duplex). Each page is fitted whole into
// its page and centred there, turned upside down in the top row of two; a page whose shape
// differs leaves paper beside it, and an image without a size leaves its page blank. Pages
// move toward the spine and the head fold by their creep, and what passes a fold is cut off
// there. Pictures bleed past the edges of the page where they reach them, never at the spine
// and at a fold that is cut open (the head, the fore-edge between two pages) only as far as
// the fold. Crop marks go round the pages of each side as one block, with marks beside it in
// line with the cuts inside it, the trim and bleed boxes round the block; fold marks
// (Sheet::guides, with MarkOptions::guides) at both ends of every fold on the front that is
// no cut. A back has the front's crop and registration marks and boxes behind them
// (backSheet()). An invalid plan gives a layout with its error.
Layout bookletLayout(const BookletPlan &plan, const std::vector<GridImage> &images,
                     const MarkOptions &marks = {});

// How to fold the sheets of a booklet folded `folds` times, for the window's summary and batch
// reports, translated: across first, with the first page outside and the heads together, at
// the spine last, and which folds are cut open. Empty for a single fold, which needs no
// telling.
QString foldingNote(int folds);

// The images, laid out as pages by `plan`, whose shape differs from the page's by more than
// kPageShapeTolerance, so that they print smaller than the page, with paper beside them:
// their indices in `images`, in order. Images without a size are left out.
std::vector<int> pagesOfAnotherShape(const BookletPlan &plan, const std::vector<GridImage> &images);

} // namespace pk::core
