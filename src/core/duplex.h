// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"

#include <QLineF>
#include <QMarginsF>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <vector>

// Printing on both sides of the paper: pieces such as business cards with a back.
namespace pk::core {

// Which images print on the backs of the pieces.
enum class BackImages {
    None,  // one side only
    Last,  // the last image, on the back of every piece
    Pairs, // the images in pairs: each front followed by its back
};

struct BackSettings
{
    BackImages images = BackImages::None;
    DuplexFlip flip = DuplexFlip::LongEdge;
    // Moves everything on the backs right and down, as one looks at the back, for a
    // printer that prints the second side that far off; negative values go left and up.
    QPointF offset;

    bool isOn() const { return images != BackImages::None; }
    bool operator==(const BackSettings &) const = default;
};

// The images of the fronts, in order, and the image on the back of each.
struct DuplexImages
{
    std::vector<int> fronts;
    std::vector<int> backs; // one for each front; -1 for a front without a back
};

// How `count` images part into fronts and backs: with BackImages::Last the last image is
// the back of every other, with Pairs every second image is the back of the one before
// it and an odd image at the end has none; otherwise every image is a front without a
// back. With Last and a single image there are no fronts.
DuplexImages duplexImages(int count, BackImages images);

// Whether the last of `count` images printed with `images` on the backs is a front without
// its back, as an odd one at the end of pairs is: worth a warning.
bool lastBackMissing(int count, BackImages images);

// Whether a sheet of `sheetSize` turning over on `flip` turns left to right, so that
// its back mirrors the front sideways, or top to bottom. On its long edge an upright
// sheet turns sideways and one lying across top to bottom; a square sheet counts as
// upright.
bool turnsSideways(QSizeF sheetSize, DuplexFlip flip);

// Where what lies at `rect` on the front of a sheet of `sheetSize` lies on its back, which
// the printer prints upright as one sees it after turning the paper over on `flip`.
QRectF behind(const QRectF &rect, QSizeF sheetSize, DuplexFlip flip);
QPointF behind(QPointF point, QSizeF sheetSize, DuplexFlip flip);
QLineF behind(const QLineF &line, QSizeF sheetSize, DuplexFlip flip);
// The margins round a rectangle after behind(): edges that trade sides trade margins.
QMarginsF behind(const QMarginsF &margins, QSizeF sheetSize, DuplexFlip flip);

// The clockwise quarter turns, 0 to 3, of a back on its sheet when the front lies turned
// `frontTurns` on the other side, so that the back reads upright when the piece turns
// over on its own side, as business cards and postcards do (head to head).
int backTurns(int frontTurns, QSizeF sheetSize, DuplexFlip flip);

// The back of `front` before any picture: its crop marks, registration marks and page
// boxes behind it, moved by `offset` (BackSettings::offset), so they line up with the
// front's when held against the light. Cut lines, guides and labels stay on the front.
Sheet backSheet(const Sheet &front, DuplexFlip flip, QPointF offset);

// `placement` moved by `offset`.
Placement shifted(Placement placement, QPointF offset);

} // namespace pk::core
