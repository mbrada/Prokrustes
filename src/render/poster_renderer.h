// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/poster.h"

#include <QImage>
#include <QPageLayout>
#include <QString>

class QPagedPaintDevice;
class QPainter;

namespace bb::render {

struct PosterRenderOptions
{
    bool cropMarks = true;     // corner marks around the image area of each sheet
    bool overlapGuides = true; // dashed lines where the neighbouring sheet is glued on
    bool labels = true;        // sheet label and number in the bottom margin
};

// Paints one sheet of the plan. Contract: the painter works in points with the
// origin in the top-left corner of the sheet. The image may have any resolution;
// it is stretched onto plan.posterSize.
void paintPosterSheet(QPainter &painter, const QImage &image, const core::PosterPlan &plan,
                      int tileIndex, const PosterRenderOptions &options = {});

// Page layout for the plan's sheet size and orientation, in full-page mode, so the
// painter origin is the corner of the paper on printers as well.
QPageLayout pageLayoutFor(const core::PosterPlan &plan);

// Renders every sheet of the plan as one page of device (QPdfWriter, QPrinter).
// Replaces the device's page layout.
bool renderPoster(QPagedPaintDevice &device, const QImage &image, const core::PosterPlan &plan,
                  const PosterRenderOptions &options = {}, QString *error = nullptr);

bool exportPosterPdf(const QString &path, const QImage &image, const core::PosterPlan &plan,
                     const PosterRenderOptions &options = {}, QString *error = nullptr);

} // namespace bb::render
