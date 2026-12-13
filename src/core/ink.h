// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"
#include "core/units.h"

#include <QRect>

#include <memory>
#include <vector>

// Total ink coverage: the inks of a CMYK colour added up, cyan + magenta + yellow + black,
// from 0 to 400 %. Paper takes only so much ink before it smears, sets off on the next sheet
// or dries too slowly, so every press has a limit: about 330 % on coated paper and 300 % on
// uncoated. See docs/adr/0003-colour-management.md.
namespace pk::core {

// The limits ColourSettings::inkLimit takes, in percent: from one ink to all four.
inline constexpr int kMinInkLimit = 100;
inline constexpr int kMaxInkLimit = 400;

// The side, at print size, of the smallest square of a picture whose ink counts: the ink of
// a picture is the most that any such square gets on average, so that isolated pixels, thin
// lines and small text, which do not soak the paper, do not count.
inline constexpr double kInkSquareSide = mmToPt(1.0);

// The ink of a picture, coarse: a grid of cells over the picture as stored (what
// Placement::source is a share of), each the mean total coverage of the pixels it covers,
// in percent. render::inkMap() measures one. Copies share the cells.
class InkMap
{
public:
    InkMap() = default;
    // Cells row by row; an empty map unless there are width × height of them.
    InkMap(int width, int height, std::vector<float> cells);

    int width() const { return m_width; }
    int height() const { return m_height; }
    bool isEmpty() const { return m_width == 0; }
    float at(int x, int y) const;

private:
    int m_width = 0;
    int m_height = 0;
    std::shared_ptr<const std::vector<float>> m_cells;
};

// The most ink any square of `side` × `side` cells inside `region` (in cells, cut to the
// map) gets on average; a region narrower or lower than the square takes a square cut to it.
// 0 for an empty map or region.
double peakCoverage(const InkMap &map, const QRect &region, int side);

// The most ink the picture of `map` lays down as `placement` prints it: peakCoverage() of
// the part of the picture the placement shows, with squares of kInkSquareSide on the sheet,
// or of one cell where a cell is larger. 0 for an empty map.
double placementCoverage(const Placement &placement, const InkMap &map);

// The most ink each image lays down in `layout` (placementCoverage()), by the index its
// placements call it, whose map is maps[i]: 0 for an image the layout leaves out and for
// one with an empty map, which is not measured.
std::vector<double> imageCoverages(const Layout &layout, const std::vector<InkMap> &maps);

// Whether `coverage` is over `limit`, compared in whole percent, the way summaries show it.
bool isOverInkLimit(double coverage, int limit);

// The images whose coverage is over `limit`, in order.
std::vector<int> overInkLimit(const std::vector<double> &coverages, int limit);

} // namespace pk::core
