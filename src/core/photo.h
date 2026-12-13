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
#include <Qt>

namespace pk::core {

enum class PhotoSizing {
    FitPage,  // as large as fits inside the margins, nothing cut off
    FillPage, // covers everything inside the margins; the image is cut to that shape
    Exact,    // a frame of PhotoSpec::exactSize; the image is cut to its shape
};

// Input for printing one photo on one sheet. Lengths in points.
struct PhotoSpec
{
    QSizeF paperSize; // either orientation; it is normalised
    QMarginsF margins;
    OrientationMode orientation = OrientationMode::Auto;
    PhotoSizing sizing = PhotoSizing::FitPage;
    QSizeF exactSize; // for PhotoSizing::Exact, turned to the orientation of the image
    Qt::Alignment alignment = Qt::AlignCenter;
    double bleed = 0.0; // picture past each edge of the print, inside the margins too
};

struct PhotoPlan
{
    QString error; // empty when the plan is usable
    Orientation orientation = Orientation::Portrait;
    QSizeF sheetSize; // paper size in the chosen orientation
    QMarginsF margins;
    QRectF frame; // where the photo lands on the sheet: its size after cutting
    QRectF share; // the part of the adjusted image in the frame, in 0..1
    double bleed = 0.0;

    bool isValid() const { return error.isEmpty(); }
    // The share of the image cut off to fill the frame, 0..1.
    double cutShare() const { return 1.0 - share.width() * share.height(); }
};

// A share of the image cut off (PhotoPlan::cutShare()) worth naming: half a percent.
inline constexpr double kNoticeableCut = 0.005;

// Places a photo whose aspect ratio (width / height, after any ImageAdjust) is given.
// With OrientationMode::Auto the orientation that prints more of the image larger
// wins, portrait on a tie.
PhotoPlan planPhoto(const PhotoSpec &spec, double aspectRatio);

// The sheet of a valid plan: the picture runs into the bleed around the frame, and
// marks sit past the bleed where the margins leave room. An invalid plan gives a
// layout with its error.
Layout photoLayout(const PhotoPlan &plan, const MarkOptions &marks = {},
                   const ImageAdjust &adjust = {});

} // namespace pk::core
