// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/ink.h"

#include "core/adjust.h"

#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>

namespace pk::core {
namespace {

// The part of a picture of `size` (in any unit) that `shown`, a part of the picture
// straightened by `degrees` in the same unit, comes from: its corners turned back about the
// centre, as render draws a straightened picture, and the rectangle around them.
QRectF unstraightened(const QRectF &shown, QSizeF size, double degrees)
{
    if (degrees == 0.0)
        return shown;
    const QSizeF straightened = straightenedSize(size, degrees);
    const QPointF from(straightened.width() / 2.0, straightened.height() / 2.0);
    const QPointF to(size.width() / 2.0, size.height() / 2.0);
    const double cosine = std::cos(qDegreesToRadians(degrees));
    const double sine = std::sin(qDegreesToRadians(degrees));
    double left = std::numeric_limits<double>::max();
    double top = left;
    double right = std::numeric_limits<double>::lowest();
    double bottom = right;
    for (const QPointF &corner :
         {shown.topLeft(), shown.topRight(), shown.bottomLeft(), shown.bottomRight()}) {
        const QPointF d = corner - from;
        const QPointF point(d.x() * cosine + d.y() * sine + to.x(),
                            -d.x() * sine + d.y() * cosine + to.y());
        left = std::min(left, point.x());
        top = std::min(top, point.y());
        right = std::max(right, point.x());
        bottom = std::max(bottom, point.y());
    }
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

} // namespace

InkMap::InkMap(int width, int height, std::vector<float> cells)
{
    if (width <= 0 || height <= 0 || cells.size() != size_t(width) * size_t(height))
        return;
    m_width = width;
    m_height = height;
    m_cells = std::make_shared<const std::vector<float>>(std::move(cells));
}

float InkMap::at(int x, int y) const
{
    return (*m_cells)[size_t(y) * size_t(m_width) + size_t(x)];
}

double peakCoverage(const InkMap &map, const QRect &region, int side)
{
    const QRect area = region.intersected(QRect(0, 0, map.width(), map.height()));
    if (map.isEmpty() || area.isEmpty())
        return 0.0;
    const int width = area.width();
    const int height = area.height();
    const int across = std::clamp(side, 1, width);
    const int down = std::clamp(side, 1, height);
    // The sum of the cells above and to the left of each corner of a cell.
    const size_t stride = size_t(width) + 1;
    std::vector<double> sums(stride * (size_t(height) + 1), 0.0);
    const auto sum = [&](int x, int y) -> double & { return sums[size_t(y) * stride + size_t(x)]; };
    for (int y = 0; y < height; ++y) {
        double row = 0.0;
        for (int x = 0; x < width; ++x) {
            row += map.at(area.x() + x, area.y() + y);
            sum(x + 1, y + 1) = sum(x + 1, y) + row;
        }
    }
    double peak = 0.0;
    for (int y = 0; y + down <= height; ++y) {
        for (int x = 0; x + across <= width; ++x) {
            peak = std::max(peak, sum(x + across, y + down) - sum(x, y + down)
                                      - sum(x + across, y) + sum(x, y));
        }
    }
    return peak / (double(across) * double(down));
}

double placementCoverage(const Placement &placement, const InkMap &map)
{
    const QRectF drawn = placement.drawn();
    if (map.isEmpty() || placement.source.isEmpty() || drawn.isEmpty())
        return 0.0;
    const QSizeF cells(map.width(), map.height());
    // The source is a share of the straightened picture, in cells of the map here.
    const QSizeF straightened = straightenedSize(cells, placement.straighten);
    const QRectF &source = placement.source;
    const QRectF shown(source.x() * straightened.width(), source.y() * straightened.height(),
                       source.width() * straightened.width(),
                       source.height() * straightened.height());
    const QRectF area = unstraightened(shown, cells, placement.straighten);
    // Whole cells, without those a rounding error would add at the edges.
    constexpr double kSlack = 1e-9;
    const int left = static_cast<int>(std::floor(area.left() + kSlack));
    const int top = static_cast<int>(std::floor(area.top() + kSlack));
    const int right = std::max(left + 1, static_cast<int>(std::ceil(area.right() - kSlack)));
    const int bottom = std::max(top + 1, static_cast<int>(std::ceil(area.bottom() - kSlack)));
    // Cells per point of the sheet, the placement turned back to lie like the picture.
    const QSizeF size = placement.quarterTurns % 2 != 0 ? drawn.size().transposed() : drawn.size();
    const double density = std::min(shown.width() / size.width(), shown.height() / size.height());
    const int side = std::max(1, static_cast<int>(std::lround(kInkSquareSide * density)));
    return peakCoverage(map, QRect(left, top, right - left, bottom - top), side);
}

std::vector<double> imageCoverages(const Layout &layout, const std::vector<InkMap> &maps)
{
    std::vector<double> coverages(maps.size(), 0.0);
    for (const Sheet &sheet : layout.sheets) {
        for (const Placement &placement : sheet.placements) {
            if (placement.image < 0 || static_cast<size_t>(placement.image) >= maps.size())
                continue;
            const auto index = static_cast<size_t>(placement.image);
            coverages[index] = std::max(coverages[index], placementCoverage(placement, maps[index]));
        }
    }
    return coverages;
}

bool isOverInkLimit(double coverage, int limit)
{
    return coverage > 0.0 && std::lround(coverage) > limit;
}

std::vector<int> overInkLimit(const std::vector<double> &coverages, int limit)
{
    std::vector<int> over;
    for (size_t i = 0; i < coverages.size(); ++i) {
        if (isOverInkLimit(coverages[i], limit))
            over.push_back(static_cast<int>(i));
    }
    return over;
}

} // namespace pk::core
