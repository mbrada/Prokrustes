// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"

#include <QLineF>
#include <QMarginsF>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <Qt>

#include <optional>
#include <vector>

namespace pk::core {

// An image, or part of one, on a sheet.
struct Placement
{
    int image = 0; // index into the images the layout was made for
    // Part of the image as stored, straightened by `straighten` but not mirrored yet, in 0..1
    // of its width and height, that covers the trim and its bleed.
    QRectF source;
    QRectF trim;          // the picture's size after cutting, on the sheet
    QMarginsF bleed;      // how far the picture runs past each edge of the trim
    int quarterTurns = 0; // clockwise turns of the part on the sheet, 0 to 3
    // Clockwise degrees the image is straightened by before anything else, as
    // ImageAdjust::straighten: turned about its centre and cut to straightenedSize().
    double straighten = 0.0;
    // How the part is mirrored, after the straightening and before the turns.
    Mirror mirror{};

    QRectF drawn() const { return trim.marginsAdded(bleed); }
};

// Height of label text in points, unless a label says otherwise.
inline constexpr double kLabelFontSize = 7.0;

// Text the renderer places in `box` by `alignment`, such as the assembly label of a
// poster sheet. A line too long for the box loses its middle.
struct SheetLabel
{
    QRectF box;
    QString text; // lines separated by '\n'
    Qt::Alignment alignment = Qt::AlignCenter;
    double fontSize = kLabelFontSize; // in points
    bool onPicture = false; // over a picture: the text gets paper behind it, to stay readable
};

// How text over a picture looks: white, black, or black on a strip of paper, which stays
// readable on any picture. In CMYK output black is black ink alone and white is the paper.
enum class TextInk { White, Black, BlackOnPaper };

// What becomes of text of a given size that is too large for its box.
enum class TextFit {
    Elide,  // a line too long loses its middle
    Shrink, // it gets smaller until it fits
    Wrap,   // lines break between words, and get smaller if they still do not fit
    Clip,   // it keeps its size, and what goes past the box is cut off
};

// Text over a picture, such as a caption, a watermark or a field: it turns with the picture
// and never shows past its trim.
struct PictureText
{
    QString text; // lines separated by '\n'
    QPointF centre; // of its box, on the sheet
    QSizeF size;    // of its box as the text reads: the lines run along its width
    double angle = 0.0; // clockwise degrees the box is turned about its centre
    Qt::Alignment alignment = Qt::AlignCenter; // of the text in its box
    // In points; 0 for as large as the box holds, otherwise `fit` says what becomes of
    // text too large for the box.
    double fontSize = 0.0;
    TextFit fit = TextFit::Elide;
    TextInk ink = TextInk::Black;
    // Any colour as 0xRRGGBB, in place of `ink`. Black prints as black ink does and white
    // as the paper; other colours are converted for a CMYK output.
    std::optional<quint32> colour;
    double opacity = 1.0; // 0 to 1
    bool bold = false;
    bool italic = false;
    QString family; // of the font; empty for the default font
    QRectF clip; // the picture's trim
};

// The edge a sheet turns over on between its two sides, as printers name their two-sided
// printing: on its long edge like a book upright, on its short edge like a notepad.
enum class DuplexFlip { LongEdge, ShortEdge };

// Everything printed on one sheet, in points with the origin in its top-left corner.
// Core decides where things go; the renderer decides only how they look.
struct Sheet
{
    QSizeF size; // as printed: wider than tall means landscape
    // What people call the sheet besides its number, such as a poster's "B3"; may be empty.
    QString name;
    // The other side of the sheet before it, upright as the printer prints it after
    // turning the paper over on the layout's DuplexFlip.
    bool back = false;
    std::vector<Placement> placements;
    std::vector<QLineF> cropMarks;          // show where to cut
    std::vector<QLineF> cutLines;           // where to cut, drawn across the pieces
    std::vector<QPointF> registrationMarks; // centres of targets for lining up
    std::vector<QLineF> guides;             // on the image, e.g. where the next poster sheet goes
    std::vector<SheetLabel> labels;
    std::vector<PictureText> texts; // over the pictures, under the marks
    // The finished piece and its bleed, for the PDF's TrimBox and BleedBox; empty when
    // the sheet has no single piece to cut out.
    QRectF trimBox;
    QRectF bleedBox;
};

// The sheets of one print job. Painting, PDF export and printing all work from this.
struct Layout
{
    QString error; // empty when the layout is usable
    std::vector<Sheet> sheets;
    // For printing on both sides: how the paper turns over, each front followed by its
    // back; nullopt for one side.
    std::optional<DuplexFlip> duplex;

    bool isValid() const { return error.isEmpty(); }
    int sheetCount() const { return static_cast<int>(sheets.size()); }
};

// Which marks a layout gets.
struct MarkOptions
{
    bool cropMarks = true;
    bool guides = true;
    bool labels = true;
    bool registrationMarks = false; // for printing presses; home printers need none
    bool cutLines = false;          // for scissors or a trimmer, where crop marks find no room

    static MarkOptions none() { return {false, false, false, false, false}; }
};

} // namespace pk::core
