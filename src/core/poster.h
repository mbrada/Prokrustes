// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "core/layout.h"
#include "core/sheet.h"

#include <QMarginsF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <optional>
#include <vector>

namespace pk::core {

// Input for splitting one large image across several sheets. Lengths in points.
struct PosterSpec
{
    QSizeF posterSize; // final size of the assembled poster
    QSizeF paperSize;  // sheet size in either orientation; it is normalised
    // Border of each sheet that stays free of the image: printer hardware margins
    // plus room for marks. Relative to the sheet as printed (after orientation).
    QMarginsF margins;
    double overlap = 0.0; // how far neighbouring sheets overlap, for gluing
    OrientationMode orientation = OrientationMode::Auto;
    // Picture past the outer edges of the poster, in the margins of the outer sheets,
    // so trimming the assembled poster leaves no white edge.
    double bleed = 0.0;
};

struct PosterTile
{
    int row = 0;
    int column = 0;
    QRectF source; // part of the poster on this sheet, in poster coordinates
    QRectF target; // where that part lands on the sheet, in sheet coordinates
};

struct PosterPlan
{
    QString error; // empty when the plan is usable
    Orientation orientation = Orientation::Portrait;
    QSizeF sheetSize; // paper size in the chosen orientation
    QMarginsF margins;
    double overlap = 0.0;
    double bleed = 0.0;
    QSizeF posterSize;
    int columns = 0;
    int rows = 0;
    std::vector<PosterTile> tiles; // row by row, top-left first

    bool isValid() const { return error.isEmpty(); }
    int sheetCount() const { return static_cast<int>(tiles.size()); }

    // Share of a full sheet's image width that the last column uses: 1.0 when it
    // is full or there is only one column. lastRowUsage() is the same for height.
    double lastColumnUsage() const;
    double lastRowUsage() const;
    // The width of the last column when it uses less than kThinStripUsage of its sheets,
    // which is worth a warning; nullopt when it uses enough. thinLastRow() gives the height
    // of the last row the same way.
    std::optional<double> thinLastColumn() const;
    std::optional<double> thinLastRow() const;
};

// Sheets are filled from the top-left corner of the poster; the last column and
// row get whatever is left. With OrientationMode::Auto the orientation that
// needs fewer sheets wins, portrait on a tie.
PosterPlan planPoster(const PosterSpec &spec);

// The largest poster with the given aspect ratio (width / height) that fits on
// at most `columns` x `rows` sheets, so the limited direction fills its sheets
// completely. 0 leaves that direction unlimited, but not both. spec.posterSize
// is ignored. With OrientationMode::Auto the orientation that gives the larger
// poster wins, portrait on a tie.
PosterPlan planPosterToFit(const PosterSpec &spec, double aspectRatio, int columns, int rows);

// The sheets of a valid plan, one per tile, ready to render. Crop marks sit at the
// corners of the image area, guides show where the next sheet overlaps, and the bottom
// margin carries the assembly label ("B2  ·  5 / 12") when it is wide enough. The
// poster shows the image after `adjust`; plan it with the adjusted aspect ratio. With a
// bleed, the outer sheets carry picture past the poster's edges.
// An invalid plan gives a layout with its error. `assemblySheet` adds
// posterAssemblySheet() after the poster's own sheets.
Layout posterLayout(const PosterPlan &plan, const MarkOptions &marks = {},
                    const ImageAdjust &adjust = {}, bool assemblySheet = false);

// An overview for putting the poster together, on a sheet of the plan's paper: the poster
// small under a title, with the outline of the part each sheet carries and the sheet's
// name ("B2") in it. Where neighbouring sheets overlap, their outlines run side by side.
// The sheet lies the way that shows the poster larger. Empty for an invalid plan.
Sheet posterAssemblySheet(const PosterPlan &plan, const ImageAdjust &adjust = {});

// Upper bound on sheets per poster, so a typo in the size cannot hang the app.
inline constexpr int kMaxPosterSheets = 2500;

// A last column or row using less than this share of its sheets is worth a warning.
inline constexpr double kThinStripUsage = 0.25;

// Assembly label of a sheet: row letters + column number ("A1", "C12", "AA3").
QString tileLabel(int row, int column);

} // namespace pk::core
