// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/units.h"

#include <QTest>

using namespace cs::core;

class TestUnits : public QObject
{
    Q_OBJECT

private slots:
    void conversions();
    void fromPointsInvertsToPoints();
    void parseLength_data();
    void parseLength();
};

void TestUnits::conversions()
{
    QCOMPARE(mmToPt(25.4), 72.0);
    QCOMPARE(ptToMm(72.0), 25.4);
    QCOMPARE(inToPt(8.5), 612.0);
    QCOMPARE(toPoints(2.54, LengthUnit::Centimeter), 72.0);
    QCOMPARE(toPoints(72.0, LengthUnit::Point), 72.0);
    QCOMPARE(ptToMm(mmToPt(210.0)), 210.0);
}

void TestUnits::parseLength_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("valid");
    QTest::addColumn<double>("points");

    QTest::newRow("millimetres") << QStringLiteral("25.4mm") << true << 72.0;
    QTest::newRow("centimetres with space") << QStringLiteral("2.54 cm") << true << 72.0;
    QTest::newRow("inches") << QStringLiteral("1in") << true << 72.0;
    QTest::newRow("inch mark") << QStringLiteral("1\"") << true << 72.0;
    QTest::newRow("points") << QStringLiteral("72pt") << true << 72.0;
    QTest::newRow("upper case unit") << QStringLiteral("25.4MM") << true << 72.0;
    QTest::newRow("default unit") << QStringLiteral("25.4") << true << 72.0;
    QTest::newRow("decimal comma") << QStringLiteral("25,4mm") << true << 72.0;
    QTest::newRow("surrounding spaces") << QStringLiteral("  10mm ") << true << mmToPt(10.0);
    QTest::newRow("zero") << QStringLiteral("0") << true << 0.0;
    QTest::newRow("empty") << QString() << false << 0.0;
    QTest::newRow("negative") << QStringLiteral("-5mm") << false << 0.0;
    QTest::newRow("unknown unit") << QStringLiteral("5km") << false << 0.0;
    QTest::newRow("not a number") << QStringLiteral("abc") << false << 0.0;
    QTest::newRow("two numbers") << QStringLiteral("5 5") << false << 0.0;
}

void TestUnits::parseLength()
{
    QFETCH(QString, text);
    QFETCH(bool, valid);
    QFETCH(double, points);

    const std::optional<double> result = cs::core::parseLength(text);
    QCOMPARE(result.has_value(), valid);
    if (valid)
        QCOMPARE(*result, points);
}

void TestUnits::fromPointsInvertsToPoints()
{
    for (LengthUnit unit :
         {LengthUnit::Point, LengthUnit::Millimeter, LengthUnit::Centimeter, LengthUnit::Inch}) {
        QCOMPARE(fromPoints(toPoints(12.5, unit), unit), 12.5);
    }
    QCOMPARE(fromPoints(72.0, LengthUnit::Inch), 1.0);
    QCOMPARE(fromPoints(mmToPt(210.0), LengthUnit::Centimeter), 21.0);
}

QTEST_GUILESS_MAIN(TestUnits)
#include "tst_units.moc"
