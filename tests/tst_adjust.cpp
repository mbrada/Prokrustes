// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/adjust.h"
#include "core/fit.h"

#include <QTest>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-9;

bool same(const QRectF &a, const QRectF &b)
{
    return qAbs(a.x() - b.x()) < kTolerance && qAbs(a.y() - b.y()) < kTolerance
           && qAbs(a.width() - b.width()) < kTolerance
           && qAbs(a.height() - b.height()) < kTolerance;
}

QString describe(const QRectF &r)
{
    return QStringLiteral("(%1, %2, %3 x %4)").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
}

} // namespace

class TestAdjust : public QObject
{
    Q_OBJECT

private slots:
    void normalisesTurns();
    void sizeAfterAdjustment();
    void tonesChangeTheLevels();
    void saturationMixesTheChannels();
    void straighteningKeepsTheShape();
    void straightenedPictureStaysInside();
    void sizeAfterStraightening();
    void rotationSplitsIntoTurnsAndStraightening();
    void mirrorsThePictureAsShown_data();
    void mirrorsThePictureAsShown();
    void mirroringTurnsTheStraighteningRound();
    void mirrorKeysReadBack();
    void storedShareUndoesTurns_data();
    void storedShareUndoesTurns();
    void storedShareUndoesCrop();
    void turningKeepsTheSamePicture();
    void parsesCropPercent_data();
    void parsesCropPercent();
    void uncroppedAreaReachesPastTheCrop();
    void bleedUsesPictureBeyondTheCrop();
    void bleedEnlargesWhenThePictureEnds();
    void dragsFreeEdges();
    void dragsCornerKeepingShape();
    void dragsEdgeKeepingShape();
    void movesCropInsideBounds();
    void alignsRectInBox();
    void fitsRectInBox();
    void fillShareCutsOverflowEvenly();
};

void TestAdjust::tonesChangeTheLevels()
{
    for (const double level : {0.0, 0.25, 0.5, 1.0})
        QVERIFY(qAbs(toneLevel(level, {}) - level) < kTolerance);

    // Brightness moves a level towards white or black by its share.
    QCOMPARE(toneLevel(0.3, {100, 0, 1.0}), 1.0);
    QCOMPARE(toneLevel(0.7, {-100, 0, 1.0}), 0.0);
    QVERIFY(qAbs(toneLevel(0.5, {50, 0, 1.0}) - 0.75) < kTolerance);
    QVERIFY(qAbs(toneLevel(0.5, {-50, 0, 1.0}) - 0.25) < kTolerance);

    // Contrast spreads the levels from the middle grey, which stays, or draws them in.
    QVERIFY(qAbs(toneLevel(0.5, {0, 60, 1.0}) - 0.5) < kTolerance);
    QVERIFY(toneLevel(0.6, {0, 50, 1.0}) > 0.7);
    QVERIFY(toneLevel(0.4, {0, 50, 1.0}) < 0.3);
    QVERIFY(qAbs(toneLevel(0.9, {0, -100, 1.0}) - 0.5) < kTolerance);
    QCOMPARE(toneLevel(0.51, {0, 100, 1.0}), 1.0);
    QCOMPARE(toneLevel(0.49, {0, 100, 1.0}), 0.0);

    // Gamma bends the middle tones and keeps black and white.
    QVERIFY(qAbs(toneLevel(0.25, {0, 0, 2.0}) - 0.5) < kTolerance);
    QVERIFY(qAbs(toneLevel(0.25, {0, 0, 0.5}) - 0.0625) < kTolerance);
    QCOMPARE(toneLevel(0.0, {0, 0, 2.0}), 0.0);
    QCOMPARE(toneLevel(1.0, {0, 0, 0.5}), 1.0);

    // Values beyond the ranges count as their ends.
    QCOMPARE(toneLevel(0.25, {0, 0, 100.0}), toneLevel(0.25, {0, 0, kMaxGamma}));
    QCOMPARE(toneLevel(0.25, {300, 0, 1.0}), 1.0);
    QVERIFY(ImageTones{}.isNeutral());
    QVERIFY(!ImageTones({0, 0, 1.1}).isNeutral());
}

void TestAdjust::saturationMixesTheChannels()
{
    const auto apply = [](int saturation, const std::array<double, 3> &colour) {
        const ColourMix mix = saturationMix(saturation);
        std::array<double, 3> result{};
        for (size_t row = 0; row < 3; ++row) {
            for (size_t column = 0; column < 3; ++column)
                result[row] += mix[row][column] * colour[column];
        }
        return result;
    };

    // Greys stay at any saturation: every row adds up to 1.
    for (const int saturation : {-100, -40, 0, 30, 100}) {
        for (const auto &row : saturationMix(saturation))
            QVERIFY(qAbs(row[0] + row[1] + row[2] - 1.0) < kTolerance);
    }
    // No saturation changes nothing.
    const ColourMix none = saturationMix(0);
    for (size_t row = 0; row < 3; ++row) {
        for (size_t column = 0; column < 3; ++column)
            QCOMPARE(none[row][column], row == column ? 1.0 : 0.0);
    }

    // -100 leaves the grey of a colour: pure red is 21 % grey (Rec. 709).
    for (const double channel : apply(-100, {1.0, 0.0, 0.0}))
        QVERIFY(qAbs(channel - 0.2126) < kTolerance);
    // 100 doubles the distance from the grey, -50 halves it.
    const std::array<double, 3> muted{0.6, 0.5, 0.4};
    const double grey = 0.2126 * 0.6 + 0.7152 * 0.5 + 0.0722 * 0.4;
    const std::array<double, 3> stronger = apply(100, muted);
    const std::array<double, 3> faded = apply(-50, muted);
    for (size_t i = 0; i < 3; ++i) {
        QVERIFY(qAbs(stronger[i] - (grey + 2.0 * (muted[i] - grey))) < kTolerance);
        QVERIFY(qAbs(faded[i] - (grey + 0.5 * (muted[i] - grey))) < kTolerance);
    }

    // Values beyond the range count as its ends.
    QVERIFY(saturationMix(250) == saturationMix(100));
    QVERIFY(saturationMix(-250) == saturationMix(-100));
    QVERIFY(!ImageTones({0, 0, 1.0, 10}).isNeutral());
    QVERIFY(!ImageTones({0, 0, 1.0, 10}).changesLevels());
    QVERIFY(ImageTones({0, 0, 1.1, 10}).changesLevels());
}

void TestAdjust::straighteningKeepsTheShape()
{
    QCOMPARE(straightenScale(QSizeF(300, 200), 0.0), 1.0);
    for (const double degrees : {-30.0, -1.5, 0.1, 10.0, 45.0}) {
        const QSizeF size = straightenedSize(QSizeF(300, 200), degrees);
        QVERIFY(qAbs(size.width() / size.height() - 1.5) < kTolerance);
        QVERIFY(size.width() < 300.0);
    }
    // A square at 45 degrees: a diamond with the square of half its area inside, a hair less.
    QVERIFY(qAbs(straightenScale(QSizeF(100, 100), 45.0) - 0.995 / std::sqrt(2.0)) < kTolerance);
    QCOMPARE(straightenScale(QSizeF(300, 200), 7.0), straightenScale(QSizeF(300, 200), -7.0));
}

// The straightened rectangle, turned back by the angle, stays just inside the image.
void TestAdjust::straightenedPictureStaysInside()
{
    const QSizeF image(300, 200);
    for (const double degrees : {-30.0, -1.5, 0.1, 10.0, 45.0}) {
        const QSizeF size = straightenedSize(image, degrees);
        const double angle = degrees * std::numbers::pi / 180.0;
        double reach = 0.0; // how far the corners go, 1 at the image's edge
        for (const int sx : {-1, 1}) {
            for (const int sy : {-1, 1}) {
                const double x = sx * size.width() / 2.0;
                const double y = sy * size.height() / 2.0;
                const double ix = x * std::cos(angle) + y * std::sin(angle);
                const double iy = -x * std::sin(angle) + y * std::cos(angle);
                reach = std::max({reach, std::abs(ix) / (image.width() / 2.0),
                                  std::abs(iy) / (image.height() / 2.0)});
            }
        }
        QVERIFY2(reach < 1.0 && reach > 0.99, qPrintable(QString::number(reach)));
    }
}

void TestAdjust::sizeAfterStraightening()
{
    ImageAdjust adjust;
    adjust.quarterTurns = 1;
    adjust.crop = QRectF(0.0, 0.0, 0.5, 1.0);
    adjust.straighten = 10.0;
    const double k = straightenScale(QSizeF(300, 200), 10.0);
    const QSizeF size = adjustedSize(QSizeF(300, 200), adjust);
    QVERIFY(qAbs(size.width() - 100.0 * k) < kTolerance);
    QVERIFY(qAbs(size.height() - 300.0 * k) < kTolerance);
}

void TestAdjust::rotationSplitsIntoTurnsAndStraightening()
{
    ImageAdjust adjust;
    adjust.crop = QRectF(0.0, 0.0, 0.5, 1.0); // the left half
    const ImageAdjust rotated = rotatedTo(adjust, 92.5);
    QCOMPARE(rotated.quarterTurns, 1);
    QCOMPARE(rotated.straighten, 2.5);
    // Turned clockwise, the left half is the top half.
    QVERIFY2(same(rotated.crop, QRectF(0.0, 0.0, 1.0, 0.5)), qPrintable(describe(rotated.crop)));
    QCOMPARE(rotationDegrees(rotated), 92.5);

    const ImageAdjust back = rotatedTo(rotated, -3.0);
    QCOMPARE(back.quarterTurns, 0);
    QCOMPARE(back.straighten, -3.0);
    QVERIFY(same(back.crop, adjust.crop));

    QCOMPARE(rotatedTo({}, 270.0).quarterTurns, 3);
    QCOMPARE(rotatedTo({}, 270.0).straighten, 0.0);
    QCOMPARE(rotationDegrees(rotatedTo({}, 270.0)), -90.0);
    QCOMPARE(rotationDegrees(rotatedTo({}, 180.0)), 180.0);
    QCOMPARE(rotatedTo({}, -136.0).quarterTurns, 2);
    QCOMPARE(rotatedTo({}, -136.0).straighten, 44.0);

    // Quarter turns keep the straightening and the tones.
    ImageAdjust edited;
    edited.straighten = 4.0;
    edited.tones.brightness = 20;
    const ImageAdjust turnedOnce = turned(edited, 1);
    QCOMPARE(turnedOnce.straighten, 4.0);
    QCOMPARE(turnedOnce.tones, edited.tones);
}

void TestAdjust::mirrorsThePictureAsShown_data()
{
    QTest::addColumn<int>("turns");
    for (int turns = 0; turns < 4; ++turns)
        QTest::addRow("%d", turns) << turns;
}

// Whatever its turns, the picture is mirrored as it shows: the part of it seen at the left
// comes to the right, and the crop stays on the same part.
void TestAdjust::mirrorsThePictureAsShown()
{
    QFETCH(int, turns);
    ImageAdjust adjust = turned({}, turns);
    adjust.crop = QRectF(0.1, 0.2, 0.3, 0.5);
    const QRectF share(0.0, 0.0, 0.25, 0.4); // the top left of what shows
    const QRectF stored = storedShare(share, adjust);

    const ImageAdjust across = mirrored(adjust, Qt::Horizontal);
    QVERIFY(same(across.crop, QRectF(0.6, 0.2, 0.3, 0.5)));
    QCOMPARE(across.quarterTurns, turns);
    QVERIFY(same(storedShare(QRectF(0.75, 0.0, 0.25, 0.4), across), stored));
    const ImageAdjust down = mirrored(adjust, Qt::Vertical);
    QVERIFY(same(down.crop, QRectF(0.1, 0.3, 0.3, 0.5)));
    QVERIFY(same(storedShare(QRectF(0.0, 0.6, 0.25, 0.4), down), stored));

    // On its side, the picture's own top and bottom lie at the left and right.
    QCOMPARE(across.mirror, (Mirror{turns % 2 == 0, turns % 2 != 0}));
    QCOMPARE(down.mirror, (Mirror{turns % 2 != 0, turns % 2 == 0}));

    const ImageAdjust again = mirrored(across, Qt::Horizontal);
    QVERIFY(again.mirror.isNone());
    QVERIFY(same(again.crop, adjust.crop));

    // Both ways is half a turn.
    const ImageAdjust both = mirrored(across, Qt::Vertical);
    const ImageAdjust half = turned(adjust, 2);
    QCOMPARE(both.mirror, (Mirror{true, true}));
    QVERIFY(same(both.crop, half.crop));
    QVERIFY(same(storedShare(share, both), storedShare(share, half)));
}

void TestAdjust::mirroringTurnsTheStraighteningRound()
{
    // Leaning 10 degrees clockwise, the mirrored picture leans anticlockwise.
    const ImageAdjust leaning = rotatedTo({}, 100.0);
    const ImageAdjust across = mirrored(leaning, Qt::Horizontal);
    QCOMPARE(across.straighten, 10.0);
    QCOMPARE(rotationDegrees(across), 80.0);
    QCOMPARE(rotationDegrees(mirrored(across, Qt::Vertical)), 100.0);

    // Rotating a mirrored picture still means clockwise as shown.
    const ImageAdjust rotated = rotatedTo(across, -3.0);
    QCOMPARE(rotated.quarterTurns, 0);
    QCOMPARE(rotated.straighten, 3.0);
    QCOMPARE(rotated.mirror, across.mirror);
    QCOMPARE(rotationDegrees(rotated), -3.0);
    QCOMPARE(turned(across, 1).mirror, across.mirror);
}

void TestAdjust::mirrorKeysReadBack()
{
    QCOMPARE(mirrorKeys(), QStringList({QStringLiteral("horizontal"), QStringLiteral("vertical"),
                                        QStringLiteral("both")}));
    for (const QString &key : mirrorKeys()) {
        const std::optional<Mirror> mirror = mirrorFromKey(key);
        QVERIFY(mirror);
        QCOMPARE(mirrorKey(*mirror), key);
    }
    QCOMPARE(mirrorKey({}), QString());
    QVERIFY(!mirrorFromKey(QString()));
    QVERIFY(!mirrorFromKey(u"sideways"));
}

void TestAdjust::normalisesTurns()
{
    QCOMPARE(normalizedTurns(0), 0);
    QCOMPARE(normalizedTurns(5), 1);
    QCOMPARE(normalizedTurns(-1), 3);
    QCOMPARE(normalizedTurns(-6), 2);
}

void TestAdjust::sizeAfterAdjustment()
{
    QCOMPARE(turnedSize(QSizeF(300, 200), 1), QSizeF(200, 300));
    QCOMPARE(turnedSize(QSizeF(300, 200), 2), QSizeF(300, 200));

    ImageAdjust adjust;
    adjust.quarterTurns = 1;
    adjust.crop = QRectF(0.0, 0.25, 0.5, 0.5);
    // Turned: 200 x 300; half of each.
    QCOMPARE(adjustedSize(QSizeF(300, 200), adjust), QSizeF(100, 150));
}

void TestAdjust::storedShareUndoesTurns_data()
{
    QTest::addColumn<int>("turns");
    QTest::addColumn<QRectF>("stored");

    // The top-left quarter of the turned image, traced back to the image as stored.
    // One turn clockwise puts the stored left edge on top, so the turned top-left
    // corner was the stored bottom-left corner.
    QTest::newRow("none") << 0 << QRectF(0.0, 0.0, 0.5, 0.5);
    QTest::newRow("clockwise") << 1 << QRectF(0.0, 0.5, 0.5, 0.5);
    QTest::newRow("half") << 2 << QRectF(0.5, 0.5, 0.5, 0.5);
    QTest::newRow("anticlockwise") << 3 << QRectF(0.5, 0.0, 0.5, 0.5);
}

void TestAdjust::storedShareUndoesTurns()
{
    QFETCH(int, turns);
    QFETCH(QRectF, stored);

    ImageAdjust adjust;
    adjust.quarterTurns = turns;
    const QRectF result = storedShare(QRectF(0.0, 0.0, 0.5, 0.5), adjust);
    QVERIFY2(same(result, stored), qPrintable(describe(result)));

    // A strip along the turned top edge has the turned shape in the stored image.
    const QRectF strip = storedShare(QRectF(0.0, 0.0, 1.0, 0.1), adjust);
    const QSizeF expected = turns % 2 ? QSizeF(0.1, 1.0) : QSizeF(1.0, 0.1);
    QVERIFY(qAbs(strip.width() - expected.width()) < kTolerance);
    QVERIFY(qAbs(strip.height() - expected.height()) < kTolerance);
}

void TestAdjust::storedShareUndoesCrop()
{
    ImageAdjust adjust;
    adjust.crop = QRectF(0.2, 0.1, 0.5, 0.8);
    QVERIFY(same(storedShare(QRectF(0, 0, 1, 1), adjust), adjust.crop));
    // The right half of the crop.
    QVERIFY(same(storedShare(QRectF(0.5, 0, 0.5, 1), adjust), QRectF(0.45, 0.1, 0.25, 0.8)));
}

void TestAdjust::turningKeepsTheSamePicture()
{
    ImageAdjust adjust;
    adjust.crop = QRectF(0.1, 0.2, 0.3, 0.6);
    const QRectF picture = storedShare(QRectF(0, 0, 1, 1), adjust);
    for (int turns : {1, 2, 3, -1, 5}) {
        const ImageAdjust t = turned(adjust, turns);
        QCOMPARE(t.quarterTurns, normalizedTurns(turns));
        QVERIFY2(same(storedShare(QRectF(0, 0, 1, 1), t), picture),
                 qPrintable(describe(storedShare(QRectF(0, 0, 1, 1), t))));
    }
    QCOMPARE(turned(turned(adjust, 1), -1), adjust);
}

void TestAdjust::parsesCropPercent_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("valid");
    QTest::addColumn<QRectF>("crop");

    QTest::newRow("whole") << "0,0,100,100" << true << QRectF(0, 0, 1, 1);
    QTest::newRow("spaces") << " 10 , 0, 80,100 " << true << QRectF(0.1, 0, 0.8, 1);
    QTest::newRow("decimals") << "12.5,25,50,50" << true << QRectF(0.125, 0.25, 0.5, 0.5);
    QTest::newRow("three values") << "0,0,100" << false << QRectF();
    QTest::newRow("zero width") << "0,0,0,100" << false << QRectF();
    QTest::newRow("past the edge") << "50,0,60,100" << false << QRectF();
    QTest::newRow("negative") << "-10,0,50,50" << false << QRectF();
    QTest::newRow("words") << "left half" << false << QRectF();
}

void TestAdjust::parsesCropPercent()
{
    QFETCH(QString, text);
    QFETCH(bool, valid);
    QFETCH(QRectF, crop);

    const std::optional<QRectF> result = parseCropPercent(text);
    QCOMPARE(result.has_value(), valid);
    if (valid)
        QVERIFY2(same(*result, crop), qPrintable(describe(*result)));
}

void TestAdjust::uncroppedAreaReachesPastTheCrop()
{
    ImageAdjust adjust;
    adjust.crop = QRectF(0.25, 0.0, 0.5, 1.0);
    QVERIFY(same(uncroppedArea(adjust), QRectF(-0.5, 0.0, 2.0, 1.0)));
    QVERIFY(same(uncroppedArea({}), QRectF(0, 0, 1, 1)));
}

void TestAdjust::bleedUsesPictureBeyondTheCrop()
{
    // The middle 60 % of the image fills a 60 x 60 pt trim; a 6 pt bleed takes the
    // next 10 % of the crop's size from outside it, without any scaling.
    ImageAdjust adjust;
    adjust.crop = QRectF(0.2, 0.2, 0.6, 0.6);
    const QRectF share = bleedShare(QRectF(0, 0, 1, 1), QSizeF(60, 60), QMarginsF(6, 6, 6, 6),
                                    uncroppedArea(adjust));
    QVERIFY2(same(share, QRectF(-0.1, -0.1, 1.2, 1.2)), qPrintable(describe(share)));
    // Back in the stored image that is 0.14 to 0.86.
    QVERIFY(same(storedShare(share, adjust), QRectF(0.14, 0.14, 0.72, 0.72)));
    QCOMPARE(bleedShare(QRectF(0, 0, 1, 1), QSizeF(60, 60), QMarginsF(), QRectF(0, 0, 1, 1)),
             QRectF(0, 0, 1, 1));
}

void TestAdjust::bleedEnlargesWhenThePictureEnds()
{
    // A 2:1 image filling a 100 x 50 pt trim with 5 pt of bleed: 110 x 60 pt to cover,
    // so the picture grows by 60 / 50 and loses a little at the sides.
    const QRectF share = bleedShare(QRectF(0, 0, 1, 1), QSizeF(100, 50), QMarginsF(5, 5, 5, 5),
                                    QRectF(0, 0, 1, 1));
    QVERIFY2(same(share, QRectF((1.0 - 110.0 / 120.0) / 2.0, 0.0, 110.0 / 120.0, 1.0)),
             qPrintable(describe(share)));
    // The same scale on both axes: 110 pt across take as many pixels per point as 60 down.
    QVERIFY(qAbs(share.width() * 2.0 / 110.0 - share.height() / 60.0) < kTolerance);
}

// The crop editor works in screen coordinates: a 400 x 300 image at (10, 20).
const QRectF kBounds(10, 20, 400, 300);

void TestAdjust::dragsFreeEdges()
{
    const QRectF crop(110, 70, 200, 100);
    QCOMPARE(dragCropEdges(crop, CropRight, QPointF(350, 0), kBounds, 0.0, 10.0),
             QRectF(110, 70, 240, 100));
    // Past the image edge, the crop stops at it.
    QCOMPARE(dragCropEdges(crop, CropLeft | CropTop, QPointF(-50, -50), kBounds, 0.0, 10.0),
             QRectF(10, 20, 300, 150));
    // Past the opposite edge, it keeps the minimum size.
    QCOMPARE(dragCropEdges(crop, CropBottom, QPointF(0, 0), kBounds, 0.0, 10.0),
             QRectF(110, 70, 200, 10));
}

void TestAdjust::dragsCornerKeepingShape()
{
    const QRectF crop(110, 70, 200, 100); // 2:1
    const QRectF grown = dragCropEdges(crop, CropRight | CropBottom, QPointF(350, 180), kBounds,
                                       2.0, 10.0);
    QCOMPARE(grown.topLeft(), crop.topLeft()); // anchored at the opposite corner
    QCOMPARE(grown.width() / grown.height(), 2.0);
    QCOMPARE(grown.width(), 240.0); // followed the pointer across, which moved further

    // Dragged far out, it stops where the first image edge is: the right one here.
    const QRectF most = dragCropEdges(crop, CropRight | CropBottom, QPointF(1000, 1000),
                                      kBounds, 2.0, 10.0);
    QCOMPARE(most.right(), kBounds.right());
    QVERIFY(kBounds.contains(most));
    QCOMPARE(most.width() / most.height(), 2.0);

    const QRectF smallest = dragCropEdges(crop, CropLeft | CropTop, QPointF(1000, 1000),
                                          kBounds, 2.0, 10.0);
    QCOMPARE(smallest.size(), QSizeF(20, 10));
    QCOMPARE(smallest.bottomRight(), crop.bottomRight());
}

void TestAdjust::dragsEdgeKeepingShape()
{
    const QRectF crop(110, 70, 200, 100);
    const QRectF wider = dragCropEdges(crop, CropRight, QPointF(370, 0), kBounds, 2.0, 10.0);
    QCOMPARE(wider.left(), crop.left());
    QCOMPARE(wider.size(), QSizeF(260, 130));
    QCOMPARE(wider.center().y(), crop.center().y()); // grew from the middle

    // As wide as the image allows: its height (300) limits a 2:1 crop to 600 wide,
    // but from x = 110 only 300 is left to the right.
    const QRectF widest = dragCropEdges(crop, CropRight, QPointF(2000, 0), kBounds, 2.0, 10.0);
    QCOMPARE(widest.width(), 300.0);
    QVERIFY(kBounds.contains(widest));

    // A tall drag up stays inside the image vertically too.
    const QRectF taller = dragCropEdges(crop, CropTop, QPointF(0, -500), kBounds, 2.0, 10.0);
    QCOMPARE(taller.bottom(), crop.bottom());
    QVERIFY(kBounds.contains(taller));
    QCOMPARE(taller.width() / taller.height(), 2.0);
}

void TestAdjust::movesCropInsideBounds()
{
    const QRectF crop(110, 70, 200, 100);
    QCOMPARE(moveCrop(crop, QPointF(10, -10), kBounds), QRectF(120, 60, 200, 100));
    QCOMPARE(moveCrop(crop, QPointF(-500, 500), kBounds), QRectF(10, 220, 200, 100));
}

void TestAdjust::alignsRectInBox()
{
    const QRectF box(10, 20, 100, 200);
    const QSizeF size(40, 50);
    QCOMPARE(alignedRect(size, box), QRectF(40, 95, 40, 50));
    QCOMPARE(alignedRect(size, box, Qt::AlignTop | Qt::AlignLeft), QRectF(10, 20, 40, 50));
    QCOMPARE(alignedRect(size, box, Qt::AlignBottom | Qt::AlignRight), QRectF(70, 170, 40, 50));
    QCOMPARE(alignedRect(size, box, Qt::AlignTop), QRectF(40, 20, 40, 50));
}

void TestAdjust::fitsRectInBox()
{
    const QRectF tall(0, 0, 100, 200);
    // A 2:1 image in a 1:2 box: full width, centred down.
    QCOMPARE(fitRect(2.0, tall), QRectF(0, 75, 100, 50));
    // A 1:4 image: full height.
    QCOMPARE(fitRect(0.25, tall), QRectF(25, 0, 50, 200));
    QCOMPARE(fitRect(0.5, tall), tall);
    QCOMPARE(fitRect(2.0, tall, Qt::AlignTop | Qt::AlignLeft), QRectF(0, 0, 100, 50));
}

void TestAdjust::fillShareCutsOverflowEvenly()
{
    // 3:2 image in a 1:1 frame: a third of the width goes, half of it on each side.
    QVERIFY(same(fillShare(1.5, 1.0), QRectF(1.0 / 6.0, 0.0, 2.0 / 3.0, 1.0)));
    // 1:2 image in a 1:1 frame: keep the middle half of the height.
    QVERIFY(same(fillShare(0.5, 1.0), QRectF(0.0, 0.25, 1.0, 0.5)));
    QVERIFY(same(fillShare(1.5, 1.5), QRectF(0, 0, 1, 1)));
}

QTEST_GUILESS_MAIN(TestAdjust)
#include "tst_adjust.moc"
