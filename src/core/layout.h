// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QLineF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <vector>

namespace bb::core {

// An image, or part of one, on a sheet.
struct Placement
{
    int image = 0;        // index into the images the layout was made for
    QRectF source;        // part of the image as stored, in 0..1 of its width and height
    QRectF trim;          // where that part lands on the sheet: its size after cutting
    int quarterTurns = 0; // clockwise turns of the part on the sheet, 0 to 3
};

// Text the renderer centres in `box`, such as the assembly label of a poster sheet.
struct SheetLabel
{
    QRectF box;
    QString text;
};

// Everything printed on one sheet, in points with the origin in its top-left corner.
// Core decides where things go; the renderer decides only how they look.
struct Sheet
{
    QSizeF size; // as printed: wider than tall means landscape
    std::vector<Placement> placements;
    std::vector<QLineF> cropMarks; // show where to cut
    std::vector<QLineF> guides;    // on the image, e.g. where the next poster sheet goes
    std::vector<SheetLabel> labels;
};

// The sheets of one print job. Painting, PDF export and printing all work from this.
struct Layout
{
    QString error; // empty when the layout is usable
    std::vector<Sheet> sheets;

    bool isValid() const { return error.isEmpty(); }
    int sheetCount() const { return static_cast<int>(sheets.size()); }
};

// Which marks a layout gets.
struct MarkOptions
{
    bool cropMarks = true;
    bool guides = true;
    bool labels = true;
};

} // namespace bb::core
