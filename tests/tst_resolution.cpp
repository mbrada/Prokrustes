// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/resolution.h"
#include "core/units.h"

#include <QTest>

using namespace bb::core;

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
    void pixelsNeededMatchTheDpi();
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

QTEST_GUILESS_MAIN(TestResolution)
#include "tst_resolution.moc"
