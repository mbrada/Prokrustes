// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/fit.h"
#include "core/grid.h"
#include "core/marks.h"
#include "core/paper.h"
#include "core/units.h"

#include <QTest>

#include <algorithm>
#include <limits>
#include <optional>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-6;

bool nearMm(double pt, double mm)
{
    return qAbs(ptToMm(pt) - mm) < kTolerance;
}

bool nearMm(const QRectF &rect, double x, double y, double width, double height)
{
    return nearMm(rect.x(), x) && nearMm(rect.y(), y) && nearMm(rect.width(), width)
        && nearMm(rect.height(), height);
}

bool nearMm(const QMarginsF &margins, double left, double top, double right, double bottom)
{
    return nearMm(margins.left(), left) && nearMm(margins.top(), top)
        && nearMm(margins.right(), right) && nearMm(margins.bottom(), bottom);
}

// A4 with 10 mm margins: 190 x 277 mm inside them (277 x 190 mm in landscape).
GridSpec a4Spec(OrientationMode mode = OrientationMode::Portrait)
{
    GridSpec spec;
    spec.paperSize = findPaperFormat(u"A4")->sizePt();
    const double margin = mmToPt(10.0);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.orientation = mode;
    return spec;
}

GridSpec countSpec(int columns, int rows, OrientationMode mode = OrientationMode::Portrait)
{
    GridSpec spec = a4Spec(mode);
    spec.cells = GridCells::Count;
    spec.columns = columns;
    spec.rows = rows;
    return spec;
}

GridSpec sizeSpec(double widthMm, double heightMm,
                  OrientationMode mode = OrientationMode::Portrait)
{
    GridSpec spec = a4Spec(mode);
    spec.cells = GridCells::Size;
    spec.cellSize = QSizeF(mmToPt(widthMm), mmToPt(heightMm));
    return spec;
}

// 3 x 7 cells of 63.5 x 38.1 mm with 2.54 mm between columns, the first 7.21 mm from the
// left edge and 15.15 mm from the top, as on a sheet of address labels; 5 mm margins.
GridSpec placedSpec(OrientationMode mode = OrientationMode::Portrait)
{
    GridSpec spec = a4Spec(mode);
    const double margin = mmToPt(5.0);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.cells = GridCells::Placed;
    spec.columns = 3;
    spec.rows = 7;
    spec.cellSize = QSizeF(mmToPt(63.5), mmToPt(38.1));
    spec.columnGap = mmToPt(2.54);
    spec.firstCell = QPointF(mmToPt(7.21), mmToPt(15.15));
    spec.autoRotate = false;
    return spec;
}

void setGaps(GridSpec &spec, double mm)
{
    spec.columnGap = mmToPt(mm);
    spec.rowGap = mmToPt(mm);
}

// 10 x 15 cm cells mixing orientations on A4 with 5 mm margins (200 x 287 mm inside
// them): two upright fill the width, and one across fits below them.
GridSpec postcardSpec()
{
    GridSpec spec = sizeSpec(100.0, 150.0);
    const double margin = mmToPt(5.0);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.mixedOrientation = true;
    return spec;
}

// Whether `line` comes nearer to `rect` than `distance`.
bool comesNear(const QLineF &line, const QRectF &rect, double distance)
{
    const QRectF zone = rect.marginsAdded({distance, distance, distance, distance});
    return std::min(line.x1(), line.x2()) < zone.right() - kTolerance
        && std::max(line.x1(), line.x2()) > zone.left() + kTolerance
        && std::min(line.y1(), line.y2()) < zone.bottom() - kTolerance
        && std::max(line.y1(), line.y2()) > zone.top() + kTolerance;
}

// `count` photos of 300 x 200 px (3:2 landscape).
std::vector<GridImage> photos(int count)
{
    return std::vector<GridImage>(static_cast<size_t>(count),
                                  GridImage{QSizeF(300, 200), {}, {}, {}, {}});
}

} // namespace

class TestGrid : public QObject
{
    Q_OBJECT

private slots:
    void countSharesTheSheet();
    void countLeavesTheGaps();
    void sizeFitsAsManyAsPossible();
    void sizeCountsTheGaps();
    void autoPicksMoreCells();
    void autoPicksTheLargerPhoto();
    void bleedStaysInsideTheMargins();
    void gapMustHoldTheBleed();
    void rejectsInvalidInput();
    void layoutFillsCellsInOrder();
    void layoutFillCutsThePhoto();
    void layoutFitKeepsTheWholePhoto();
    void layoutOneCutBleedsOutside();
    void layoutTwoCutsBleedEveryCell();
    void layoutFitBleedsWherePhotoReachesTheCut();
    void layoutAppliesTheAdjustment();
    void layoutSkipsImagesWithoutSize();
    void cellsTurnToFitMore();
    void photosTurnToTheirCell();
    void layoutErrors();
    void copiesRepeatEachImage();
    void fillSheetGivesASheetOfEach();
    void copiesOfAnImageWithoutSizeStayEmpty();
    void rowGapDiffersFromColumnGap();
    void bleedRunsWhereNoPhotoFollows();
    void cropMarksShowEachCutOnce();
    void cropMarksForTwoCuts();
    void marksSurroundTheCellsInUse();
    void registrationMarksAndCutLines();
    void mixedOrientationFitsMore();
    void mixedOrientationSideBySide();
    void mixedOrientationOnlyWhenItFitsMore();
    void mixedLayoutTurnsPhotosToTheirCells();
    void mixedOrientationBleedsBetweenTheBlocks();
    void mixedMarksStayOnTheirSide();
    void mixedPhotosTakeCellsOfTheirWay();
    void backsFollowTheirFronts();
    void backsOnTheShortEdgeStandOnTheirHeads();
    void backsInPairs();
    void backsBleedWhereTheFrontsDo();
    void backsMoveByTheOffset();
    void backsOfTurnedFrontsTurnTheOtherWay();
    void backsTurnToTheirCell();
    void backsWithoutAPicture();
    void backsInAMixedPlan();
    void placedCellsLieWhereGiven();
    void placedCellsStayInsideTheMargins();
    void placedCellsTakeTheirBleedIntoAccount();
    void placedCellsNeedAPlaceOnTheSheet();
    void placedLayoutFillsTheLabels();
};

void TestGrid::countSharesTheSheet()
{
    const GridPlan plan = planGrid(countSpec(2, 3));
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.columns, 2);
    QCOMPARE(plan.rows, 3);
    QCOMPARE(plan.cellsPerSheet(), 6);
    QCOMPARE(plan.cells.size(), size_t(6));
    // 190 / 2 by 277 / 3 mm, row by row from the top-left corner of the margins.
    QVERIFY(nearMm(plan.cells[0], 10.0, 10.0, 95.0, 277.0 / 3.0));
    QVERIFY(nearMm(plan.cells[1], 105.0, 10.0, 95.0, 277.0 / 3.0));
    QVERIFY(nearMm(plan.cells[2], 10.0, 10.0 + 277.0 / 3.0, 95.0, 277.0 / 3.0));
    QVERIFY(nearMm(plan.cells[5].bottomRight().x(), 200.0));
    QVERIFY(nearMm(plan.cells[5].bottomRight().y(), 287.0));
}

void TestGrid::countLeavesTheGaps()
{
    GridSpec spec = countSpec(2, 2);
    spec.columnGap = mmToPt(4.0);
    spec.rowGap = mmToPt(7.0);
    const GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    // (190 - 4) / 2 = 93 mm wide, (277 - 7) / 2 = 135 mm tall.
    QVERIFY(nearMm(plan.cells[0], 10.0, 10.0, 93.0, 135.0));
    QVERIFY(nearMm(plan.cells[1], 107.0, 10.0, 93.0, 135.0));
    QVERIFY(nearMm(plan.cells[2], 10.0, 152.0, 93.0, 135.0));
}

void TestGrid::sizeFitsAsManyAsPossible()
{
    // 9 x 13 cm: 2 x 2 in 190 x 277 mm, the 180 x 260 mm block centred.
    const GridPlan plan = planGrid(sizeSpec(90.0, 130.0));
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.columns, 2);
    QCOMPARE(plan.rows, 2);
    QVERIFY(nearMm(plan.cells[0], 15.0, 18.5, 90.0, 130.0));
    QVERIFY(nearMm(plan.cells[3], 105.0, 148.5, 90.0, 130.0));

    // Exactly as wide as the room still fits.
    const GridPlan exact = planGrid(sizeSpec(95.0, 277.0));
    QVERIFY2(exact.isValid(), qPrintable(exact.error));
    QCOMPARE(exact.cellsPerSheet(), 2);
}

void TestGrid::sizeCountsTheGaps()
{
    GridSpec spec = sizeSpec(90.0, 130.0);
    setGaps(spec, 10.0);
    GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.cellsPerSheet(), 4); // 190 and 270 mm with the gaps
    QVERIFY(nearMm(plan.cells[1].left() - plan.cells[0].right(), 10.0));
    QVERIFY(nearMm(plan.cells[2].top() - plan.cells[0].bottom(), 10.0));

    setGaps(spec, 11.0); // 191 mm: one column only
    plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.columns, 1);
    QCOMPARE(plan.rows, 2);
}

void TestGrid::autoPicksMoreCells()
{
    // 10 x 15 cm: one on portrait A4, two side by side on landscape.
    GridSpec spec = sizeSpec(100.0, 150.0, OrientationMode::Auto);
    spec.autoRotate = false;
    GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Landscape);
    QCOMPARE(plan.cellsPerSheet(), 2);

    // 9 x 13 cm: four on portrait, three on landscape.
    spec = sizeSpec(90.0, 130.0, OrientationMode::Auto);
    spec.autoRotate = false;
    plan = planGrid(spec);
    QCOMPARE(plan.orientation, Orientation::Portrait);
    QCOMPARE(plan.cellsPerSheet(), 4);
}

void TestGrid::autoPicksTheLargerPhoto()
{
    // 2 x 2 cells are tall on portrait A4 and wide on landscape A4.
    GridSpec spec = countSpec(2, 2, OrientationMode::Auto);
    spec.sizing = CellSizing::Fit;
    spec.autoRotate = false;
    QCOMPARE(planGrid(spec, 1.5).orientation, Orientation::Landscape);
    QCOMPARE(planGrid(spec, 2.0 / 3.0).orientation, Orientation::Portrait);
    // Filling shows more of the photo in the cell closer to its shape.
    spec.sizing = CellSizing::Fill;
    QCOMPARE(planGrid(spec, 1.5).orientation, Orientation::Landscape);
    QCOMPARE(planGrid(spec, 2.0 / 3.0).orientation, Orientation::Portrait);
}

void TestGrid::bleedStaysInsideTheMargins()
{
    GridSpec spec = countSpec(2, 2);
    spec.bleed = mmToPt(3.0);
    GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    // The grid shrinks by the bleed on every side: 184 x 271 mm.
    QVERIFY(nearMm(plan.cells[0], 13.0, 13.0, 92.0, 135.5));
    QVERIFY(nearMm(plan.bleed, 3.0));

    // 95 mm cells fit twice into 190 mm, but not with 3 mm of bleed on both sides.
    spec = sizeSpec(95.0, 130.0);
    QCOMPARE(planGrid(spec).columns, 2);
    spec.bleed = mmToPt(3.0);
    QCOMPARE(planGrid(spec).columns, 1);

    spec = sizeSpec(190.0, 130.0);
    spec.bleed = mmToPt(3.0);
    spec.autoRotate = false;
    plan = planGrid(spec);
    QVERIFY(!plan.isValid());
    QVERIFY(plan.error.contains(u"bleed"));
}

void TestGrid::gapMustHoldTheBleed()
{
    GridSpec spec = sizeSpec(60.0, 80.0);
    spec.bleed = mmToPt(3.0);
    for (double gap : {0.0, 6.0, 10.0}) {
        setGaps(spec, gap);
        const GridPlan plan = planGrid(spec);
        QVERIFY2(plan.isValid(), qPrintable(plan.error));
    }
    spec.columnGap = mmToPt(3.0);
    spec.rowGap = 0.0;
    GridPlan plan = planGrid(spec);
    QVERIFY(!plan.isValid());
    QVERIFY(plan.error.contains(u"columns"));
    spec.columnGap = 0.0;
    spec.rowGap = mmToPt(5.9);
    plan = planGrid(spec);
    QVERIFY(!plan.isValid());
    QVERIFY(plan.error.contains(u"rows"));

    // A single column has no gap between columns to check.
    spec = countSpec(1, 3);
    spec.bleed = mmToPt(3.0);
    spec.columnGap = mmToPt(3.0);
    plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
}

void TestGrid::rejectsInvalidInput()
{
    QVERIFY(!planGrid(countSpec(0, 2)).isValid());
    QVERIFY(!planGrid(countSpec(2, -1)).isValid());
    QVERIFY(!planGrid(sizeSpec(0.0, 100.0)).isValid());
    QVERIFY(!planGrid(countSpec(2, 2), 0.0).isValid());

    GridSpec spec = countSpec(2, 2);
    spec.columnGap = -1.0;
    QVERIFY(!planGrid(spec).isValid());
    spec = countSpec(2, 2);
    spec.bleed = -1.0;
    QVERIFY(!planGrid(spec).isValid());
    spec = countSpec(2, 2);
    spec.paperSize = QSizeF();
    QVERIFY(!planGrid(spec).isValid());

    // 100 columns with 2 mm between them need 198 mm before any cell.
    spec = countSpec(100, 1);
    spec.columnGap = mmToPt(2.0);
    const GridPlan plan = planGrid(spec);
    QVERIFY(!plan.isValid());
    QVERIFY(plan.error.contains(u"fewer"));

    spec = countSpec(2, 2);
    const double huge = mmToPt(150.0);
    spec.margins = QMarginsF(huge, huge, huge, huge);
    QVERIFY(!planGrid(spec).isValid());
}

void TestGrid::layoutFillsCellsInOrder()
{
    const GridPlan plan = planGrid(countSpec(2, 2));
    const Layout layout = gridLayout(plan, photos(5));
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(layout.sheets[0].placements.size(), size_t(4));
    QCOMPARE(layout.sheets[1].placements.size(), size_t(1));
    for (int i = 0; i < 4; ++i) {
        const Placement &placement = layout.sheets[0].placements[size_t(i)];
        QCOMPARE(placement.image, i);
        QCOMPARE(placement.trim, plan.cells[size_t(i)]);
    }
    QCOMPARE(layout.sheets[1].placements[0].image, 4);
    QCOMPARE(layout.sheets[1].placements[0].trim, plan.cells[0]);
    for (const Sheet &sheet : layout.sheets) {
        QCOMPARE(sheet.size, plan.sheetSize);
        QVERIFY(sheet.trimBox.isEmpty());
    }
}

void TestGrid::layoutFillCutsThePhoto()
{
    // 95 x 138.5 mm cells: a 3:2 photo shows its middle part.
    GridSpec spec = countSpec(2, 2);
    spec.autoRotate = false;
    const GridPlan plan = planGrid(spec);
    const Layout layout = gridLayout(plan, photos(1));
    const Placement &placement = layout.sheets[0].placements[0];
    QCOMPARE(placement.trim, plan.cells[0]);
    const QRectF expected = fillShare(1.5, 95.0 / 138.5);
    QVERIFY(qAbs(placement.source.width() - expected.width()) < kTolerance);
    QVERIFY(qAbs(placement.source.center().x() - 0.5) < kTolerance);
    QCOMPARE(placement.source.height(), 1.0);
    QCOMPARE(placement.bleed, QMarginsF());
}

void TestGrid::layoutFitKeepsTheWholePhoto()
{
    GridSpec spec = countSpec(2, 2);
    spec.sizing = CellSizing::Fit;
    spec.autoRotate = false;
    const GridPlan plan = planGrid(spec);
    const Layout layout = gridLayout(plan, photos(1));
    const Placement &placement = layout.sheets[0].placements[0];
    // 95 x 63.3 mm, centred in the 95 x 138.5 mm cell.
    QVERIFY(nearMm(placement.trim.width(), 95.0));
    QVERIFY(nearMm(placement.trim.height(), 95.0 / 1.5));
    QVERIFY((placement.trim.center() - plan.cells[0].center()).manhattanLength() < kTolerance);
    QCOMPARE(placement.source, QRectF(0, 0, 1, 1));
}

void TestGrid::layoutOneCutBleedsOutside()
{
    GridSpec spec = countSpec(3, 2);
    spec.bleed = mmToPt(3.0);
    spec.autoRotate = false;
    const Layout layout = gridLayout(planGrid(spec), photos(6));
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    const auto &placements = layout.sheets[0].placements;
    QVERIFY(nearMm(placements[0].bleed, 3, 3, 0, 0));
    QVERIFY(nearMm(placements[1].bleed, 0, 3, 0, 0));
    QVERIFY(nearMm(placements[2].bleed, 0, 3, 3, 0));
    QVERIFY(nearMm(placements[3].bleed, 3, 0, 0, 3));
    QVERIFY(nearMm(placements[4].bleed, 0, 0, 0, 3));
    QVERIFY(nearMm(placements[5].bleed, 0, 0, 3, 3));
    // The picture runs into the bleed: the source covers more than the trim's share.
    const QRectF trim = placements[0].trim;
    const QRectF plain = fillShare(1.5, trim.width() / trim.height());
    QVERIFY(placements[0].source.width() > plain.width());
    QVERIFY(placements[0].source.height() > plain.height() - kTolerance);
}

void TestGrid::layoutTwoCutsBleedEveryCell()
{
    GridSpec spec = countSpec(2, 2);
    spec.bleed = mmToPt(3.0);
    spec.columnGap = mmToPt(6.0);
    const Layout layout = gridLayout(planGrid(spec), photos(4));
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    const auto &placements = layout.sheets[0].placements;
    // Two cuts between columns, one between rows.
    QVERIFY(nearMm(placements[0].bleed, 3, 3, 3, 0));
    QVERIFY(nearMm(placements[1].bleed, 3, 3, 3, 0));
    QVERIFY(nearMm(placements[3].bleed, 3, 0, 3, 3));
    // Neighbouring bleeds meet in the gap without overlapping.
    QVERIFY(placements[0].drawn().right() <= placements[1].drawn().left() + kTolerance);
}

void TestGrid::layoutFitBleedsWherePhotoReachesTheCut()
{
    GridSpec spec = countSpec(2, 2);
    spec.sizing = CellSizing::Fit;
    spec.autoRotate = false;
    spec.bleed = mmToPt(3.0);
    setGaps(spec, 6.0);
    const Layout layout = gridLayout(planGrid(spec), photos(1));
    // A 3:2 photo spans the width of a tall cell; paper stays above and below it.
    QVERIFY(nearMm(layout.sheets[0].placements[0].bleed, 3, 0, 3, 0));
}

void TestGrid::layoutAppliesTheAdjustment()
{
    // Turned once, 300 x 200 px stands up as 2:3, then the left half is kept: 1:3.
    ImageAdjust adjust;
    adjust.quarterTurns = 1;
    adjust.crop = QRectF(0.0, 0.0, 0.5, 1.0);
    GridSpec spec = countSpec(2, 2);
    spec.sizing = CellSizing::Fit;
    spec.autoRotate = false;
    const GridPlan plan = planGrid(spec);
    const Layout layout = gridLayout(plan, {GridImage{QSizeF(300, 200), adjust, {}, {}, {}}});
    const Placement &placement = layout.sheets[0].placements[0];
    QCOMPARE(placement.quarterTurns, 1);
    QVERIFY(qAbs(placement.trim.width() / placement.trim.height() - 1.0 / 3.0) < kTolerance);
    QCOMPARE(placement.source, storedShare(QRectF(0, 0, 1, 1), adjust));
}

void TestGrid::layoutSkipsImagesWithoutSize()
{
    std::vector<GridImage> images = photos(3);
    images[1].size = QSizeF();
    const Layout layout = gridLayout(planGrid(countSpec(2, 2)), images);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    const auto &placements = layout.sheets[0].placements;
    QCOMPARE(placements.size(), size_t(2));
    QCOMPARE(placements[1].image, 2);
    QCOMPARE(placements[1].trim, planGrid(countSpec(2, 2)).cells[2]);
}

void TestGrid::cellsTurnToFitMore()
{
    // 13 x 9 cm: three in a column on portrait A4, four as 9 x 13 cm.
    GridSpec spec = sizeSpec(130.0, 90.0);
    GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.cellsPerSheet(), 4);
    QVERIFY(nearMm(plan.cellSize.width(), 90.0));
    QVERIFY(nearMm(plan.cellSize.height(), 130.0));

    spec.autoRotate = false;
    plan = planGrid(spec);
    QCOMPARE(plan.cellsPerSheet(), 3);
    QVERIFY(nearMm(plan.cellSize.width(), 130.0));

    // A cell that only fits turned.
    spec = sizeSpec(250.0, 100.0);
    plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(nearMm(plan.cellSize.width(), 100.0));
    spec.autoRotate = false;
    QVERIFY(!planGrid(spec).isValid());

    // 9 x 13 cm on either sheet: four on portrait as given beat three otherwise, and
    // the cells keep the size given on a tie.
    spec = sizeSpec(90.0, 130.0, OrientationMode::Auto);
    plan = planGrid(spec);
    QCOMPARE(plan.cellsPerSheet(), 4);
    QCOMPARE(plan.orientation, Orientation::Portrait);
    QVERIFY(nearMm(plan.cellSize.width(), 90.0));
}

void TestGrid::photosTurnToTheirCell()
{
    // Tall 95 x 138.5 mm cells on portrait A4.
    std::vector<GridImage> images = photos(4);
    images[1].size = QSizeF(200, 300); // already upright
    images[2].size = QSizeF(250, 250); // square
    images[3].adjust.quarterTurns = 3; // turned upright by the user
    const GridPlan plan = planGrid(countSpec(2, 2));
    const Layout layout = gridLayout(plan, images);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    const auto &placements = layout.sheets[0].placements;
    QCOMPARE(placements[0].quarterTurns, 1);
    QCOMPARE(placements[1].quarterTurns, 0);
    QCOMPARE(placements[2].quarterTurns, 0);
    QCOMPARE(placements[3].quarterTurns, 3);

    // The turned photo fills its cell like an upright 2:3 photo would.
    ImageAdjust upright;
    upright.quarterTurns = 1;
    const QRectF cell = plan.cells[0];
    const QRectF expected = storedShare(fillShare(2.0 / 3.0, cell.width() / cell.height()),
                                        upright);
    QVERIFY(qAbs(placements[0].source.width() - expected.width()) < kTolerance);
    QVERIFY(qAbs(placements[0].source.height() - expected.height()) < kTolerance);

    // Fitted, it fills the cell's height instead of only its width.
    GridSpec spec = countSpec(2, 2);
    spec.sizing = CellSizing::Fit;
    const Layout fitted = gridLayout(planGrid(spec), photos(1));
    QVERIFY(nearMm(fitted.sheets[0].placements[0].trim.height(), 138.5));
    QVERIFY(nearMm(fitted.sheets[0].placements[0].trim.width(), 138.5 / 1.5));

    // With turning, a tall and a wide cell print a 3:2 photo equally large: portrait wins.
    spec.orientation = OrientationMode::Auto;
    QCOMPARE(planGrid(spec, 1.5).orientation, Orientation::Portrait);
}

void TestGrid::layoutErrors()
{
    GridPlan invalid = planGrid(countSpec(0, 2));
    Layout layout = gridLayout(invalid, photos(2));
    QCOMPARE(layout.error, invalid.error);
    QCOMPARE(layout.sheetCount(), 0);

    layout = gridLayout(planGrid(countSpec(2, 2)), {});
    QVERIFY(!layout.isValid());
}

void TestGrid::copiesRepeatEachImage()
{
    // Three copies of two photos in 2 x 2 cells: six cells on two sheets, in order.
    const GridPlan plan = planGrid(countSpec(2, 2));
    QCOMPARE(copiesPerImage(plan, 3), 3);
    const Layout layout = gridLayout(plan, photos(2), {}, 3);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    std::vector<int> images;
    for (const Sheet &sheet : layout.sheets) {
        for (const Placement &placement : sheet.placements)
            images.push_back(placement.image);
    }
    QCOMPARE(images, std::vector<int>({0, 0, 0, 1, 1, 1}));
    QCOMPARE(layout.sheets[1].placements[1].trim, plan.cells[1]);
    // One copy is the plain grid.
    QCOMPARE(gridLayout(plan, photos(2), {}, 1).sheets[0].placements.size(), size_t(2));

    QCOMPARE(gridLayout(plan, photos(2), {}, -1).error,
             QStringLiteral("The number of copies cannot be negative."));
}

void TestGrid::fillSheetGivesASheetOfEach()
{
    // Business cards: 2 x 5 cells of 85 x 55 mm on A4.
    const GridPlan plan = planGrid(sizeSpec(85.0, 55.0));
    QCOMPARE(plan.cellsPerSheet(), 10);
    QCOMPARE(copiesPerImage(plan, kFillSheet), 10);
    const Layout layout = gridLayout(plan, photos(3), {}, kFillSheet);
    QCOMPARE(layout.sheetCount(), 3);
    for (int index = 0; index < 3; ++index) {
        const Sheet &sheet = layout.sheets[size_t(index)];
        QCOMPARE(sheet.placements.size(), size_t(10));
        QVERIFY(std::all_of(sheet.placements.begin(), sheet.placements.end(),
                            [index](const Placement &placement) {
                                return placement.image == index;
                            }));
    }
    // The block is full, so its marks are those of a whole grid. The 10 mm margins leave
    // 1 mm above and below it, too little for a mark: the six cuts down are marked on both
    // sides, the three across not at all.
    QCOMPARE(layout.sheets[0].cropMarks.size(), size_t(2 * 6));
}

void TestGrid::copiesOfAnImageWithoutSizeStayEmpty()
{
    // Two copies each in 2 x 2 cells: the unreadable second photo leaves the bottom row
    // empty, so the top row bleeds into it.
    GridSpec spec = countSpec(2, 2);
    spec.bleed = mmToPt(3.0);
    std::vector<GridImage> images = photos(2);
    images[1].size = QSizeF();
    const Layout layout = gridLayout(planGrid(spec), images, {}, 2);
    QCOMPARE(layout.sheetCount(), 1);
    const auto &placements = layout.sheets[0].placements;
    QCOMPARE(placements.size(), size_t(2));
    QCOMPARE(placements[0].image, 0);
    QCOMPARE(placements[1].image, 0);
    QVERIFY(nearMm(placements[0].bleed, 3, 3, 0, 3));
    QVERIFY(nearMm(placements[1].bleed, 0, 3, 3, 3));
}

void TestGrid::rowGapDiffersFromColumnGap()
{
    // A label sheet: 63.5 x 38.1 mm labels, 2.54 mm between columns and none between
    // rows, centred on A4 with 7 mm margins, lands where the labels are (Avery L7160).
    GridSpec spec = sizeSpec(63.5, 38.1);
    const double margin = mmToPt(7.0);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.columnGap = mmToPt(2.54);
    spec.rowGap = 0.0;
    const GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.columns, 3);
    QCOMPARE(plan.rows, 7);
    const auto near = [](double pt, double mm) { return qAbs(ptToMm(pt) - mm) < 1e-3; };
    QVERIFY(near(plan.cells[0].left(), 7.21));
    QVERIFY(near(plan.cells[0].top(), 15.15));
    QVERIFY(near(plan.cells[1].left(), 7.21 + 66.04));
    QVERIFY(near(plan.cells[3].top(), 15.15 + 38.1));
}

void TestGrid::bleedRunsWhereNoPhotoFollows()
{
    // Three photos in 2 x 2 cells with one cut between them: the second and third run
    // into the empty fourth cell, the edges they share with photos get no bleed.
    GridSpec spec = countSpec(2, 2);
    spec.bleed = mmToPt(3.0);
    const Layout layout = gridLayout(planGrid(spec), photos(3));
    const auto &placements = layout.sheets[0].placements;
    QVERIFY(nearMm(placements[0].bleed, 3, 3, 0, 0));
    QVERIFY(nearMm(placements[1].bleed, 0, 3, 3, 3));
    QVERIFY(nearMm(placements[2].bleed, 3, 0, 3, 3));

    // An image without a size leaves a hole its neighbours bleed into.
    std::vector<GridImage> images = photos(4);
    images[3].size = QSizeF();
    QCOMPARE(gridLayout(planGrid(spec), images).sheets[0].placements[2].bleed,
             placements[2].bleed);
}

void TestGrid::cropMarksShowEachCutOnce()
{
    // 2 x 2 cells of 9 x 13 cm, one cut between them: three cuts each way. The block is
    // 5 mm from the margins at the sides, 8.5 mm at the top and bottom.
    const GridPlan plan = planGrid(sizeSpec(90.0, 130.0));
    const Sheet sheet = gridLayout(plan, photos(4)).sheets[0];
    QCOMPARE(sheet.cropMarks.size(), size_t(12));
    QVector<double> xs, ys;
    for (const QLineF &mark : sheet.cropMarks) {
        if (mark.x1() == mark.x2()) {
            xs << ptToMm(mark.x1());
            QVERIFY(mark.y2() <= plan.cells[0].top() || mark.y1() >= plan.cells[3].bottom());
        } else {
            ys << ptToMm(mark.y1());
            QVERIFY(mark.x2() <= plan.cells[0].left() || mark.x1() >= plan.cells[3].right());
        }
    }
    std::sort(xs.begin(), xs.end());
    std::sort(ys.begin(), ys.end());
    const QVector<double> expectedXs{15, 15, 105, 105, 195, 195};
    const QVector<double> expectedYs{18.5, 18.5, 148.5, 148.5, 278.5, 278.5};
    for (int i = 0; i < 6; ++i) {
        QVERIFY(qAbs(xs[i] - expectedXs[i]) < kTolerance);
        QVERIFY(qAbs(ys[i] - expectedYs[i]) < kTolerance);
    }
    // Inside the margins: 5 mm leave 3.5 mm for a mark past its 1.5 mm offset.
    const QRectF area = printableArea(plan.sheetSize, plan.margins);
    for (const QLineF &mark : sheet.cropMarks) {
        QVERIFY(area.contains(mark.p1()) && area.contains(mark.p2()));
        if (mark.y1() == mark.y2())
            QVERIFY(nearMm(qAbs(mark.dx()), 3.5));
    }
}

void TestGrid::cropMarksForTwoCuts()
{
    GridSpec spec = sizeSpec(90.0, 130.0);
    spec.columnGap = mmToPt(4.0);
    const GridPlan plan = planGrid(spec);
    QCOMPARE(plan.cellsPerSheet(), 4);
    const Sheet sheet = gridLayout(plan, photos(4)).sheets[0];
    // Four cuts down (two per column) and three across: 4 x 2 + 3 x 2 marks.
    QCOMPARE(sheet.cropMarks.size(), size_t(14));
}

void TestGrid::marksSurroundTheCellsInUse()
{
    // The second sheet holds one photo in the top-left cell: the marks of one piece.
    const GridPlan plan = planGrid(sizeSpec(90.0, 130.0));
    const Layout layout = gridLayout(plan, photos(5));
    QCOMPARE(layout.sheetCount(), 2);
    const Sheet &last = layout.sheets[1];
    QCOMPARE(last.cropMarks.size(), size_t(8));
    const QRectF cell = plan.cells[0];
    const auto onEdge = [](double at, double a, double b) {
        return qAbs(at - a) < kTolerance || qAbs(at - b) < kTolerance;
    };
    for (const QLineF &mark : last.cropMarks) {
        if (mark.x1() == mark.x2())
            QVERIFY(onEdge(mark.x1(), cell.left(), cell.right()));
        else
            QVERIFY(onEdge(mark.y1(), cell.top(), cell.bottom()));
    }

    // A sheet whose photos have no size gets no marks.
    std::vector<GridImage> images = photos(1);
    images[0].size = QSizeF();
    const Layout empty = gridLayout(plan, images);
    QCOMPARE(empty.sheetCount(), 1);
    QVERIFY(empty.sheets[0].cropMarks.empty());
    QVERIFY(empty.sheets[0].placements.empty());

    // A grid filling the sheet inside its margins leaves no room for marks.
    QVERIFY(gridLayout(planGrid(countSpec(2, 2)), photos(4)).sheets[0].cropMarks.empty());
    QVERIFY(gridLayout(plan, photos(4), MarkOptions::none()).sheets[0].cropMarks.empty());
}

void TestGrid::registrationMarksAndCutLines()
{
    GridSpec spec = sizeSpec(90.0, 130.0);
    spec.bleed = mmToPt(1.0);
    const GridPlan plan = planGrid(spec);
    MarkOptions marks;
    marks.registrationMarks = true;
    marks.cutLines = true;
    const Sheet sheet = gridLayout(plan, photos(4), marks).sheets[0];
    // Only the 8.5 mm above and below the block fit a mark 1 + 1.5 + 2 x 2.5 mm deep.
    QCOMPARE(sheet.registrationMarks.size(), size_t(2));
    // Three cuts each way, right across the block and its bleed.
    QCOMPARE(sheet.cutLines.size(), size_t(6));
    const QRectF block = plan.cells[0].united(plan.cells[3]);
    const QLineF &down = sheet.cutLines[1];
    QVERIFY(qAbs(down.x1() - plan.cells[1].left()) < kTolerance);
    QVERIFY(nearMm(block.top() - down.y1(), 1.0));
    QVERIFY(nearMm(down.y2() - block.bottom(), 1.0));
    QVERIFY(gridLayout(plan, photos(4)).sheets[0].cutLines.empty());
}

void TestGrid::mixedOrientationFitsMore()
{
    GridSpec spec = postcardSpec();
    spec.mixedOrientation = false;
    QCOMPARE(planGrid(spec).cellsPerSheet(), 2);

    spec.mixedOrientation = true;
    const GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(plan.mixesOrientations());
    QCOMPARE(plan.cellsPerSheet(), 3);
    QCOMPARE(plan.blocks.size(), size_t(2));
    QCOMPARE(plan.blocks[0].columns, 2);
    QCOMPARE(plan.blocks[0].rows, 1);
    QCOMPARE(plan.blocks[0].firstCell, 0);
    QCOMPARE(plan.blocks[1].columns, 1);
    QCOMPARE(plan.blocks[1].rows, 1);
    QCOMPARE(plan.blocks[1].firstCell, 2);
    QVERIFY(nearMm(plan.blocks[1].cellSize.width(), 150.0));
    QCOMPARE(plan.columns, 2);
    QCOMPARE(plan.rows, 1);
    QVERIFY(nearMm(plan.cellSize.width(), 100.0));
    // Both blocks, 250 mm tall, centred inside the margins, and on each other.
    QVERIFY(nearMm(plan.cells[0], 5, 23.5, 100, 150));
    QVERIFY(nearMm(plan.cells[1], 105, 23.5, 100, 150));
    QVERIFY(nearMm(plan.cells[2], 30, 173.5, 150, 100));

    // Landscape fits three too, the cell across beside two upright; portrait wins.
    spec.orientation = OrientationMode::Auto;
    QCOMPARE(planGrid(spec).orientation, Orientation::Portrait);
    spec.orientation = OrientationMode::Landscape;
    const GridPlan across = planGrid(spec);
    QCOMPARE(across.cellsPerSheet(), 3);
    QCOMPARE(across.blocks.size(), size_t(2));
    QCOMPARE(across.blocks[0].columns, 1);
    QCOMPARE(across.blocks[0].rows, 1);
    QCOMPARE(across.blocks[1].columns, 1);
    QCOMPARE(across.blocks[1].rows, 2);
    QVERIFY(qAbs(across.cells[0].right() - across.cells[1].left()) < kTolerance);
}

void TestGrid::mixedOrientationSideBySide()
{
    // On A3 with 5 mm margins (287 x 410 mm inside them) 10 x 15 cm cells fit four either
    // way, but an upright column of two beside a column of four across fits six.
    GridSpec spec = postcardSpec();
    spec.paperSize = findPaperFormat(u"A3")->sizePt();
    const GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.cellsPerSheet(), 6);
    QCOMPARE(plan.blocks.size(), size_t(2));
    QCOMPARE(plan.blocks[0].columns, 1);
    QCOMPARE(plan.blocks[0].rows, 2);
    QCOMPARE(plan.blocks[1].columns, 1);
    QCOMPARE(plan.blocks[1].rows, 4);
    QCOMPARE(plan.blocks[1].firstCell, 2);
    // 250 x 400 mm in all, centred; the upright column is centred beside the other.
    QVERIFY(nearMm(plan.cells[0], 23.5, 60, 100, 150));
    QVERIFY(nearMm(plan.cells[1], 23.5, 210, 100, 150));
    QVERIFY(nearMm(plan.cells[2], 123.5, 10, 150, 100));
    QVERIFY(nearMm(plan.cells[5], 123.5, 310, 150, 100));

    spec.mixedOrientation = false;
    QCOMPARE(planGrid(spec).cellsPerSheet(), 4);
}

void TestGrid::mixedOrientationOnlyWhenItFitsMore()
{
    // 9 x 13 cm cells fill A4 two by two; two blocks would fit three.
    GridSpec spec = sizeSpec(90.0, 130.0);
    spec.mixedOrientation = true;
    GridPlan plan = planGrid(spec);
    QCOMPARE(plan.cellsPerSheet(), 4);
    QCOMPARE(plan.blocks.size(), size_t(1));
    QVERIFY(!plan.mixesOrientations());

    // It needs cells of a given size that may turn, and not square.
    spec = postcardSpec();
    spec.autoRotate = false;
    QCOMPARE(planGrid(spec).blocks.size(), size_t(1));
    spec = postcardSpec();
    spec.cellSize = QSizeF(mmToPt(100.0), mmToPt(100.0));
    QCOMPARE(planGrid(spec).blocks.size(), size_t(1));
    spec = countSpec(2, 2);
    spec.mixedOrientation = true;
    plan = planGrid(spec);
    QCOMPARE(plan.blocks.size(), size_t(1));
    QCOMPARE(plan.cellsPerSheet(), 4);
}

void TestGrid::mixedLayoutTurnsPhotosToTheirCells()
{
    const GridPlan plan = planGrid(postcardSpec());
    const Layout layout = gridLayout(plan, photos(4));
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    const auto &placements = layout.sheets[0].placements;
    QCOMPARE(placements.size(), size_t(3));
    for (int i = 0; i < 3; ++i) {
        QCOMPARE(placements[static_cast<size_t>(i)].image, i);
        QCOMPARE(placements[static_cast<size_t>(i)].trim, plan.cells[static_cast<size_t>(i)]);
        QCOMPARE(placements[static_cast<size_t>(i)].source, QRectF(0, 0, 1, 1));
    }
    // The landscape photos turn into the upright cells and stay as they are across.
    QCOMPARE(placements[0].quarterTurns, 1);
    QCOMPARE(placements[1].quarterTurns, 1);
    QCOMPARE(placements[2].quarterTurns, 0);
    QCOMPARE(layout.sheets[1].placements.size(), size_t(1));
    QCOMPARE(layout.sheets[1].placements[0].image, 3);

    QCOMPARE(copiesPerImage(plan, kFillSheet), 3);
    QCOMPARE(gridLayout(plan, photos(2), {}, kFillSheet).sheetCount(), 2);
}

void TestGrid::mixedOrientationBleedsBetweenTheBlocks()
{
    // With a 3 mm bleed and no gap, the blocks lie 6 mm apart, so every photo bleeds
    // there; neighbours in a block still share a cut. 2 mm margins leave 200 mm across.
    GridSpec spec = postcardSpec();
    const double margin = mmToPt(2.0);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.bleed = mmToPt(3.0);
    const GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.cellsPerSheet(), 3);
    QVERIFY(nearMm(plan.cells[2].top() - plan.cells[0].bottom(), 6.0));

    const Layout layout = gridLayout(plan, photos(3));
    const auto &placements = layout.sheets[0].placements;
    QCOMPARE(placements.size(), size_t(3));
    QVERIFY(nearMm(placements[0].bleed, 3, 3, 0, 3));
    QVERIFY(nearMm(placements[1].bleed, 0, 3, 3, 3));
    QVERIFY(nearMm(placements[2].bleed, 3, 3, 3, 3));
    for (size_t i = 0; i < placements.size(); ++i) {
        for (size_t j = i + 1; j < placements.size(); ++j) {
            const QRectF overlap = placements[i].drawn().intersected(placements[j].drawn());
            QVERIFY(overlap.width() * overlap.height() < kTolerance);
        }
    }

    // A gap of its own between rows parts them as well.
    spec.bleed = 0.0;
    spec.rowGap = mmToPt(4.0);
    spec.margins = QMarginsF(mmToPt(5.0), mmToPt(5.0), mmToPt(5.0), mmToPt(5.0));
    const GridPlan apart = planGrid(spec);
    QCOMPARE(apart.cellsPerSheet(), 3);
    QVERIFY(nearMm(apart.cells[2].top() - apart.cells[0].bottom(), 4.0));
}

void TestGrid::mixedMarksStayOnTheirSide()
{
    const GridPlan plan = planGrid(postcardSpec());
    MarkOptions marks;
    marks.registrationMarks = true;
    marks.cutLines = true;
    std::vector<GridImage> images = photos(4);
    images[3].size = QSizeF(200, 300);
    const Layout layout = gridLayout(plan, images, marks);
    const Sheet &sheet = layout.sheets[0];
    // The cut between the blocks comes first. The upper block fills the width, so it
    // has marks above it only, one for each cut down; the lower block, 25 mm from the
    // margins, has its two cuts down below it and its bottom on both sides. Its top on
    // the sides would run along the upper block.
    QCOMPARE(sheet.cropMarks.size(), size_t(7));
    const QRectF area = printableArea(plan.sheetSize, plan.margins);
    int above = 0, below = 0, beside = 0;
    for (const QLineF &mark : sheet.cropMarks) {
        QVERIFY(area.contains(mark.p1()) && area.contains(mark.p2()));
        for (const QRectF &cell : plan.cells)
            QVERIFY(!comesNear(mark, cell, kCropMarkOffset));
        if (mark.x1() != mark.x2()) {
            QVERIFY(qAbs(mark.y1() - plan.cells[2].bottom()) < kTolerance);
            ++beside;
        } else if (mark.y2() <= plan.cells[0].top()) {
            ++above;
        } else {
            QVERIFY(mark.y1() >= plan.cells[2].bottom());
            ++below;
        }
    }
    QCOMPARE(above, 3);
    QCOMPARE(below, 2);
    QCOMPARE(beside, 2);

    // Cut lines go across each block: three down and two along the upper one, two of
    // each on the lower one.
    QCOMPARE(sheet.cutLines.size(), size_t(9));
    // Registration marks fit above and below the two blocks only.
    QCOMPARE(sheet.registrationMarks.size(), size_t(2));

    // On the second sheet the lower block is empty, so the one photo, upright in the
    // first cell, has marks below it.
    QCOMPARE(layout.sheets[1].placements[0].trim, plan.cells[0]);
    QCOMPARE(layout.sheets[1].cropMarks.size(), size_t(6));
}

void TestGrid::mixedPhotosTakeCellsOfTheirWay()
{
    // Upright, across, upright in two upright cells and one across: the photo across
    // trades places with the second upright one, so none turns.
    const GridPlan plan = planGrid(postcardSpec());
    std::vector<GridImage> images = photos(4);
    images[0].size = QSizeF(200, 300);
    images[2].size = QSizeF(200, 300);
    const Layout layout = gridLayout(plan, images);
    QCOMPARE(layout.sheetCount(), 2);
    const auto &placements = layout.sheets[0].placements;
    QCOMPARE(placements.size(), size_t(3));
    const int expected[] = {0, 2, 1};
    for (size_t i = 0; i < placements.size(); ++i) {
        QCOMPARE(placements[i].image, expected[i]);
        QCOMPARE(placements[i].trim, plan.cells[i]);
        QCOMPARE(placements[i].quarterTurns, 0);
    }

    // The last photo, across and alone on its sheet, takes the cell across; the upright
    // block stays empty and gets no marks.
    const Sheet &last = layout.sheets[1];
    QCOMPARE(last.placements.size(), size_t(1));
    QCOMPARE(last.placements[0].image, 3);
    QCOMPARE(last.placements[0].trim, plan.cells[2]);
    QCOMPARE(last.placements[0].quarterTurns, 0);
    QCOMPARE(last.cropMarks.size(), size_t(8));
    for (const QLineF &mark : last.cropMarks)
        QVERIFY(!comesNear(mark, plan.cells[2], kCropMarkOffset));

    // A turn of its own counts: turned a quarter, the first photo lies across and goes
    // to the cell across, and the third, upright, takes its place.
    images[0].adjust.quarterTurns = 1;
    const Layout turnedFirst = gridLayout(plan, images);
    const auto &turned = turnedFirst.sheets[0].placements;
    QCOMPARE(turned[0].image, 2);
    QCOMPARE(turned[1].image, 1);
    QCOMPARE(turned[2].image, 0);
    // Two photos across for one cell across: the second turns, as it would anyway.
    QCOMPARE(turned[1].quarterTurns, 1);
    QCOMPARE(turned[2].quarterTurns, 1);

    // A grid of one block keeps the order whichever way the photos lie.
    GridSpec plain = postcardSpec();
    plain.mixedOrientation = false;
    const Layout kept = gridLayout(planGrid(plain), images);
    QCOMPARE(kept.sheets[0].placements[0].image, 0);
    QCOMPARE(kept.sheets[0].placements[1].image, 1);
    QCOMPARE(kept.sheets[0].placements[1].quarterTurns, 1);
}

// Business cards on A4: 2 x 5 cells of 85 x 55 mm, the front's picture first and the
// back's last.
GridPlan cardPlan()
{
    return planGrid(sizeSpec(85.0, 55.0));
}

BackSettings backsOf(BackImages images, DuplexFlip flip = DuplexFlip::LongEdge)
{
    BackSettings backs;
    backs.images = images;
    backs.flip = flip;
    return backs;
}

void TestGrid::backsFollowTheirFronts()
{
    const GridPlan plan = cardPlan();
    const Layout layout = gridLayout(plan, photos(2), {}, kFillSheet, backsOf(BackImages::Last));
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.duplex, std::optional<DuplexFlip>(DuplexFlip::LongEdge));
    QCOMPARE(layout.sheetCount(), 2);
    const Sheet &front = layout.sheets[0];
    const Sheet &back = layout.sheets[1];
    QVERIFY(!front.back);
    QVERIFY(back.back);
    QCOMPARE(back.size, front.size);
    QCOMPARE(front.placements.size(), size_t(10));
    QCOMPARE(back.placements.size(), size_t(10));
    for (size_t i = 0; i < 10; ++i) {
        QCOMPARE(front.placements[i].image, 0);
        QCOMPARE(back.placements[i].image, 1);
        // Upright A4 turns over sideways: each back lies behind its front, upright.
        QCOMPARE(back.placements[i].trim,
                 behind(front.placements[i].trim, plan.sheetSize, DuplexFlip::LongEdge));
        QCOMPARE(back.placements[i].quarterTurns, 0);
    }
    // The grid is centred, so the backs fill the same cells, the first behind the second.
    QCOMPARE(back.placements[0].trim, plan.cells[1]);
    QCOMPARE(back.cropMarks.size(), front.cropMarks.size());

    // Two fronts of one back: a sheet and a back of each.
    const Layout two = gridLayout(plan, photos(3), {}, kFillSheet, backsOf(BackImages::Last));
    QCOMPARE(two.sheetCount(), 4);
    QCOMPARE(two.sheets[2].placements[0].image, 1);
    QCOMPARE(two.sheets[3].placements[0].image, 2);
    QVERIFY(two.sheets[3].back);

    // One side: no backs, no duplex.
    const Layout single = gridLayout(plan, photos(2), {}, kFillSheet);
    QCOMPARE(single.sheetCount(), 2);
    QVERIFY(!single.duplex);
    QVERIFY(!single.sheets[1].back);
    QCOMPARE(single.sheets[1].placements[0].image, 1);

    // The last image alone is the back of nothing.
    QCOMPARE(gridLayout(plan, photos(1), {}, 1, backsOf(BackImages::Last)).error,
             QStringLiteral("The last image prints on the backs: add the fronts before it."));
}

void TestGrid::backsOnTheShortEdgeStandOnTheirHeads()
{
    const GridPlan plan = cardPlan();
    const Layout layout = gridLayout(plan, photos(2), {}, kFillSheet,
                                     backsOf(BackImages::Last, DuplexFlip::ShortEdge));
    QCOMPARE(layout.duplex, std::optional<DuplexFlip>(DuplexFlip::ShortEdge));
    const Sheet &front = layout.sheets[0];
    const Sheet &back = layout.sheets[1];
    for (size_t i = 0; i < 10; ++i) {
        QCOMPARE(back.placements[i].trim,
                 behind(front.placements[i].trim, plan.sheetSize, DuplexFlip::ShortEdge));
        QCOMPARE(back.placements[i].quarterTurns, 2);
    }
    // The first card is top left; its back bottom left, in the last row.
    QCOMPARE(back.placements[0].trim, plan.cells[8]);
}

void TestGrid::backsInPairs()
{
    // Front, back, front: the second front has no back, so its back stays blank.
    const GridPlan plan = planGrid(countSpec(2, 2));
    const Layout layout = gridLayout(plan, photos(3), {}, 1, backsOf(BackImages::Pairs));
    QCOMPARE(layout.sheetCount(), 2);
    const Sheet &front = layout.sheets[0];
    QCOMPARE(front.placements.size(), size_t(2));
    QCOMPARE(front.placements[0].image, 0);
    QCOMPARE(front.placements[1].image, 2);
    const Sheet &back = layout.sheets[1];
    QCOMPARE(back.placements.size(), size_t(1));
    QCOMPARE(back.placements[0].image, 1);
    QCOMPARE(back.placements[0].trim, plan.cells[1]);

    // Copies repeat each pair: a sheet of the first card, its back, a sheet of the second.
    const Layout cards = gridLayout(cardPlan(), photos(4), {}, kFillSheet,
                                    backsOf(BackImages::Pairs));
    QCOMPARE(cards.sheetCount(), 4);
    const int expected[] = {0, 1, 2, 3};
    for (size_t sheet = 0; sheet < 4; ++sheet) {
        QCOMPARE(cards.sheets[sheet].placements.size(), size_t(10));
        QCOMPARE(cards.sheets[sheet].placements[0].image, expected[sheet]);
        QCOMPARE(cards.sheets[sheet].back, sheet % 2 == 1);
    }
}

void TestGrid::backsBleedWhereTheFrontsDo()
{
    // One cut between the cells: the front of the top-left cell bleeds left and up, its
    // back, top right, right and up.
    GridSpec spec = countSpec(2, 2);
    spec.bleed = mmToPt(3.0);
    const GridPlan plan = planGrid(spec);
    const Layout layout = gridLayout(plan, photos(8), {}, 1, backsOf(BackImages::Pairs));
    const Placement &front = layout.sheets[0].placements[0];
    const Placement &back = layout.sheets[1].placements[0];
    QVERIFY(nearMm(front.bleed, 3.0, 3.0, 0.0, 0.0));
    QVERIFY(nearMm(back.bleed, 0.0, 3.0, 3.0, 0.0));
    QCOMPARE(back.trim, behind(front.trim, plan.sheetSize, DuplexFlip::LongEdge));

    // A front alone on its sheet bleeds all round, and so does its back.
    const Layout alone = gridLayout(plan, photos(2), {}, 1, backsOf(BackImages::Pairs));
    QVERIFY(nearMm(alone.sheets[1].placements[0].bleed, 3.0, 3.0, 3.0, 3.0));
}

void TestGrid::backsMoveByTheOffset()
{
    const GridPlan plan = cardPlan();
    BackSettings backs = backsOf(BackImages::Last);
    backs.offset = QPointF(mmToPt(0.5), mmToPt(-1.0));
    MarkOptions marks;
    marks.registrationMarks = true;
    marks.cutLines = true;
    const Layout layout = gridLayout(plan, photos(2), marks, kFillSheet, backs);
    const Sheet &front = layout.sheets[0];
    const Sheet &back = layout.sheets[1];
    for (size_t i = 0; i < 10; ++i) {
        QCOMPARE(back.placements[i].trim,
                 behind(front.placements[i].trim, plan.sheetSize, backs.flip)
                     .translated(backs.offset));
    }
    QVERIFY(!back.cropMarks.empty());
    QCOMPARE(back.cropMarks.front(),
             behind(front.cropMarks.front(), plan.sheetSize, backs.flip).translated(backs.offset));
    QCOMPARE(back.registrationMarks.size(), front.registrationMarks.size());
    QVERIFY(!front.cutLines.empty());
    QVERIFY(back.cutLines.empty());
}

void TestGrid::backsOfTurnedFrontsTurnTheOtherWay()
{
    // Upright cards in cells across: each front turns a quarter to the right. Turned over
    // sideways, the back of an upright card turns a quarter to the left, so that its top
    // lies behind the top of the front; turned over top to bottom, to the right too.
    const GridPlan plan = cardPlan();
    std::vector<GridImage> images = photos(2);
    images[0].size = QSizeF(550, 850);
    images[1].size = QSizeF(550, 850);
    const Layout sideways =
        gridLayout(plan, images, {}, kFillSheet, backsOf(BackImages::Last));
    QCOMPARE(sideways.sheets[0].placements[0].quarterTurns, 1);
    QCOMPARE(sideways.sheets[1].placements[0].quarterTurns, 3);
    const Layout topToBottom = gridLayout(plan, images, {}, kFillSheet,
                                          backsOf(BackImages::Last, DuplexFlip::ShortEdge));
    QCOMPARE(topToBottom.sheets[1].placements[0].quarterTurns, 1);

    // Without turning photos to fit, the front stays as it is and so does its back.
    GridSpec spec = sizeSpec(85.0, 55.0);
    spec.autoRotate = false;
    const Layout kept =
        gridLayout(planGrid(spec), images, {}, kFillSheet, backsOf(BackImages::Last));
    QCOMPARE(kept.sheets[0].placements[0].quarterTurns, 0);
    QCOMPARE(kept.sheets[1].placements[0].quarterTurns, 0);
}

void TestGrid::backsTurnToTheirCell()
{
    // A front across with an upright back: the back turns a quarter to fit its cell, and
    // its own turns count first.
    const GridPlan plan = cardPlan();
    std::vector<GridImage> images = photos(2);
    images[1].size = QSizeF(200, 300);
    const Layout layout = gridLayout(plan, images, {}, 1, backsOf(BackImages::Last));
    const Placement &back = layout.sheets[1].placements[0];
    QCOMPARE(back.quarterTurns, 1);
    QCOMPARE(back.trim, behind(plan.cells[0], plan.sheetSize, DuplexFlip::LongEdge));
    // The back fills its cell: turned across, it keeps its whole width there, which is
    // the height of the picture as stored.
    QVERIFY(qAbs(back.source.height() - 1.0) < kTolerance);
    QVERIFY(back.source.width() < 1.0);

    images[1].adjust.quarterTurns = 1;
    QCOMPARE(gridLayout(plan, images, {}, 1, backsOf(BackImages::Last))
                 .sheets[1]
                 .placements[0]
                 .quarterTurns,
             1);
    images[1].adjust.quarterTurns = 2;
    QCOMPARE(gridLayout(plan, images, {}, 1, backsOf(BackImages::Last, DuplexFlip::ShortEdge))
                 .sheets[1]
                 .placements[0]
                 .quarterTurns,
             1);
}

void TestGrid::backsWithoutAPicture()
{
    // A back that cannot be read leaves the backs blank; their marks still print.
    const GridPlan plan = cardPlan();
    std::vector<GridImage> images = photos(2);
    images[1].size = QSizeF();
    const Layout layout = gridLayout(plan, images, {}, kFillSheet, backsOf(BackImages::Last));
    QCOMPARE(layout.sheetCount(), 2);
    QVERIFY(layout.sheets[1].placements.empty());
    QCOMPARE(layout.sheets[1].cropMarks.size(), layout.sheets[0].cropMarks.size());
    QVERIFY(layout.sheets[1].back);

    // A front that cannot be read leaves its cell and the cell behind it empty.
    images = photos(4);
    images[0].size = QSizeF();
    const Layout pairs = gridLayout(planGrid(countSpec(2, 1)), images, {}, 1,
                                    backsOf(BackImages::Pairs));
    QCOMPARE(pairs.sheets[1].placements.size(), size_t(1));
    QCOMPARE(pairs.sheets[1].placements[0].image, 3);
}

void TestGrid::backsInAMixedPlan()
{
    // Two upright postcards and one across: each back lies behind its own front.
    const GridPlan plan = planGrid(postcardSpec());
    QVERIFY(plan.mixesOrientations());
    const Layout layout = gridLayout(plan, photos(4), {}, 1, backsOf(BackImages::Last));
    QCOMPARE(layout.sheetCount(), 2);
    const Sheet &front = layout.sheets[0];
    const Sheet &back = layout.sheets[1];
    QCOMPARE(back.placements.size(), front.placements.size());
    for (size_t i = 0; i < front.placements.size(); ++i) {
        QCOMPARE(back.placements[i].image, 3);
        QCOMPARE(back.placements[i].trim,
                 behind(front.placements[i].trim, plan.sheetSize, DuplexFlip::LongEdge));
        QCOMPARE(back.placements[i].quarterTurns,
                 normalizedTurns(-front.placements[i].quarterTurns));
    }
}

void TestGrid::placedCellsLieWhereGiven()
{
    // Automatic orientation keeps the sheet upright, where the cells were placed.
    for (const OrientationMode mode : {OrientationMode::Portrait, OrientationMode::Auto}) {
        const GridPlan plan = planGrid(placedSpec(mode));
        QVERIFY2(plan.isValid(), qPrintable(plan.error));
        QCOMPARE(plan.orientation, Orientation::Portrait);
        QCOMPARE(plan.columns, 3);
        QCOMPARE(plan.rows, 7);
        QCOMPARE(plan.cellsPerSheet(), 21);
        QCOMPARE(plan.blocks.size(), size_t(1));
        QVERIFY(nearMm(plan.cells[0], 7.21, 15.15, 63.5, 38.1));
        QVERIFY(nearMm(plan.cells[1], 7.21 + 66.04, 15.15, 63.5, 38.1));
        QVERIFY(nearMm(plan.cells[3], 7.21, 15.15 + 38.1, 63.5, 38.1));
        // The last one ends as far from the right and bottom edges as the first starts.
        QVERIFY(nearMm(plan.cells[20], 7.21 + 2 * 66.04, 15.15 + 6 * 38.1, 63.5, 38.1));
        QVERIFY(nearMm(mmToPt(210.0) - plan.cells[20].right(), 7.21));
    }
    // An uneven layout too: nothing is centred.
    GridSpec spec = placedSpec();
    spec.firstCell = QPointF(mmToPt(5.0), mmToPt(20.0));
    const GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(nearMm(plan.cells[0], 5.0, 20.0, 63.5, 38.1));
}

void TestGrid::placedCellsStayInsideTheMargins()
{
    GridSpec spec = placedSpec();
    // 7.21 mm from the left edge is inside margins of 7.21 mm, not of 7.3 mm.
    const double exact = mmToPt(7.21);
    spec.margins = QMarginsF(exact, exact, exact, exact);
    QVERIFY(planGrid(spec).isValid());
    const double wider = mmToPt(7.3);
    spec.margins = QMarginsF(wider, wider, wider, wider);
    GridPlan plan = planGrid(spec);
    QVERIFY(!plan.isValid());
    QVERIFY(plan.error.contains(u"margins"));

    // Moved too far right, or with a row too many.
    spec = placedSpec();
    spec.firstCell.rx() += mmToPt(3.0);
    QVERIFY(!planGrid(spec).isValid());
    spec = placedSpec();
    spec.rows = 8;
    QVERIFY(!planGrid(spec).isValid());
    // Turned, the sheet has no room for them.
    QVERIFY(!planGrid(placedSpec(OrientationMode::Landscape)).isValid());
}

void TestGrid::placedCellsTakeTheirBleedIntoAccount()
{
    GridSpec spec = placedSpec();
    spec.bleed = mmToPt(1.0);
    // Two cuts between the columns hold twice the bleed: 2.54 mm is enough.
    GridPlan plan = planGrid(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    // Not inside margins that leave less than the bleed beside the cells.
    const double margin = mmToPt(6.5);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    plan = planGrid(spec);
    QVERIFY(!plan.isValid());
    QVERIFY(plan.error.contains(u"bleed"));
    // A gap narrower than twice the bleed is no place for two cuts.
    spec = placedSpec();
    spec.bleed = mmToPt(2.0);
    QVERIFY(!planGrid(spec).isValid());
}

void TestGrid::placedCellsNeedAPlaceOnTheSheet()
{
    GridSpec spec = placedSpec();
    spec.firstCell = QPointF(-1.0, mmToPt(15.15));
    QVERIFY(!planGrid(spec).isValid());
    spec.firstCell = QPointF(mmToPt(7.21), std::numeric_limits<double>::quiet_NaN());
    QVERIFY(!planGrid(spec).isValid());
    spec = placedSpec();
    spec.columns = 0;
    QVERIFY(!planGrid(spec).isValid());
    spec = placedSpec();
    spec.cellSize = QSizeF(0.0, mmToPt(38.1));
    QVERIFY(!planGrid(spec).isValid());
    // One column has no gap to hold a bleed.
    spec = placedSpec();
    spec.columns = 1;
    spec.columnGap = mmToPt(1.0);
    spec.bleed = mmToPt(1.0);
    QVERIFY(planGrid(spec).isValid());
}

void TestGrid::placedLayoutFillsTheLabels()
{
    const GridPlan plan = planGrid(placedSpec());
    // Upright photos stay upright in cells lying across: photos turn only when asked to.
    const std::vector<GridImage> images(25, GridImage{QSizeF(200, 300), {}, {}, {}, {}});
    const Layout layout = gridLayout(plan, images, MarkOptions::none());
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(layout.sheets[0].placements.size(), size_t(21));
    QCOMPARE(layout.sheets[1].placements.size(), size_t(4));
    for (size_t i = 0; i < 21; ++i) {
        const Placement &placement = layout.sheets[0].placements[i];
        QCOMPARE(placement.trim, plan.cells[i]);
        QCOMPARE(placement.quarterTurns, 0);
    }
    QVERIFY(layout.sheets[0].cropMarks.empty());
    QVERIFY(layout.sheets[0].cutLines.empty());
}

QTEST_GUILESS_MAIN(TestGrid)
#include "tst_grid.moc"
