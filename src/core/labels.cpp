// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/labels.h"

#include "core/paper.h"
#include "core/sheet.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>

namespace pk::core {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::core::LabelSheet)
};

constexpr LengthUnit kMm = LengthUnit::Millimeter;
constexpr LengthUnit kIn = LengthUnit::Inch;

// A4 sheets as Herma's die-cut drawings ("Stanzvorlage", herma.co.uk, one for each
// article, which names the articles cut alike) give them: the label, the paper between
// labels and the margins at the top and left. Sheets cut edge to edge have no margins
// and labels that divide the sheet exactly, such as 297 / 7 mm, which the drawings round
// to 42.43 mm. The Avery and Avery Zweckform codes are those that LibreOffice's label
// database lays out the same to within 0.1 mm, or for sheets cut edge to edge the same but
// for the heights it rounds (37.1 mm for 297 / 8); Avery's own pages refuse to be read by a
// program.
//
// Letter sheets as Avery's Word and PDF templates for them lay them out (avery.com, whose
// pages list the codes that share a template), checked against LibreOffice's label
// database. 5167 is as both of Avery's templates have it: LibreOffice and gLabels put its
// labels 0.02 in further left.
//
// Left out for want of a maker's figures that a second source confirms: Avery L7159,
// L7166, L7167, L7168, L7169, L7651 and L7656, whose pages refuse to be read; Herma 4645
// and 4254, which no other source lists; Avery 5161, whose Word template lays out its labels
// a hundredth of an inch from where two other sources do, and 5395, whose Word and PDF
// templates differ; and round labels, which a grid of rectangles cannot outline.
constexpr LabelSheet kSheets[] = {
    // paper, unit, width, height, columns, rows, left, top, column pitch, row pitch, codes
    {"A4", kMm, 210.0, 297.0, 1, 1, 0.0, 0.0, 210.0, 297.0, "3478, Herma 4428"},
    {"A4", kMm, 105.0, 148.5, 2, 2, 0.0, 0.0, 105.0, 148.5, "3483, Herma 4676"},
    {"A4", kMm, 99.06, 67.73, 2, 4, 4.67, 13.03, 101.6, 67.73,
     "L7165, J8165, Herma 4269, Herma 5077"},
    {"A4", kMm, 105.0, 74.25, 2, 4, 0.0, 0.0, 105.0, 74.25, "3427, Herma 4470, Herma 5062"},
    {"A4", kMm, 99.06, 57.0, 2, 5, 4.67, 6.0, 101.6, 57.0, "L7173, J8173, Herma 4268"},
    {"A4", kMm, 105.0, 57.0, 2, 5, 0.0, 6.0, 105.0, 57.0, "3425, Herma 4425"},
    {"A4", kMm, 105.0, 48.0, 2, 6, 0.0, 4.5, 105.0, 48.0, "3424, Herma 4457"},
    {"A4", kMm, 99.06, 38.1, 2, 7, 4.67, 15.15, 101.6, 38.1,
     "L7163, J8163, Herma 4678, Herma 8635"},
    {"A4", kMm, 105.0, 297.0 / 7, 2, 7, 0.0, 0.0, 105.0, 297.0 / 7, "3653, Herma 4625"},
    {"A4", kMm, 99.06, 33.87, 2, 8, 4.67, 13.02, 101.6, 33.87,
     "L7162, J8162, Herma 4267, Herma 5075"},
    {"A4", kMm, 105.0, 37.125, 2, 8, 0.0, 0.0, 105.0, 37.125, "3484, Herma 4620, Herma 4462"},
    {"A4", kMm, 63.5, 46.56, 3, 6, 7.21, 8.82, 66.04, 46.56, "L7161, J8161, Herma 4265"},
    {"A4", kMm, 63.5, 38.1, 3, 7, 7.21, 15.15, 66.04, 38.1,
     "L7160, J8160, Herma 4677, Herma 8632"},
    {"A4", kMm, 70.0, 297.0 / 7, 3, 7, 0.0, 0.0, 70.0, 297.0 / 7, "3652, Herma 4668, Herma 4616"},
    {"A4", kMm, 70.0, 36.0, 3, 8, 0.0, 4.5, 70.0, 36.0, "3475, 3490, Herma 4453, Herma 4360"},
    {"A4", kMm, 70.0, 37.125, 3, 8, 0.0, 0.0, 70.0, 37.125, "3474, Herma 4464, Herma 4615"},
    {"A4", kMm, 48.5, 25.4, 4, 10, 8.0, 21.5, 48.5, 25.4, "3657, Herma 4474"},
    {"A4", kMm, 52.5, 29.7, 4, 10, 0.0, 0.0, 52.5, 29.7, "3651, Herma 4461, Herma 4610"},
    {"A4", kMm, 48.26, 25.4, 4, 11, 8.48, 8.8, 48.26, 25.4, "Herma 4272, Herma 4608"},
    {"A4", kMm, 38.1, 21.2, 5, 13, 9.75, 10.7, 38.1, 21.2, "3666, Herma 4270, Herma 4606"},

    {"Letter", kIn, 8.5, 11.0, 1, 1, 0.0, 0.0, 8.5, 11.0, "5165, 5265, 8165, 8255, 8465"},
    {"Letter", kIn, 3.5, 5.0, 2, 2, 0.5, 0.5, 4.0, 5.0, "5168, 8168"},
    {"Letter", kIn, 4.0, 10.0 / 3, 2, 3, 0.15625, 0.5, 4.1875, 10.0 / 3,
     "5164, 5264, 5524, 8164, 8464"},
    {"Letter", kIn, 4.0, 2.0, 2, 5, 0.15625, 0.5, 4.1875, 2.0,
     "5163, 5263, 5523, 5963, 8163, 8463, 18163"},
    {"Letter", kIn, 4.0, 4.0 / 3, 2, 7, 0.15625, 5.0 / 6, 4.1875, 4.0 / 3,
     "5162, 5262, 5522, 5962, 8162, 8462, 18262"},
    {"Letter", kIn, 2.625, 1.0, 3, 10, 0.1875, 0.5, 2.75, 1.0,
     "5160, 5260, 5520, 5630, 5960, 8160, 8460, 18160"},
    {"Letter", kIn, 1.75, 0.5, 4, 20, 0.3, 0.5, 2.05, 0.5,
     "5167, 5267, 5667, 5967, 8167, 8667"},
};

// Equal to a hundredth of a point, which conversions between units leave.
constexpr double kTolerance = 0.01;

bool near(double a, double b)
{
    return std::abs(a - b) <= kTolerance;
}

bool near(QSizeF a, QSizeF b)
{
    return near(a.width(), b.width()) && near(a.height(), b.height());
}

// The decimals a label's size is named with: a tenth of a millimetre, a thousandth of an
// inch (2.625 in).
int decimalsFor(LengthUnit unit)
{
    return unit == LengthUnit::Inch ? 3 : 1;
}

// `value` to `decimals` places, halves away from zero, without trailing zeros.
QString number(double value, int decimals, const QLocale &locale)
{
    const double scale = std::pow(10.0, decimals);
    QLocale plain = locale;
    plain.setNumberOptions(QLocale::OmitGroupSeparator);
    QString text = plain.toString(std::round(value * scale) / scale, 'f', decimals);
    const QString point = plain.decimalPoint();
    if (decimals > 0 && text.contains(point)) {
        const QString zero = plain.zeroDigit();
        while (text.endsWith(zero))
            text.chop(zero.size());
        if (text.endsWith(point))
            text.chop(point.size());
    }
    return text;
}

QString unitText(LengthUnit unit)
{
    return unit == LengthUnit::Inch ? QStringLiteral("in") : QStringLiteral("mm");
}

// Lowercase letters, digits and points: "Herma 4677" and "herma-4677" are "herma4677".
QString simplified(QStringView text)
{
    QString simple;
    for (const QChar c : text) {
        if (c.isLetterOrNumber() || c == u'.')
            simple += c.toLower();
    }
    return simple;
}

// "4677" for "Herma 4677": a code without its maker's name.
QString withoutMaker(const QString &code)
{
    return code.section(u' ', -1);
}

QString makerOf(const QString &code)
{
    return code.contains(u' ') ? code.section(u' ', 0, -2) : QString();
}

} // namespace

QSizeF LabelSheet::paperSize() const
{
    const PaperFormat *format = findPaperFormat(QString::fromLatin1(paper));
    return format ? portraitSize(format->sizePt()) : QSizeF();
}

QSizeF LabelSheet::labelSize() const
{
    return {toPoints(width, unit), toPoints(height, unit)};
}

QPointF LabelSheet::firstLabel() const
{
    return {toPoints(left, unit), toPoints(top, unit)};
}

double LabelSheet::columnGap() const
{
    return columns > 1 ? toPoints(columnPitch - width, unit) : 0.0;
}

double LabelSheet::rowGap() const
{
    return rows > 1 ? toPoints(rowPitch - height, unit) : 0.0;
}

double LabelSheet::edgeDistance() const
{
    const QSizeF sheet = paperSize();
    const double right =
        sheet.width() - toPoints(left + (columns - 1) * columnPitch + width, unit);
    const double bottom = sheet.height() - toPoints(top + (rows - 1) * rowPitch + height, unit);
    return std::max(0.0, std::min({toPoints(left, unit), toPoints(top, unit), right, bottom}));
}

QStringList LabelSheet::codeList() const
{
    return QString::fromLatin1(codes).split(QStringLiteral(", "));
}

QStringList LabelSheet::namedCodes() const
{
    QStringList makers;
    QStringList named;
    for (const QString &code : codeList()) {
        const QString maker = makerOf(code);
        if (!makers.contains(maker)) {
            makers << maker;
            named << code;
        }
    }
    return named;
}

QString LabelSheet::key() const
{
    const QLocale c = QLocale::c();
    const int decimals = decimalsFor(unit);
    return QStringLiteral("%1-%2-%3x%4%5")
        .arg(QString::fromLatin1(paper).toLower())
        .arg(labelCount())
        .arg(number(width, decimals, c), number(height, decimals, c), unitText(unit));
}

std::span<const LabelSheet> labelSheets()
{
    return kSheets;
}

const LabelSheet *findLabelSheet(QStringView text)
{
    const QString wanted = simplified(text);
    if (wanted.isEmpty())
        return nullptr;
    for (const LabelSheet &sheet : kSheets) {
        if (simplified(sheet.key()) == wanted)
            return &sheet;
        const QStringList codes = sheet.codeList();
        if (std::any_of(codes.cbegin(), codes.cend(),
                        [&wanted](const QString &code) { return simplified(code) == wanted; }))
            return &sheet;
    }
    // Without the maker's name, once no code matched in full.
    for (const LabelSheet &sheet : kSheets) {
        const QStringList codes = sheet.codeList();
        if (std::any_of(codes.cbegin(), codes.cend(), [&wanted](const QString &code) {
                return simplified(withoutMaker(code)) == wanted;
            }))
            return &sheet;
    }
    return nullptr;
}

QString labelSheetName(const LabelSheet &sheet, const QLocale &locale)
{
    const int decimals = decimalsFor(sheet.unit);
    // English has no translation to give "1 label" for %n.
    const int count = sheet.labelCount();
    QString text;
    if (count == 1) {
        //: A sheet of one label: its paper (%1), the label's width (%2), height (%3) and
        //: unit (%4, mm or in), and the makers' codes of such sheets (%5).
        text = Tr::tr("%1, 1 label %2 × %3 %4 (%5)");
    } else {
        //: A label sheet: its paper (%1), the number of labels on it (%n), their width
        //: (%2), height (%3) and unit (%4, mm or in), and the makers' codes of such
        //: sheets (%5).
        text = Tr::tr("%1, %n labels %2 × %3 %4 (%5)", nullptr, count);
    }
    return text.arg(QString::fromLatin1(sheet.paper), number(sheet.width, decimals, locale),
                    number(sheet.height, decimals, locale), unitText(sheet.unit),
                    sheet.namedCodes().join(QStringLiteral(", ")));
}

void applyLabelSheet(LayoutPreset &preset, const LabelSheet &sheet)
{
    preset.mode = LayoutMode::Grid;
    preset.paperSize = sheet.paperSize();
    preset.orientation = OrientationMode::Portrait;
    const double margin = sheet.edgeDistance();
    preset.margins = QMarginsF(margin, margin, margin, margin);
    preset.bleed = 0.0;
    preset.marks = MarkOptions::none();
    CellSettings &cells = preset.grid.cells;
    cells.cells = GridCells::Placed;
    cells.columns = sheet.columns;
    cells.rows = sheet.rows;
    cells.cellSize = sheet.labelSize();
    cells.columnGap = sheet.columnGap();
    cells.rowGap = sheet.rowGap();
    cells.firstCell = sheet.firstLabel();
    preset.grid.autoRotate = false;
    preset.grid.mixedOrientation = false;
}

const LabelSheet *labelSheetOf(const LayoutPreset &preset)
{
    const CellSettings &cells = preset.grid.cells;
    if (preset.mode != LayoutMode::Grid || cells.cells != GridCells::Placed
        || preset.orientation == OrientationMode::Landscape)
        return nullptr;
    for (const LabelSheet &sheet : kSheets) {
        // A gap matters only between two labels.
        if (near(portraitSize(preset.paperSize), sheet.paperSize())
            && cells.columns == sheet.columns && cells.rows == sheet.rows
            && near(cells.cellSize, sheet.labelSize())
            && near(cells.firstCell.x(), sheet.firstLabel().x())
            && near(cells.firstCell.y(), sheet.firstLabel().y())
            && (sheet.columns < 2 || near(cells.columnGap, sheet.columnGap()))
            && (sheet.rows < 2 || near(cells.rowGap, sheet.rowGap())))
            return &sheet;
    }
    return nullptr;
}

} // namespace pk::core
