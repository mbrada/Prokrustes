// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/poster.h"
#include "core/sheetrange.h"
#include "core/units.h"

#include <QTest>

using namespace pk::core;

namespace {

// A poster of 3 × 3 A4 sheets, named A1 to C3 row by row.
Layout poster()
{
    PosterSpec spec;
    spec.paperSize = QSizeF(mmToPt(210.0), mmToPt(297.0));
    spec.margins = QMarginsF(28.35, 28.35, 28.35, 28.35);
    spec.orientation = OrientationMode::Portrait;
    const PosterPlan plan = planPosterToFit(spec, 1.0, 3, 3);
    return posterLayout(plan, MarkOptions(), ImageAdjust());
}

// A layout of `count` sheets without names.
Layout unnamed(int count)
{
    Layout layout;
    layout.sheets.resize(static_cast<size_t>(count));
    return layout;
}

} // namespace

class TestSheetRange : public QObject
{
    Q_OBJECT

private slots:
    void readsRanges_data();
    void readsRanges();
    void refusesWhatIsNoSheet_data();
    void refusesWhatIsNoSheet();
    void selectsSheets();
    void writesRanges();
    void findsSidesWithoutTheirOtherSide();
};

void TestSheetRange::readsRanges_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<std::vector<int>>("expected");

    QTest::newRow("empty: all") << QString() << std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 8};
    QTest::newRow("only separators: all") << QStringLiteral(" , ")
                                           << std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 8};
    QTest::newRow("one") << QStringLiteral("3") << std::vector<int>{2};
    QTest::newRow("list and range") << QStringLiteral("1-3, 5") << std::vector<int>{0, 1, 2, 4};
    QTest::newRow("spaces and dashes") << QStringLiteral("2 – 4 7")
                                       << std::vector<int>{1, 2, 3, 6};
    QTest::newRow("open ranges") << QStringLiteral("-2, 8-") << std::vector<int>{0, 1, 7, 8};
    QTest::newRow("sorted, once") << QStringLiteral("5, 2-5; 3") << std::vector<int>{1, 2, 3, 4};
    // Row letters, column numbers: B3 is the sixth sheet.
    QTest::newRow("names") << QStringLiteral("b3, A1") << std::vector<int>{0, 5};
    QTest::newRow("names and numbers") << QStringLiteral("C1 9") << std::vector<int>{6, 8};
}

void TestSheetRange::readsRanges()
{
    QFETCH(QString, text);
    QFETCH(std::vector<int>, expected);
    const Layout layout = poster();
    QCOMPARE(layout.sheetCount(), 9);
    QString error;
    const std::optional<std::vector<int>> sheets = parseSheetRange(text, layout, &error);
    QVERIFY2(sheets, qPrintable(error));
    QCOMPARE(*sheets, expected);
}

void TestSheetRange::refusesWhatIsNoSheet_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("error");

    QTest::newRow("past the end") << QStringLiteral("2, 10")
                                  << QStringLiteral("There is no sheet 10: the layout has 9 sheets.");
    QTest::newRow("zero") << QStringLiteral("0") << QStringLiteral("“0” is not a sheet number.");
    QTest::newRow("backwards") << QStringLiteral("5-2") << QStringLiteral("The range 5-2 runs backwards.");
    QTest::newRow("dash alone") << QStringLiteral("-") << QStringLiteral("“-” is not a range of sheets.");
    QTest::newRow("unknown name") << QStringLiteral("D1") << QStringLiteral("No sheet is called D1.");
    QTest::newRow("not a number") << QStringLiteral("3a") << QStringLiteral("“3a” is not a sheet number.");
}

void TestSheetRange::refusesWhatIsNoSheet()
{
    QFETCH(QString, text);
    QFETCH(QString, error);
    QString problem;
    QVERIFY(!parseSheetRange(text, poster(), &problem));
    QCOMPARE(problem, error);

    // Sheets without names have numbers only.
    QVERIFY(!parseSheetRange(QStringLiteral("A1"), unnamed(3)));
    QVERIFY(parseSheetRange(QStringLiteral("3"), unnamed(3)));
    QVERIFY(!parseSheetRange(QStringLiteral("2"), unnamed(1), &problem));
    QCOMPARE(problem, QStringLiteral("There is no sheet 2: the layout has 1 sheet."));
}

void TestSheetRange::selectsSheets()
{
    const Layout layout = poster();
    const Layout selected = selectSheets(layout, {1, 5});
    QVERIFY(selected.isValid());
    QCOMPARE(selected.sheetCount(), 2);
    QCOMPARE(selected.sheets[0].name, QStringLiteral("A2"));
    QCOMPARE(selected.sheets[1].name, QStringLiteral("B3"));
    QCOMPARE(selected.sheets[1].placements.front().source,
             layout.sheets[5].placements.front().source);
    QCOMPARE(selectSheets(layout, {9, -1}).sheetCount(), 0); // out of range: left out
    QVERIFY(!selected.duplex);
}

void TestSheetRange::findsSidesWithoutTheirOtherSide()
{
    // Three sheets with backs; the third front has none after it here.
    Layout layout = unnamed(5);
    layout.sheets[1].back = true;
    layout.sheets[3].back = true;
    layout.duplex = DuplexFlip::LongEdge;
    QCOMPARE(unpairedSheets(layout, {0, 1, 2, 3, 4}), std::vector<int>());
    QCOMPARE(unpairedSheets(layout, {2, 3}), std::vector<int>());
    QCOMPARE(unpairedSheets(layout, {0, 3, 4}), std::vector<int>({0, 3}));
    QCOMPARE(unpairedSheets(layout, {1, 2}), std::vector<int>({1, 2}));
    // The last front has no back to miss.
    QCOMPARE(unpairedSheets(layout, {4}), std::vector<int>());
    // A selection keeps the flip.
    QCOMPARE(selectSheets(layout, {0, 1}).duplex, std::optional<DuplexFlip>(DuplexFlip::LongEdge));

    // One side has no other side to miss.
    layout.duplex.reset();
    QCOMPARE(unpairedSheets(layout, {0, 3}), std::vector<int>());
}

void TestSheetRange::writesRanges()
{
    QCOMPARE(sheetRangeText({}), QString());
    QCOMPARE(sheetRangeText({4}), QStringLiteral("5"));
    QCOMPARE(sheetRangeText({0, 1, 2, 4}), QStringLiteral("1-3, 5"));
    QCOMPARE(sheetRangeText({0, 1, 5, 6, 7, 9}), QStringLiteral("1, 2, 6-8, 10"));
}

QTEST_GUILESS_MAIN(TestSheetRange)
#include "tst_sheetrange.moc"
