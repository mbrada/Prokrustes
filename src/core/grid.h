// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "core/duplex.h"
#include "core/layout.h"
#include "core/sheet.h"

#include <QDate>
#include <QMarginsF>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <vector>

namespace pk::core {

// How the cells of a grid are given.
enum class GridCells {
    Count, // GridSpec::columns × GridSpec::rows cells share the sheet inside its margins
    Size,  // cells of GridSpec::cellSize, as many as fit
    // GridSpec::columns × rows cells of GridSpec::cellSize, the top-left one at
    // GridSpec::firstCell: where a sheet of labels has its labels
    Placed,
};

// How a photo fills its cell, which is always the piece that gets cut out.
enum class CellSizing {
    Fit,  // the whole photo, as large as fits; paper shows beside it in the cell
    Fill, // covers the cell; the photo is cut to the cell's shape
};

// Input for printing photos in a grid of equal cells, as many sheets as they need.
// Lengths in points.
struct GridSpec
{
    QSizeF paperSize; // either orientation; it is normalised
    QMarginsF margins;
    OrientationMode orientation = OrientationMode::Auto;
    GridCells cells = GridCells::Count;
    int columns = 2; // for GridCells::Count and Placed
    int rows = 2;
    QSizeF cellSize; // for GridCells::Size and Placed, width × height
    // For GridCells::Placed: the top-left corner of the top-left cell, from the sheet's
    // top-left corner. The cells, and their bleed, must lie inside the margins.
    QPointF firstCell;
    // Paper between neighbouring cells. 0 means one cut between them, so the bleed runs
    // round the outside of the grid only; otherwise every cell is cut out on its own and
    // the gap must hold the bleed of both cells.
    double columnGap = 0.0;
    double rowGap = 0.0;
    CellSizing sizing = CellSizing::Fill;
    double bleed = 0.0;
    // Turns a photo a quarter clockwise when it lies differently from its cell, and
    // lets cells of a given size lie either way, whichever fits more.
    bool autoRotate = true;
    // For cells of a given size that turn: a second grid of cells lying the other way
    // beside the first, when the two fit more cells on a sheet than one grid does. A cut
    // right across the sheet parts them, so a guillotine still cuts every cell; with a
    // bleed but no gap, they lie twice the bleed apart, so each picture bleeds there.
    bool mixedOrientation = false;
};

// Cells of one size and orientation in columns and rows: a whole grid, or one of the
// two of a plan that mixes orientations.
struct GridBlock
{
    int columns = 0;
    int rows = 0;
    QSizeF cellSize;
    int firstCell = 0; // where its cells start in GridPlan::cells, row by row

    int cellCount() const { return columns * rows; }
};

struct GridPlan
{
    QString error; // empty when the plan is usable
    Orientation orientation = Orientation::Portrait;
    QSizeF sheetSize; // paper size in the chosen orientation
    QMarginsF margins;
    // Those of the first block, which is the whole grid unless the plan mixes orientations.
    int columns = 0;
    int rows = 0;
    QSizeF cellSize;
    double columnGap = 0.0;
    double rowGap = 0.0;
    CellSizing sizing = CellSizing::Fill;
    double bleed = 0.0;
    bool autoRotate = true;
    // One block, or two with cells lying different ways: the first above the second or
    // to its left, each centred on the other.
    std::vector<GridBlock> blocks;
    // The cells of every sheet, block by block, each row by row from its top-left
    // corner: where the cuts go.
    std::vector<QRectF> cells;

    bool isValid() const { return error.isEmpty(); }
    int cellsPerSheet() const { return static_cast<int>(cells.size()); }
    bool mixesOrientations() const { return blocks.size() > 1; }
};

// Places the grid of cells on a sheet, centred inside the margins with the bleed kept
// inside them too, or for GridCells::Placed where the spec puts it, an error when that
// is not inside them. With OrientationMode::Auto the orientation with more cells wins,
// then the one that prints a photo with `aspectRatio` (width / height) larger; the
// same decides which way cells of a given size lie with GridSpec::autoRotate.
// Portrait, and cells as given, win a tie. GridSpec::mixedOrientation adds a second
// block only when that fits more cells; of such plans, the first with the most cells
// wins: one block above the other before side by side, the cells as given first.
GridPlan planGrid(const GridSpec &spec, double aspectRatio = 1.5);

// A photo for a grid: its size as stored (in pixels, or any unit) and the adjustment.
struct GridImage
{
    QSizeF size;
    ImageAdjust adjust;
    QString caption; // under the photo on a contact sheet; empty for its name and size
    QString name;    // the file's name, for captions (core/text.h, contactCaption())
    QDate taken;     // the day it was taken, from its EXIF data; invalid when unknown
    // A drawing: its size is its natural size, no pixel count, so a contact sheet names it
    // alone, and it prints as large as the print resolution needs (imageResolutions()).
    bool vector = false;
    // A drawing that the output keeps as vectors (render::keepsVectors()): sharp at any
    // size, it has no resolution and never prints soft. Other drawings are rendered.
    bool keepsVectors = false;
};

// For gridLayout()'s `copies`: as many copies of each image as fill a sheet.
inline constexpr int kFillSheet = 0;

// `copies` cells per image (kFillSheet: a sheet of each), in the order of the images, on
// as many sheets as they need; Placement::image is the index into `images`. In a plan that
// mixes orientations, the photos of a sheet take cells lying their way where they can, so
// that as few as possible turn; a photo leaves its place in the order only for that. The
// cells of an image without a size stay empty. A photo bleeds on every edge with a gap, or with
// no photo, beyond it. Marks show each cut once, around the cells in use, as far as the
// margins leave room. An invalid plan, no images or a negative number of copies give a
// layout with an error.
// With `backs` on, the images part into fronts and backs (duplexImages()) and every sheet
// of fronts is followed by its back (backSheet()): each front's back image fills the cell
// behind it, by the same rules, turned with backTurns() and then to lie like the cell, and
// bleeds where the front does. A front without a back image leaves its back blank.
Layout gridLayout(const GridPlan &plan, const std::vector<GridImage> &images,
                  const MarkOptions &marks = {}, int copies = 1, const BackSettings &backs = {});

// How many cells each image gets with `copies` in a grid of `plan`: `copies` itself, or
// the cells of a sheet for kFillSheet.
int copiesPerImage(const GridPlan &plan, int copies);

// The shape (width / height) of the first photo with a size, after its adjustment, for
// choosing the orientation of a grid; 1.5 when no photo has one.
double typicalAspectRatio(const std::vector<GridImage> &images);

} // namespace pk::core
