// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/photo.h"

#include "core/fit.h"
#include "core/marks.h"

#include <QCoreApplication>

#include <cmath>

namespace pk::core {
namespace {

// Tolerance for lengths coming out of unit conversions (0.001 pt is ~0.35 µm).
constexpr double kEpsilon = 1e-3;

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::core::PhotoPlan)
};

PhotoPlan failedPlan(QString error)
{
    PhotoPlan plan;
    plan.error = std::move(error);
    return plan;
}

// A frame for a landscape image lies down, one for a portrait image stands up; a
// square image or frame keeps the size as given.
QSizeF frameFor(QSizeF size, double aspectRatio)
{
    return orientationsDiffer(aspectRatio, size) ? size.transposed() : size;
}

PhotoPlan planFor(const PhotoSpec &spec, double aspectRatio, Orientation orientation,
                  QSizeF portraitPaper)
{
    PhotoPlan plan;
    plan.orientation = orientation;
    plan.sheetSize = orientedSize(portraitPaper, orientation);
    plan.margins = spec.margins;

    plan.bleed = spec.bleed;

    // The bleed has to print too, so the frame stays that far inside the margins.
    const double b = spec.bleed;
    const QRectF area = printableArea(plan.sheetSize, spec.margins).marginsRemoved({b, b, b, b});
    if (area.width() <= kEpsilon || area.height() <= kEpsilon) {
        plan.error = b > 0.0 ? Tr::tr("The margins and the bleed leave no room for the photo.")
                             : Tr::tr("The margins leave no room for the photo on the sheet.");
        return plan;
    }

    switch (spec.sizing) {
    case PhotoSizing::FitPage:
        plan.frame = fitRect(aspectRatio, area, spec.alignment);
        plan.share = QRectF(0.0, 0.0, 1.0, 1.0);
        break;
    case PhotoSizing::FillPage:
        plan.frame = area;
        plan.share = fillShare(aspectRatio, area.width() / area.height());
        break;
    case PhotoSizing::Exact: {
        const QSizeF size = frameFor(spec.exactSize, aspectRatio);
        if (size.width() > area.width() + kEpsilon || size.height() > area.height() + kEpsilon) {
            plan.error = Tr::tr("The photo is larger than the sheet inside its margins.");
            if (b > 0.0)
                plan.error = Tr::tr("The photo and its bleed are larger than the sheet inside "
                                "its margins.");
            return plan;
        }
        plan.frame = alignedRect(size, area, spec.alignment);
        plan.share = fillShare(aspectRatio, size.width() / size.height());
        break;
    }
    }
    return plan;
}

// How much of the image shows, and how large: what the better orientation maximises.
double printedArea(const PhotoPlan &plan)
{
    const double frame = plan.frame.width() * plan.frame.height();
    return frame * plan.share.width() * plan.share.height();
}

} // namespace

PhotoPlan planPhoto(const PhotoSpec &spec, double aspectRatio)
{
    QString error = checkSheet(spec.paperSize, spec.margins);
    if (error.isEmpty() && !(aspectRatio > 0.0 && std::isfinite(aspectRatio)))
        error = Tr::tr("The image aspect ratio must be positive.");
    if (error.isEmpty() && spec.bleed < 0.0)
        error = Tr::tr("The bleed cannot be negative.");
    if (error.isEmpty() && spec.sizing == PhotoSizing::Exact
        && !(spec.exactSize.width() > 0.0 && spec.exactSize.height() > 0.0))
        error = Tr::tr("The photo size must be positive.");
    if (!error.isEmpty())
        return failedPlan(std::move(error));

    const QSizeF portrait = portraitSize(spec.paperSize);
    return pickOrientation(
        spec.orientation,
        [&](Orientation orientation) {
            return planFor(spec, aspectRatio, orientation, portrait);
        },
        [](const PhotoPlan &a, const PhotoPlan &b) {
            return printedArea(a) > printedArea(b) * (1.0 + 1e-9);
        });
}

Layout photoLayout(const PhotoPlan &plan, const MarkOptions &marks, const ImageAdjust &adjust)
{
    Layout layout;
    if (!plan.isValid()) {
        layout.error = plan.error;
        return layout;
    }
    const QRectF &frame = plan.frame;
    const QMarginsF bleed(plan.bleed, plan.bleed, plan.bleed, plan.bleed);
    const QRectF share = bleedShare(plan.share, frame.size(), bleed, uncroppedArea(adjust));

    Sheet sheet;
    sheet.size = plan.sheetSize;
    sheet.placements.push_back(
        {0, storedShare(share, adjust), frame, bleed, adjust.quarterTurns, adjust.straighten,
         adjust.mirror});
    sheet.trimBox = frame;
    sheet.bleedBox = frame.marginsAdded(bleed);

    // Marks must stay inside the margins, where the printer reaches.
    const QRectF area = printableArea(plan.sheetSize, plan.margins);
    const QMarginsF room(frame.left() - area.left(), frame.top() - area.top(),
                         area.right() - frame.right(), area.bottom() - frame.bottom());
    if (marks.cropMarks)
        sheet.cropMarks = cropMarks(frame, room, bleed);
    if (marks.registrationMarks)
        sheet.registrationMarks = registrationMarks(frame, room, bleed);
    if (marks.cutLines)
        sheet.cutLines = cutLines({frame.left(), frame.right()}, {frame.top(), frame.bottom()},
                                  sheet.bleedBox);
    layout.sheets.push_back(std::move(sheet));
    return layout;
}

} // namespace pk::core
