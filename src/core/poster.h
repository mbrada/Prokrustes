#pragma once

#include <QMarginsF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <vector>

namespace bb::core {

enum class Orientation { Portrait, Landscape };
enum class OrientationMode { Auto, Portrait, Landscape };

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
    QSizeF posterSize;
    int columns = 0;
    int rows = 0;
    std::vector<PosterTile> tiles; // row by row, top-left first

    bool isValid() const { return error.isEmpty(); }
    int sheetCount() const { return static_cast<int>(tiles.size()); }
};

// Sheets are filled from the top-left corner of the poster; the last column and
// row get whatever is left. With OrientationMode::Auto the orientation that
// needs fewer sheets wins, portrait on a tie.
PosterPlan planPoster(const PosterSpec &spec);

// Upper bound on sheets per poster, so a typo in the size cannot hang the app.
inline constexpr int kMaxPosterSheets = 2500;

// Assembly label of a sheet: row letters + column number ("A1", "C12", "AA3").
QString tileLabel(int row, int column);

} // namespace bb::core
