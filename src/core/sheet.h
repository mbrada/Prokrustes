// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QMarginsF>
#include <QRectF>
#include <QSizeF>
#include <QString>

namespace cs::core {

enum class Orientation { Portrait, Landscape };
enum class OrientationMode { Auto, Portrait, Landscape };

// The paper turned upright: width no larger than height.
QSizeF portraitSize(QSizeF paper);

// Upright paper turned to the orientation.
QSizeF orientedSize(QSizeF portraitPaper, Orientation orientation);

// The part of a sheet inside its margins.
QRectF printableArea(QSizeF sheet, const QMarginsF &margins);

// An error when the paper size is not positive or a margin is negative; empty otherwise.
QString checkSheet(QSizeF paper, const QMarginsF &margins);

// Applies an orientation mode to a planner: `makePlan(Orientation)` for a fixed
// orientation, or for Auto both, keeping the valid one or the better by
// `isBetter(a, b)`; portrait wins a tie. Plans need isValid().
template <typename MakePlan, typename IsBetter>
auto pickOrientation(OrientationMode mode, MakePlan makePlan, IsBetter isBetter)
{
    switch (mode) {
    case OrientationMode::Portrait:
        return makePlan(Orientation::Portrait);
    case OrientationMode::Landscape:
        return makePlan(Orientation::Landscape);
    case OrientationMode::Auto:
        break;
    }
    auto portrait = makePlan(Orientation::Portrait);
    auto landscape = makePlan(Orientation::Landscape);
    if (!portrait.isValid())
        return landscape.isValid() ? landscape : portrait;
    if (!landscape.isValid())
        return portrait;
    return isBetter(landscape, portrait) ? landscape : portrait;
}

} // namespace cs::core
