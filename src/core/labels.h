// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/preset.h"
#include "core/units.h"

#include <QLocale>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <span>

namespace pk::core {

// A sheet of labels as its maker publishes it: the paper, the labels' size, how many go
// across and down, where the first one is and how far it is from one to the next. Lengths
// in the maker's unit; the functions give points.
struct LabelSheet
{
    const char *paper; // a key of paperFormats(): "A4", "Letter"
    LengthUnit unit;   // of the lengths below: millimetres or inches
    double width;      // of a label
    double height;
    int columns;
    int rows;
    double left;        // from the sheet's left edge to the first column's
    double top;         // from the sheet's top edge to the first row's
    double columnPitch; // from a label's left edge to the next one's across
    double rowPitch;    // from a label's top edge to the next one's down
    // The makers' codes of sheets laid out alike, the best known first, ", " between them.
    // A code of another maker than Avery starts with the maker's name: "L7160, J8160,
    // Herma 4677".
    const char *codes;

    int labelCount() const { return columns * rows; }
    QSizeF paperSize() const; // upright
    QSizeF labelSize() const;
    QPointF firstLabel() const; // its top-left corner from the sheet's
    double columnGap() const;   // the pitch less the label; 0 with one column
    double rowGap() const;
    // The narrowest paper between a label and the sheet's edge: a grid of these labels
    // has it as its margin.
    double edgeDistance() const;
    QStringList codeList() const;
    // The codes labelSheetName() names: the first of each maker.
    QStringList namedCodes() const;
    // How the command line names it besides its codes: "a4-21-63.5x38.1mm", the paper,
    // the number of labels and their size as labelSheetName() gives them.
    QString key() const;
};

// The built-in sheets: A4 first, then Letter, each by the number of labels and their size.
std::span<const LabelSheet> labelSheets();

// The sheet with this key or code, in any case, with or without spaces and hyphens: a
// code of another maker than Avery also without the maker's name ("4677" for "Herma
// 4677"). nullptr for anything else.
const LabelSheet *findLabelSheet(QStringView text);

// "A4, 21 labels 63.5 × 38.1 mm (L7160, Herma 4677)": the paper, the number of labels and
// their size, and the first code of each maker, translated and with the decimal separator
// of `locale`.
QString labelSheetName(const LabelSheet &sheet, const QLocale &locale = QLocale());

// Lays out `preset` as a grid on the sheet: its paper upright, its margin the sheet's
// edgeDistance(), cells placed where the labels are and lying as they do, and for labels,
// which are die-cut, no bleed and no marks. What goes on the labels (the copies, filling,
// backs, text and fields) stays as it was.
void applyLabelSheet(LayoutPreset &preset, const LabelSheet &sheet);

// The sheet whose labels the grid of `preset` lays out exactly, to a hundredth of a point;
// nullptr when there is none. Its margins, bleed and marks have no say.
const LabelSheet *labelSheetOf(const LayoutPreset &preset);

} // namespace pk::core
