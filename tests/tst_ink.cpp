// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/ink.h"
#include "core/units.h"

#include <QTest>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-6;

// A map of `width` × `height` cells of `background` percent, with the cells of `block` at
// `ink` percent.
InkMap mapWith(int width, int height, double background, const QRect &block = {},
               double ink = 400.0)
{
    std::vector<float> cells(size_t(width) * size_t(height), float(background));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (block.contains(x, y))
                cells[size_t(y) * size_t(width) + size_t(x)] = float(ink);
        }
    }
    return InkMap(width, height, cells);
}

// The whole picture in a square trim of `side` millimetres at the top left of the sheet.
Placement wholePicture(double side, int quarterTurns = 0)
{
    return {0, QRectF(0, 0, 1, 1), QRectF(0, 0, mmToPt(side), mmToPt(side)), {}, quarterTurns};
}

} // namespace

class TestInk : public QObject
{
    Q_OBJECT

private slots:
    void mapsNeedAllTheirCells();
    void peakOfSquares();
    void peakWithinARegion();
    void squaresOfAMillimetreOnTheSheet();
    void onlyWhatThePlacementShows();
    void turnedAndStraightenedPlacements();
    void coverageOfEachImage();
    void overTheLimit();
};

void TestInk::mapsNeedAllTheirCells()
{
    QVERIFY(InkMap().isEmpty());
    QVERIFY(InkMap(2, 2, {1.0f, 2.0f, 3.0f}).isEmpty());
    QVERIFY(InkMap(0, 3, {}).isEmpty());
    const InkMap map(3, 2, {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f});
    QCOMPARE(map.width(), 3);
    QCOMPARE(map.height(), 2);
    QCOMPARE(map.at(2, 0), 3.0f);
    QCOMPARE(map.at(0, 1), 4.0f);
    // Copies share the cells.
    const InkMap copy = map;
    QCOMPARE(copy.at(1, 1), 5.0f);
}

void TestInk::peakOfSquares()
{
    const InkMap map = mapWith(10, 10, 100.0, QRect(4, 4, 3, 3));
    const QRect all(0, 0, 10, 10);
    QVERIFY(qAbs(peakCoverage(map, all, 1) - 400.0) < kTolerance);
    QVERIFY(qAbs(peakCoverage(map, all, 3) - 400.0) < kTolerance);
    // A larger square holds the block and paper around it: 9 cells of 400 % and 27 of 100 %.
    QVERIFY(qAbs(peakCoverage(map, all, 6) - (9 * 400.0 + 27 * 100.0) / 36.0) < kTolerance);
    // One heavy cell among light ones hardly counts in a square of 3.
    const InkMap speck = mapWith(10, 10, 100.0, QRect(5, 5, 1, 1));
    QVERIFY(qAbs(peakCoverage(speck, all, 3) - (400.0 + 8 * 100.0) / 9.0) < kTolerance);
    // Squares no smaller than one cell.
    QVERIFY(qAbs(peakCoverage(speck, all, 0) - 400.0) < kTolerance);
    QCOMPARE(peakCoverage(InkMap(), all, 3), 0.0);
}

void TestInk::peakWithinARegion()
{
    const InkMap map = mapWith(10, 10, 100.0, QRect(7, 7, 3, 3));
    QVERIFY(qAbs(peakCoverage(map, QRect(0, 0, 7, 10), 3) - 100.0) < kTolerance);
    QVERIFY(qAbs(peakCoverage(map, QRect(0, 0, 10, 10), 3) - 400.0) < kTolerance);
    // A region beyond the map is cut to it, and one outside it holds nothing.
    QVERIFY(qAbs(peakCoverage(map, QRect(5, 5, 20, 20), 3) - 400.0) < kTolerance);
    QCOMPARE(peakCoverage(map, QRect(20, 20, 5, 5), 3), 0.0);
    // A region narrower than the square: the square is cut to it, 1 cell across and 4 down.
    QVERIFY(qAbs(peakCoverage(map, QRect(8, 4, 1, 6), 4) - (3 * 400.0 + 100.0) / 4.0)
            < kTolerance);
}

void TestInk::squaresOfAMillimetreOnTheSheet()
{
    // 100 cells across 10 mm: a square of 1 mm is 10 cells, so one heavy cell hardly counts
    // while a block of 2 × 2 mm does.
    const InkMap speck = mapWith(100, 100, 100.0, QRect(50, 50, 1, 1));
    QVERIFY(qAbs(placementCoverage(wholePicture(10.0), speck) - (400.0 + 99 * 100.0) / 100.0)
            < 1e-3);
    const InkMap block = mapWith(100, 100, 100.0, QRect(40, 40, 20, 20));
    QVERIFY(qAbs(placementCoverage(wholePicture(10.0), block) - 400.0) < 1e-3);
    // The same speck printed 100 mm wide is a millimetre of ink itself.
    QVERIFY(qAbs(placementCoverage(wholePicture(100.0), speck) - 400.0) < 1e-3);
    // Cells larger than a millimetre count one by one.
    QVERIFY(qAbs(placementCoverage(wholePicture(500.0), speck) - 400.0) < 1e-3);
    // A bleed enlarges the picture on the sheet as well.
    Placement bled = wholePicture(5.0);
    bled.bleed = QMarginsF(mmToPt(2.5), mmToPt(2.5), mmToPt(2.5), mmToPt(2.5));
    QVERIFY(qAbs(placementCoverage(bled, speck) - (400.0 + 99 * 100.0) / 100.0) < 1e-3);
    QCOMPARE(placementCoverage(wholePicture(10.0), InkMap()), 0.0);
}

void TestInk::onlyWhatThePlacementShows()
{
    // The heavy block lies in the right half, which a crop to the left half leaves out.
    const InkMap map = mapWith(100, 100, 120.0, QRect(70, 10, 20, 20));
    Placement left = wholePicture(50.0);
    left.source = QRectF(0.0, 0.0, 0.5, 1.0);
    left.trim = QRectF(0, 0, mmToPt(25.0), mmToPt(50.0));
    QVERIFY(qAbs(placementCoverage(left, map) - 120.0) < 1e-3);
    Placement right = left;
    right.source = QRectF(0.5, 0.0, 0.5, 1.0);
    QVERIFY(qAbs(placementCoverage(right, map) - 400.0) < 1e-3);
}

void TestInk::turnedAndStraightenedPlacements()
{
    // 200 × 100 cells, landscape, turned a quarter onto a portrait trim of 10 × 20 mm: a
    // cell is a tenth of a millimetre either way, so a square of 1 mm is 10 cells.
    const InkMap map = mapWith(200, 100, 100.0, QRect(100, 50, 1, 1));
    Placement turned{0, QRectF(0, 0, 1, 1), QRectF(0, 0, mmToPt(10.0), mmToPt(20.0)), {}, 1};
    QVERIFY(qAbs(placementCoverage(turned, map) - (400.0 + 99 * 100.0) / 100.0) < 1e-3);

    // Straightened, the picture keeps its middle; the block there counts in full.
    const InkMap middle = mapWith(100, 100, 100.0, QRect(45, 45, 10, 10));
    Placement straightened = wholePicture(10.0);
    straightened.straighten = 10.0;
    QVERIFY(qAbs(placementCoverage(straightened, middle) - 400.0) < 1e-3);
    // The left half of the straightened picture comes from the left of the map, a little
    // beyond its middle at most: a block at the right edge stays out.
    const InkMap edge = mapWith(100, 100, 100.0, QRect(80, 45, 10, 10));
    straightened.source = QRectF(0.0, 0.0, 0.5, 1.0);
    straightened.trim = QRectF(0, 0, mmToPt(5.0), mmToPt(10.0));
    QVERIFY(qAbs(placementCoverage(straightened, edge) - 100.0) < 1e-3);
    straightened.source = QRectF(0.5, 0.0, 0.5, 1.0);
    QVERIFY(qAbs(placementCoverage(straightened, edge) - 400.0) < 1e-3);
}

void TestInk::coverageOfEachImage()
{
    const InkMap heavy = mapWith(100, 100, 100.0, QRect(0, 0, 50, 50), 360.0);
    const InkMap light = mapWith(100, 100, 80.0);
    Layout layout;
    Sheet sheet;
    Placement first = wholePicture(100.0);
    Placement cropped = first;
    cropped.source = QRectF(0.5, 0.5, 0.5, 0.5); // the light quarter of the heavy picture
    Placement second = first;
    second.image = 1;
    Placement third = first;
    third.image = 2; // no map
    Placement stray = first;
    stray.image = 7; // beyond the maps
    sheet.placements = {cropped, second, third, stray};
    layout.sheets.push_back(sheet);
    std::vector<double> coverages = imageCoverages(layout, {heavy, light, InkMap()});
    QCOMPARE(coverages.size(), size_t(3));
    QVERIFY(qAbs(coverages[0] - 100.0) < 1e-3);
    QVERIFY(qAbs(coverages[1] - 80.0) < 1e-3);
    QCOMPARE(coverages[2], 0.0);
    // The most of any placement: a second sheet shows all of the heavy picture.
    Sheet more;
    more.placements = {first};
    layout.sheets.push_back(more);
    coverages = imageCoverages(layout, {heavy, light, InkMap()});
    QVERIFY(qAbs(coverages[0] - 360.0) < 1e-3);
    QVERIFY(imageCoverages(Layout(), {heavy}) == std::vector<double>{0.0});
}

void TestInk::overTheLimit()
{
    QVERIFY(!isOverInkLimit(330.0, 330));
    QVERIFY(!isOverInkLimit(330.4, 330)); // shown as 330 %
    QVERIFY(isOverInkLimit(330.6, 330));
    QVERIFY(isOverInkLimit(400.0, 300));
    QVERIFY(!isOverInkLimit(0.0, 0));
    QVERIFY(overInkLimit({400.0, 0.0, 250.0, 331.0, 330.0}, 330) == (std::vector<int>{0, 3}));
    QVERIFY(overInkLimit({}, 330).empty());
}

QTEST_GUILESS_MAIN(TestInk)
#include "tst_ink.moc"
