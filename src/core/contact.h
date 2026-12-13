// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/grid.h"
#include "core/layout.h"
#include "core/units.h"

#include <QRectF>
#include <QSize>
#include <QString>

#include <vector>

namespace pk::core {

// Room for a caption of two lines under each photo, and for the header above the grid.
inline constexpr double kCaptionHeight = mmToPt(8.0);
inline constexpr double kHeaderHeight = mmToPt(10.0);
inline constexpr double kHeaderFontSize = 9.0;

// An overview of many photos: a grid with a caption under every photo and a header with
// a title and the page number on every sheet.
struct ContactSpec
{
    // Cells hold a photo and its caption. Photos are always fitted, as they are: the
    // grid's sizing, bleed and autoRotate are ignored.
    GridSpec grid;
    bool captions = true;
};

struct ContactPlan
{
    GridPlan grid; // its cells hold the photos alone
    std::vector<QRectF> captions; // under each cell, in the same order; empty without captions
    QRectF header; // across the top of the sheet inside the margins

    bool isValid() const { return grid.isValid(); }
    const QString &error() const { return grid.error; }
};

// Places the header at the top of the margins and the grid below it.
ContactPlan planContactSheet(const ContactSpec &spec, double aspectRatio = 1.5);

// The photos as gridLayout() places them, without marks, with a caption under each one
// when the plan has room for them, and `title` and the page number in the header. The
// caption is GridImage::caption, or for an image without one its name and size in pixels
// (contactCaption()), its name alone for a drawing.
Layout contactLayout(const ContactPlan &plan, const std::vector<GridImage> &images,
                     const QString &title);

// "IMG_0042.jpg" over "6000 × 4000 px"; the name alone without a valid size.
QString contactCaption(const QString &fileName, QSize pixels);

} // namespace pk::core
