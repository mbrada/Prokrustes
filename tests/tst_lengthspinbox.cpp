// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/lengthspinbox.h"

#include <QSignalSpy>
#include <QTest>

using pk::app::LengthSpinBox;
using pk::core::LengthUnit;
using pk::core::mmToPt;

class TestLengthSpinBox : public QObject
{
    Q_OBJECT

private slots:
    void showsPointsInTheUnit();
    void switchingUnitsKeepsTheLength();
    void userEditsBecomePoints();
    void rangeFollowsTheUnit();
    void staysWithinTheRangeInPoints();
    void formatsSizes();
};

void TestLengthSpinBox::showsPointsInTheUnit()
{
    LengthSpinBox box;
    box.setPointRange(0.0, mmToPt(1000.0));
    box.setPoints(mmToPt(210.0));
    QCOMPARE(box.value(), 210.0);
    QCOMPARE(box.suffix(), QStringLiteral(" mm"));

    box.setUnit(LengthUnit::Centimeter);
    QCOMPARE(box.value(), 21.0);
    QCOMPARE(box.suffix(), QStringLiteral(" cm"));
}

void TestLengthSpinBox::switchingUnitsKeepsTheLength()
{
    LengthSpinBox box;
    box.setPointRange(0.0, mmToPt(1000.0));
    box.setPoints(mmToPt(210.0));
    QSignalSpy changed(&box, &LengthSpinBox::pointsChanged);

    // 8.27 in on screen, but no rounding creeps into the length.
    box.setUnit(LengthUnit::Inch);
    QCOMPARE(box.value(), 8.27);
    box.setUnit(LengthUnit::Millimeter);
    QCOMPARE(box.points(), mmToPt(210.0));
    QCOMPARE(changed.count(), 0);
}

void TestLengthSpinBox::userEditsBecomePoints()
{
    LengthSpinBox box;
    box.setPointRange(0.0, mmToPt(1000.0));
    box.setUnit(LengthUnit::Centimeter);
    QSignalSpy changed(&box, &LengthSpinBox::pointsChanged);

    box.setValue(15.0); // what typing "15" does
    QCOMPARE(changed.count(), 1);
    QCOMPARE(box.points(), mmToPt(150.0));
    QCOMPARE(changed.first().first().toDouble(), mmToPt(150.0));

    box.setPoints(mmToPt(150.0)); // no change, no signal
    QCOMPARE(changed.count(), 1);
}

void TestLengthSpinBox::rangeFollowsTheUnit()
{
    LengthSpinBox box;
    box.setPointRange(mmToPt(10.0), mmToPt(100.0));
    QCOMPARE(box.minimum(), 10.0);
    QCOMPARE(box.maximum(), 100.0);
    box.setUnit(LengthUnit::Centimeter);
    QCOMPARE(box.maximum(), 10.0);

    box.setPoints(mmToPt(500.0));
    QCOMPARE(box.points(), mmToPt(100.0));
}

void TestLengthSpinBox::formatsSizes()
{
    const QSizeF size(mmToPt(150.0), mmToPt(100.0));
    QCOMPARE(pk::app::formatSize(size, LengthUnit::Millimeter), QStringLiteral("150 × 100 mm"));
    QCOMPARE(pk::app::formatSize(size, LengthUnit::Centimeter), QStringLiteral("15 × 10 cm"));
    QCOMPARE(pk::app::formatSize(size, LengthUnit::Inch), QStringLiteral("5.91 × 3.94 in"));
    QCOMPARE(pk::app::formatLength(mmToPt(12.6), LengthUnit::Centimeter),
             QStringLiteral("1.3 cm"));
}

QTEST_MAIN(TestLengthSpinBox)
void TestLengthSpinBox::staysWithinTheRangeInPoints()
{
    // In inches the box shows 100 mm as 3.94 in, which is 100.076 mm: the length stops at
    // 100 mm, which a preset file can hold, and at 10 mm below.
    LengthSpinBox box;
    box.setUnit(LengthUnit::Inch);
    box.setPointRange(mmToPt(10.0), mmToPt(100.0));
    box.setPoints(mmToPt(50.0));
    box.setValue(box.maximum());
    QCOMPARE(box.points(), mmToPt(100.0));
    box.setValue(box.minimum());
    QCOMPARE(box.points(), mmToPt(10.0));
}

#include "tst_lengthspinbox.moc"
