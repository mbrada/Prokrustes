// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/adjust.h"
#include "core/resolution.h"
#include "core/units.h"

#include <QTest>

#include <cmath>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-6;

// The whole image in a 4 x 2 inch trim with no bleed.
Placement wholeImage(int quarterTurns = 0)
{
    return {0, QRectF(0, 0, 1, 1), QRectF(0, 0, inToPt(4.0), inToPt(2.0)), {}, quarterTurns};
}

} // namespace

class TestResolution : public QObject
{
    Q_OBJECT

private slots:
    void dpiOfAWholeImage();
    void dpiCountsTheShareAndBleed();
    void dpiOfATurnedImage();
    void dpiOfAStraightenedImage();
    void pixelsNeededMatchTheDpi();
    void pixelsNeededByEachImage();
    void drawingRenderSizeHasALimit();
    void resolutionOfEachImage();
    void resolutionOfDrawings();
    void softLimitAndImages();
};

void TestResolution::dpiOfAWholeImage()
{
    QVERIFY(qAbs(placementDpi(wholeImage(), QSizeF(1200, 600)) - 300.0) < kTolerance);
    // The lower of across and down: 1200 px over 4 in, 300 px over 2 in.
    QVERIFY(qAbs(placementDpi(wholeImage(), QSizeF(1200, 300)) - 150.0) < kTolerance);
}

void TestResolution::dpiCountsTheShareAndBleed()
{
    Placement placement = wholeImage();
    placement.source = QRectF(0.25, 0.25, 0.5, 0.5);
    QVERIFY(qAbs(placementDpi(placement, QSizeF(2400, 1200)) - 300.0) < kTolerance);
    // A 1 in bleed all round: 6 x 4 in from the same pixels.
    placement.bleed = QMarginsF(72, 72, 72, 72);
    QVERIFY(qAbs(placementDpi(placement, QSizeF(2400, 1200)) - 150.0) < kTolerance);
}

void TestResolution::dpiOfATurnedImage()
{
    // A 600 x 1200 px portrait image turned onto the 4 x 2 inch landscape trim.
    QVERIFY(qAbs(placementDpi(wholeImage(1), QSizeF(600, 1200)) - 300.0) < kTolerance);
    QVERIFY(qAbs(placementDpi(wholeImage(3), QSizeF(600, 1200)) - 300.0) < kTolerance);
}

// The source is a share of the straightened image, which keeps fewer pixels.
void TestResolution::dpiOfAStraightenedImage()
{
    Placement placement = wholeImage();
    placement.straighten = 10.0;
    const QSizeF image(1200, 600);
    QVERIFY(qAbs(placementDpi(placement, image) - 300.0 * straightenScale(image, 10.0))
            < kTolerance);
    const QSizeF needed = pixelsNeeded(placement, 300.0);
    QVERIFY(needed.width() > 1200.0);
    QVERIFY(qAbs(needed.width() / needed.height() - 2.0) < kTolerance);
    QVERIFY(qAbs(placementDpi(placement, needed) - 300.0) < kTolerance);
}

void TestResolution::pixelsNeededMatchTheDpi()
{
    QSizeF needed = pixelsNeeded(wholeImage(), 300.0);
    QVERIFY(qAbs(needed.width() - 1200.0) < kTolerance);
    QVERIFY(qAbs(needed.height() - 600.0) < kTolerance);

    // Half the image across the trim: the whole needs twice as many pixels.
    Placement placement = wholeImage(1);
    placement.source = QRectF(0, 0, 1, 0.5);
    needed = pixelsNeeded(placement, 300.0);
    QVERIFY(qAbs(needed.width() - 600.0) < kTolerance);
    QVERIFY(qAbs(needed.height() - 2400.0) < kTolerance);
    QVERIFY(qAbs(placementDpi(placement, needed) - 300.0) < kTolerance);
}

void TestResolution::pixelsNeededByEachImage()
{
    // Image 0 whole on a 4 x 2 in trim and half of it on another; image 1 not placed;
    // image 2 beyond the count.
    Layout layout;
    Sheet sheet;
    Placement half = wholeImage();
    half.source = QRectF(0, 0, 0.5, 1);
    Placement beyond = wholeImage();
    beyond.image = 2;
    sheet.placements = {wholeImage(), half, beyond};
    layout.sheets = {sheet};
    const std::vector<QSizeF> needed = imagePixelsNeeded(layout, 2, 300.0);
    QCOMPARE(needed.size(), size_t(2));
    // The half needs the whole twice as wide; its height is what both need.
    QVERIFY(qAbs(needed[0].width() - 2400.0) < kTolerance);
    QVERIFY(qAbs(needed[0].height() - 600.0) < kTolerance);
    QVERIFY(needed[1].isEmpty());
    QVERIFY(imagePixelsNeeded(Layout(), 1, 300.0).front().isEmpty());
}

void TestResolution::drawingRenderSizeHasALimit()
{
    QCOMPARE(drawingRenderSize(QSizeF(100, 50), QSizeF(1000, 100)), QSize(1000, 500));
    QCOMPARE(drawingRenderSize(QSizeF(100, 50), QSizeF(10, 1)), QSize(10, 5));
    QCOMPARE(drawingRenderSize(QSizeF(100.4, 50.2), QSizeF()), QSize(101, 51));
    QCOMPARE(drawingRenderSize(QSizeF(), QSizeF(10, 10)), QSize());
    // A wall: the most pixels there may be, in its shape.
    const QSize wall = drawingRenderSize(QSizeF(200, 100), QSizeF(200000, 100000));
    QVERIFY(double(wall.width()) * wall.height() <= kMaxDrawingPixels);
    QVERIFY(double(wall.width()) * wall.height() > 0.99 * kMaxDrawingPixels);
    QCOMPARE(wall.width() / 2, wall.height());
}

void TestResolution::resolutionOfEachImage()
{
    // Image 0 on two sheets, at 300 dpi and, with half the pixels, at 150 dpi; image 1 at
    // 100 dpi; image 2 not placed; image 3 placed but of unknown size.
    Layout layout;
    Sheet first;
    first.placements = {wholeImage()};
    Placement other = wholeImage();
    other.image = 1;
    first.placements.push_back(other);
    Sheet second;
    Placement half = wholeImage();
    half.source = QRectF(0, 0, 0.5, 0.5);
    second.placements = {half};
    Placement unknown = wholeImage();
    unknown.image = 3;
    Placement beyond = wholeImage();
    beyond.image = 7; // no such image: ignored
    second.placements.push_back(unknown);
    second.placements.push_back(beyond);
    layout.sheets = {first, second};

    const std::vector<double> dpi = imageResolutions(
        layout, {QSizeF(1200, 600), QSizeF(400, 200), QSizeF(4000, 2000), QSizeF()});
    QCOMPARE(dpi.size(), size_t(4));
    QVERIFY(qAbs(dpi[0] - 150.0) < kTolerance);
    QVERIFY(qAbs(dpi[1] - 100.0) < kTolerance);
    QCOMPARE(dpi[2], 0.0);
    QCOMPARE(dpi[3], 0.0);
    QVERIFY(imageResolutions(Layout(), {QSizeF(1200, 600)}) == std::vector<double>{0.0});

    // The same from the images of a layout, where a drawing kept as vectors never prints
    // soft.
    std::vector<GridImage> images(4);
    images[0].size = QSizeF(1200, 600);
    images[1].size = QSizeF(400, 200);
    images[1].vector = true;
    images[1].keepsVectors = true;
    images[2].size = QSizeF(4000, 2000);
    const std::vector<double> fromImages = imageResolutions(layout, images, 300.0);
    QVERIFY(qAbs(fromImages[0] - 150.0) < kTolerance);
    QCOMPARE(fromImages[1], 0.0);
    QCOMPARE(fromImages[2], 0.0);
    QCOMPARE(fromImages[3], 0.0);
}

// A drawing that is rendered prints at the print resolution, however small its natural
// size, and below it only where a poster would take more than kMaxDrawingPixels.
void TestResolution::resolutionOfDrawings()
{
    GridImage drawing;
    drawing.size = QSizeF(60, 30); // CSS pixels, no pixel count
    drawing.vector = true;
    Layout layout;
    Sheet sheet;
    // Whole on the 4 x 2 in trim, and on one twice as large: the larger needs the most.
    Placement larger = wholeImage();
    larger.trim = QRectF(0, 0, inToPt(8.0), inToPt(4.0));
    sheet.placements = {wholeImage(), larger};
    layout.sheets = {sheet};
    QVERIFY(qAbs(imageResolutions(layout, {drawing}, 300.0).front() - 300.0) < kTolerance);
    QVERIFY(qAbs(imageResolutions(layout, {drawing}, 150.0).front() - 150.0) < kTolerance);

    // Kept as vectors, it has no resolution.
    GridImage kept = drawing;
    kept.keepsVectors = true;
    QCOMPARE(imageResolutions(layout, {kept}, 300.0).front(), 0.0);

    // A poster of 160 x 80 in, 8.3 m²: at most 256 megapixels, about 145 dpi.
    Placement poster = wholeImage();
    poster.trim = QRectF(0, 0, inToPt(160.0), inToPt(80.0));
    sheet.placements = {poster};
    layout.sheets = {sheet};
    const double dpi = imageResolutions(layout, {drawing}, 300.0).front();
    QVERIFY2(qAbs(dpi - std::sqrt(kMaxDrawingPixels / (160.0 * 80.0))) < 0.01,
             qPrintable(QString::number(dpi)));
    QVERIFY(isSoft(dpi, softResolutionLimit(kDefaultMinimumDpi, 300)));
    QCOMPARE(imageResolutions(layout, {kept}, 300.0).front(), 0.0);
    // A photo is never rendered: its pixels are what it has.
    GridImage photo = drawing;
    photo.vector = false;
    QVERIFY(qAbs(imageResolutions(layout, {photo}, 300.0).front() - 60.0 / 160.0) < kTolerance);
}

void TestResolution::softLimitAndImages()
{
    // A print resolution below the minimum is the limit: the user chose it.
    QCOMPARE(softResolutionLimit(150, 300), 150);
    QCOMPARE(softResolutionLimit(150, 100), 100);

    // Compared as whole dpi, as the summary shows them: 149.6 shows as 150.
    QVERIFY(isSoft(149.4, 150));
    QVERIFY(!isSoft(149.6, 150));
    QVERIFY(!isSoft(150.0, 150));
    QVERIFY(!isSoft(0.0, 150)); // not placed

    QCOMPARE(lowestResolution({300.0, 0.0, 150.0, 220.0}), 150.0);
    QCOMPARE(lowestResolution({0.0, 0.0}), 0.0);
    QCOMPARE(lowestResolution({}), 0.0);

    QVERIFY(softImages({300.0, 0.0, 92.0, 149.0, 150.0}, 150) == (std::vector<int>{2, 3}));
    QVERIFY(softImages({}, 150).empty());
}

QTEST_GUILESS_MAIN(TestResolution)
#include "tst_resolution.moc"
