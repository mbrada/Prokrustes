// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/contact.h"

#include "core/fit.h"
#include "core/sheet.h"

#include <QCoreApplication>

namespace pk::core {
namespace {

// Space between a photo and its caption, and between the header text and the grid.
constexpr double kCaptionGap = mmToPt(1.5);
constexpr double kHeaderTextHeight = mmToPt(6.0);
// What the page number keeps for itself at the right of the header.
constexpr double kPageNumberWidth = mmToPt(30.0);

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::core::ContactPlan)
};

ContactPlan planFor(const ContactSpec &spec, Orientation orientation, double aspectRatio)
{
    GridSpec grid = spec.grid;
    grid.orientation = orientation == Orientation::Portrait ? OrientationMode::Portrait
                                                            : OrientationMode::Landscape;
    grid.sizing = CellSizing::Fit;
    grid.bleed = 0.0;
    grid.autoRotate = false;
    grid.margins.setTop(grid.margins.top() + kHeaderHeight);

    ContactPlan plan;
    plan.grid = planGrid(grid, aspectRatio);
    if (!plan.isValid())
        return plan;
    // The header lies in the real margins, above the grid.
    plan.grid.margins = spec.grid.margins;
    const QRectF area = printableArea(plan.grid.sheetSize, spec.grid.margins);
    plan.header = QRectF(area.left(), area.top(), area.width(), kHeaderTextHeight);
    if (!spec.captions)
        return plan;

    if (plan.grid.cellSize.height() <= kCaptionHeight + mmToPt(5.0)) {
        plan.grid.error = Tr::tr("The cells are too small for captions: use fewer rows or leave "
                             "the captions out.");
        return plan;
    }
    plan.grid.cellSize.rheight() -= kCaptionHeight;
    plan.captions.reserve(plan.grid.cells.size());
    for (QRectF &cell : plan.grid.cells) {
        cell.setHeight(plan.grid.cellSize.height());
        plan.captions.emplace_back(cell.left(), cell.bottom() + kCaptionGap, cell.width(),
                                   kCaptionHeight - kCaptionGap);
    }
    return plan;
}

// How large a photo with the aspect ratio shows in a cell, captions left out.
double photoArea(const ContactPlan &plan, double aspectRatio)
{
    const QRectF photo = fitRect(aspectRatio, QRectF(QPointF(), plan.grid.cellSize));
    return photo.width() * photo.height();
}

} // namespace

// The orientation is chosen here, not by planGrid(): the captions change the shape of
// what is left for the photos.
ContactPlan planContactSheet(const ContactSpec &spec, double aspectRatio)
{
    return pickOrientation(
        spec.grid.orientation,
        [&](Orientation orientation) { return planFor(spec, orientation, aspectRatio); },
        [aspectRatio](const ContactPlan &a, const ContactPlan &b) {
            if (a.grid.cellsPerSheet() != b.grid.cellsPerSheet())
                return a.grid.cellsPerSheet() > b.grid.cellsPerSheet();
            return photoArea(a, aspectRatio) > photoArea(b, aspectRatio) * (1.0 + 1e-9);
        });
}

Layout contactLayout(const ContactPlan &plan, const std::vector<GridImage> &images,
                     const QString &title)
{
    Layout layout = gridLayout(plan.grid, images, MarkOptions::none());
    if (!layout.isValid())
        return layout;

    const int pages = layout.sheetCount();
    const QRectF &header = plan.header;
    const QRectF titleBox(header.left(), header.top(), header.width() - kPageNumberWidth,
                          header.height());
    for (int page = 0; page < pages; ++page) {
        auto &labels = layout.sheets[static_cast<size_t>(page)].labels;
        if (!title.isEmpty())
            labels.push_back({titleBox, title, Qt::AlignLeft | Qt::AlignVCenter, kHeaderFontSize});
        labels.push_back({header, Tr::tr("Page %1 of %2").arg(page + 1).arg(pages),
                          Qt::AlignRight | Qt::AlignVCenter, kHeaderFontSize});
    }

    if (plan.captions.empty())
        return layout;
    const int perSheet = plan.grid.cellsPerSheet();
    for (int i = 0; i < static_cast<int>(images.size()); ++i) {
        const GridImage &image = images[static_cast<size_t>(i)];
        const QString caption =
            !image.caption.isEmpty() || image.name.isEmpty()
                ? image.caption
                : contactCaption(image.name, image.vector ? QSize() : image.size.toSize());
        if (caption.isEmpty())
            continue;
        layout.sheets[static_cast<size_t>(i / perSheet)].labels.push_back(
            {plan.captions[static_cast<size_t>(i % perSheet)], caption,
             Qt::AlignHCenter | Qt::AlignTop, kLabelFontSize});
    }
    return layout;
}

QString contactCaption(const QString &fileName, QSize pixels)
{
    if (pixels.isEmpty())
        return fileName;
    return fileName + u'\n' + Tr::tr("%1 × %2 px").arg(pixels.width()).arg(pixels.height());
}

} // namespace pk::core
