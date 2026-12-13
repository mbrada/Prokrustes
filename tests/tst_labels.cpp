// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/labels.h"
#include "core/paper.h"
#include "core/preset.h"
#include "core/units.h"

#include <QSet>
#include <QTest>

#include <functional>
#include <optional>
#include <span>
#include <tuple>
#include <vector>

using namespace pk::core;

namespace {

// A twentieth of a millimetre, in the sheet's own unit: what the makers' figures round to.
double toleranceFor(const LabelSheet &sheet)
{
    return sheet.unit == LengthUnit::Inch ? 0.05 / 25.4 : 0.05;
}

// The sheet's paper in its own unit.
QSizeF paperIn(const LabelSheet &sheet)
{
    const QSizeF paper = sheet.paperSize();
    return {fromPoints(paper.width(), sheet.unit), fromPoints(paper.height(), sheet.unit)};
}

bool nearPt(double a, double b)
{
    return qAbs(a - b) < 0.001;
}

const LabelSheet &sheetWith(const char *code)
{
    const LabelSheet *sheet = findLabelSheet(QString::fromLatin1(code));
    Q_ASSERT(sheet);
    return *sheet;
}

} // namespace

class TestLabels : public QObject
{
    Q_OBJECT

private slots:
    void everySheetFitsItsPaper();
    void marginsMatchOnOppositeSides();
    void sheetsComeInOrder();
    void gridPlacesEveryLabel();
    void layoutFillsTheLabelsUpright();
    void keysAndCodesFindTheirSheet();
    void namesGiveSizeCountAndCodes();
    void namesUseTheLocalesDecimalSeparator();
    void applyKeepsWhatGoesOnTheLabels();
    void settingsOfASheetAreRecognised();
};

void TestLabels::everySheetFitsItsPaper()
{
    QVERIFY(labelSheets().size() >= 15);
    for (const LabelSheet &sheet : labelSheets()) {
        const QString name = sheet.key();
        QVERIFY2(findPaperFormat(QString::fromLatin1(sheet.paper)), qPrintable(name));
        QVERIFY2(sheet.unit == LengthUnit::Millimeter || sheet.unit == LengthUnit::Inch,
                 qPrintable(name));
        QVERIFY2(sheet.columns >= 1 && sheet.rows >= 1, qPrintable(name));
        QVERIFY2(sheet.width > 0.0 && sheet.height > 0.0, qPrintable(name));
        QVERIFY2(sheet.left >= 0.0 && sheet.top >= 0.0, qPrintable(name));
        // Labels do not overlap: the pitch holds a label, and the gap is what is left.
        QVERIFY2(sheet.columnPitch >= sheet.width && sheet.rowPitch >= sheet.height,
                 qPrintable(name));
        QVERIFY2(sheet.columnGap() >= 0.0 && sheet.rowGap() >= 0.0, qPrintable(name));
        // The last label ends on the paper.
        const QSizeF paper = paperIn(sheet);
        const double tolerance = toleranceFor(sheet);
        const double right = sheet.left + (sheet.columns - 1) * sheet.columnPitch + sheet.width;
        const double bottom = sheet.top + (sheet.rows - 1) * sheet.rowPitch + sheet.height;
        QVERIFY2(right <= paper.width() + tolerance, qPrintable(name));
        QVERIFY2(bottom <= paper.height() + tolerance, qPrintable(name));
        QVERIFY2(sheet.edgeDistance() >= 0.0, qPrintable(name));
        QVERIFY2(!sheet.codeList().isEmpty(), qPrintable(name));
    }
}

void TestLabels::marginsMatchOnOppositeSides()
{
    // Every maker's layout here is symmetric, so a figure copied wrong shows as a margin
    // that differs from its opposite: pitch, size and margins add up to the paper.
    for (const LabelSheet &sheet : labelSheets()) {
        const QSizeF paper = paperIn(sheet);
        const double tolerance = toleranceFor(sheet);
        const double right =
            paper.width() - sheet.left - (sheet.columns - 1) * sheet.columnPitch - sheet.width;
        const double bottom =
            paper.height() - sheet.top - (sheet.rows - 1) * sheet.rowPitch - sheet.height;
        QVERIFY2(qAbs(right - sheet.left) <= tolerance,
                 qPrintable(QStringLiteral("%1: left %2, right %3")
                                .arg(sheet.key())
                                .arg(sheet.left)
                                .arg(right)));
        QVERIFY2(qAbs(bottom - sheet.top) <= tolerance,
                 qPrintable(QStringLiteral("%1: top %2, bottom %3")
                                .arg(sheet.key())
                                .arg(sheet.top)
                                .arg(bottom)));
    }
}

void TestLabels::sheetsComeInOrder()
{
    // A4 first, then Letter, each by the number of labels and then their size.
    const auto rank = [](const LabelSheet &sheet) {
        return std::make_tuple(qstrcmp(sheet.paper, "A4") == 0 ? 0 : 1, sheet.labelCount(),
                               sheet.labelSize().width(), sheet.labelSize().height());
    };
    const std::span<const LabelSheet> sheets = labelSheets();
    for (size_t i = 1; i < sheets.size(); ++i)
        QVERIFY2(rank(sheets[i - 1]) < rank(sheets[i]), qPrintable(sheets[i].key()));
}

void TestLabels::gridPlacesEveryLabel()
{
    for (const LabelSheet &sheet : labelSheets()) {
        LayoutPreset preset;
        applyLabelSheet(preset, sheet);
        // Photos of either shape: the cells lie as the labels do whatever the photos.
        for (const double aspect : {1.5, 1.0 / 1.5}) {
            const GridPlan plan = planGrid(preset, aspect);
            QVERIFY2(plan.isValid(), qPrintable(sheet.key() + QStringLiteral(": ") + plan.error));
            QCOMPARE(plan.orientation, Orientation::Portrait);
            QCOMPARE(plan.columns, sheet.columns);
            QCOMPARE(plan.rows, sheet.rows);
            QCOMPARE(plan.cellsPerSheet(), sheet.labelCount());
            for (int row = 0; row < sheet.rows; ++row) {
                for (int column = 0; column < sheet.columns; ++column) {
                    const QRectF &cell =
                        plan.cells[static_cast<size_t>(row * sheet.columns + column)];
                    const double x = toPoints(sheet.left + column * sheet.columnPitch, sheet.unit);
                    const double y = toPoints(sheet.top + row * sheet.rowPitch, sheet.unit);
                    QVERIFY2(nearPt(cell.left(), x) && nearPt(cell.top(), y),
                             qPrintable(sheet.key()));
                    QVERIFY2(nearPt(cell.width(), toPoints(sheet.width, sheet.unit))
                                 && nearPt(cell.height(), toPoints(sheet.height, sheet.unit)),
                             qPrintable(sheet.key()));
                }
            }
        }
    }
}

void TestLabels::layoutFillsTheLabelsUpright()
{
    LayoutPreset preset;
    applyLabelSheet(preset, sheetWith("L7160"));
    preset.grid.copies = kFillSheet;
    // An upright photo stays upright in the labels lying across, filling them.
    const Layout layout = presetLayout(preset, {GridImage{QSizeF(2000, 3000), {}, {}, {}, {}}});
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 1);
    const Sheet &page = layout.sheets[0];
    QCOMPARE(static_cast<int>(page.placements.size()), 21);
    for (const Placement &placement : page.placements) {
        QCOMPARE(placement.quarterTurns, 0);
        QVERIFY(placement.bleed.isNull());
    }
    QVERIFY(page.cropMarks.empty() && page.cutLines.empty() && page.registrationMarks.empty());
    QVERIFY(nearPt(page.placements[0].trim.left(), mmToPt(7.21)));
    QVERIFY(nearPt(page.placements[0].trim.top(), mmToPt(15.15)));
    QVERIFY(nearPt(page.placements[20].trim.right(), mmToPt(210.0 - 7.21)));
}

void TestLabels::keysAndCodesFindTheirSheet()
{
    QSet<QString> keys;
    QSet<QString> codes;
    for (const LabelSheet &sheet : labelSheets()) {
        const QString key = sheet.key();
        QVERIFY2(!keys.contains(key), qPrintable(key));
        keys.insert(key);
        QCOMPARE(findLabelSheet(key), &sheet);
        QCOMPARE(findLabelSheet(key.toUpper()), &sheet);
        for (const QString &code : sheet.codeList()) {
            QVERIFY2(!codes.contains(code), qPrintable(code));
            codes.insert(code);
            QCOMPARE(findLabelSheet(code), &sheet);
            QCOMPARE(findLabelSheet(code.toLower()), &sheet);
            QCOMPARE(findLabelSheet(QString(code).replace(u' ', u'-')), &sheet);
            // Without the maker's name too.
            QCOMPARE(findLabelSheet(code.section(u' ', -1)), &sheet);
        }
    }
    QCOMPARE(findLabelSheet(u"a4-21-63.5x38.1mm"), &sheetWith("L7160"));
    QCOMPARE(findLabelSheet(u"letter-30-2.625x1in"), &sheetWith("5160"));
    QCOMPARE(findLabelSheet(u"herma4677"), &sheetWith("L7160"));
    QCOMPARE(findLabelSheet(u"j8160"), &sheetWith("L7160"));
    // Not u"", which MSVC finds unreachable code for in Qt's length of a literal.
    QVERIFY(!findLabelSheet(QString()));
    QVERIFY(!findLabelSheet(u" - "));
    QVERIFY(!findLabelSheet(u"L9999"));
    QVERIFY(!findLabelSheet(u"Herma"));
}

void TestLabels::namesGiveSizeCountAndCodes()
{
    const QLocale c = QLocale::c();
    QCOMPARE(labelSheetName(sheetWith("L7160"), c),
             QStringLiteral("A4, 21 labels 63.5 × 38.1 mm (L7160, Herma 4677)"));
    // The first code of each maker, sizes to a tenth of a millimetre or a thousandth of an
    // inch.
    QCOMPARE(labelSheetName(sheetWith("3474"), c),
             QStringLiteral("A4, 24 labels 70 × 37.1 mm (3474, Herma 4464)"));
    QCOMPARE(labelSheetName(sheetWith("Herma 4272"), c),
             QStringLiteral("A4, 44 labels 48.3 × 25.4 mm (Herma 4272)"));
    QCOMPARE(labelSheetName(sheetWith("5160"), c),
             QStringLiteral("Letter, 30 labels 2.625 × 1 in (5160)"));
    QCOMPARE(labelSheetName(sheetWith("5162"), c),
             QStringLiteral("Letter, 14 labels 4 × 1.333 in (5162)"));
    QCOMPARE(labelSheetName(sheetWith("3478"), c),
             QStringLiteral("A4, 1 label 210 × 297 mm (3478, Herma 4428)"));
    // The key goes with the name.
    QCOMPARE(sheetWith("3474").key(), QStringLiteral("a4-24-70x37.1mm"));
    QCOMPARE(sheetWith("5162").key(), QStringLiteral("letter-14-4x1.333in"));
}

void TestLabels::namesUseTheLocalesDecimalSeparator()
{
    const QString name = labelSheetName(sheetWith("L7160"), QLocale(QLocale::Czech));
    QVERIFY2(name.contains(QStringLiteral("63,5 × 38,1 mm")), qPrintable(name));
    // Keys stay the same everywhere.
    const QLocale before;
    QLocale::setDefault(QLocale(QLocale::Czech));
    const QString key = sheetWith("L7160").key();
    QLocale::setDefault(before);
    QCOMPARE(key, QStringLiteral("a4-21-63.5x38.1mm"));
}

void TestLabels::applyKeepsWhatGoesOnTheLabels()
{
    LayoutPreset preset;
    preset.mode = LayoutMode::Photo;
    preset.bleed = mmToPt(3.0);
    preset.orientation = OrientationMode::Landscape;
    preset.grid.copies = 7;
    preset.grid.sizing = CellSizing::Fit;
    preset.grid.autoRotate = true;
    preset.grid.mixedOrientation = true;
    preset.text.watermark.text = QStringLiteral("PROOF");
    preset.fields.fields.push_back(TextField{});
    applyLabelSheet(preset, sheetWith("L7163"));
    QCOMPARE(preset.mode, LayoutMode::Grid);
    QCOMPARE(preset.orientation, OrientationMode::Portrait);
    QCOMPARE(preset.bleed, 0.0);
    QVERIFY(!preset.marks.cropMarks && !preset.marks.registrationMarks && !preset.marks.cutLines);
    QVERIFY(!preset.grid.autoRotate);
    QVERIFY(!preset.grid.mixedOrientation);
    // The narrowest margin of the sheet, 4.67 mm at the sides.
    QVERIFY(nearPt(preset.margins.left(), mmToPt(4.67)));
    QCOMPARE(preset.margins.left(), preset.margins.top());
    QCOMPARE(preset.grid.cells.cells, GridCells::Placed);
    QVERIFY(nearPt(preset.grid.cells.columnGap, mmToPt(2.54)));
    QCOMPARE(preset.grid.cells.rowGap, 0.0);
    // Untouched.
    QCOMPARE(preset.grid.copies, 7);
    QCOMPARE(preset.grid.sizing, CellSizing::Fit);
    QCOMPARE(preset.text.watermark.text, QStringLiteral("PROOF"));
    QCOMPARE(preset.fields.fields.size(), size_t(1));
}

void TestLabels::settingsOfASheetAreRecognised()
{
    for (const LabelSheet &sheet : labelSheets()) {
        LayoutPreset preset;
        applyLabelSheet(preset, sheet);
        QCOMPARE(labelSheetOf(preset), &sheet);
        // Through a preset file and back, where lengths are text.
        const std::optional<LayoutPreset> read = presetFromJson(presetToJson(preset));
        QVERIFY(read);
        QCOMPARE(labelSheetOf(*read), &sheet);
    }
    LayoutPreset preset;
    applyLabelSheet(preset, sheetWith("L7160"));
    // Margins, bleed, marks and what goes on the labels have no say.
    preset.margins = QMarginsF();
    preset.marks.cutLines = true;
    preset.grid.copies = kFillSheet;
    preset.orientation = OrientationMode::Auto;
    QCOMPARE(labelSheetOf(preset), &sheetWith("L7160"));
    // Any change of where the labels are does.
    for (const auto &change : std::vector<std::function<void(LayoutPreset &)>>{
             [](LayoutPreset &p) { p.grid.cells.firstCell.rx() += 1.0; },
             [](LayoutPreset &p) { p.grid.cells.columnGap += 1.0; },
             [](LayoutPreset &p) { p.grid.cells.rows = 6; },
             [](LayoutPreset &p) { p.grid.cells.cellSize.rwidth() -= 1.0; },
             [](LayoutPreset &p) { p.grid.cells.cells = GridCells::Size; },
             [](LayoutPreset &p) { p.orientation = OrientationMode::Landscape; },
             [](LayoutPreset &p) { p.paperSize = findPaperFormat(u"Letter")->sizePt(); },
             [](LayoutPreset &p) { p.mode = LayoutMode::Photo; },
         }) {
        LayoutPreset changed = preset;
        change(changed);
        QVERIFY(!labelSheetOf(changed));
    }
    // A gap matters only between two labels: the full sheet has none.
    applyLabelSheet(preset, sheetWith("3478"));
    preset.grid.cells.columnGap = mmToPt(5.0);
    QCOMPARE(labelSheetOf(preset), &sheetWith("3478"));
}

QTEST_GUILESS_MAIN(TestLabels)
#include "tst_labels.moc"
