// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/adjust.h"
#include "core/duplex.h"
#include "core/paper.h"
#include "core/units.h"

#include <QTest>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-9;

QSizeF a4()
{
    return findPaperFormat(u"A4")->sizePt();
}

bool near(QPointF a, QPointF b)
{
    return qAbs(a.x() - b.x()) < kTolerance && qAbs(a.y() - b.y()) < kTolerance;
}

// The middle of the edge of `rect` that the top of a picture turned `turns` quarters
// clockwise lies on.
QPointF topOf(const QRectF &rect, int turns)
{
    switch (normalizedTurns(turns)) {
    case 1:
        return QPointF(rect.right(), rect.center().y());
    case 2:
        return QPointF(rect.center().x(), rect.bottom());
    case 3:
        return QPointF(rect.left(), rect.center().y());
    default:
        return QPointF(rect.center().x(), rect.top());
    }
}

} // namespace

class TestDuplex : public QObject
{
    Q_OBJECT

private slots:
    void imagesPartIntoFrontsAndBacks();
    void sheetsTurnOverSidewaysOrTopToBottom();
    void behindMirrorsTheSheet();
    void behindTwiceIsWhereItWas();
    void backTurns_data();
    void backTurns();
    void backReadsUprightHeadToHead();
    void backSheetCarriesTheMarks();
    void shiftedMovesTheTrim();
};

void TestDuplex::imagesPartIntoFrontsAndBacks()
{
    const DuplexImages none = duplexImages(3, BackImages::None);
    QCOMPARE(none.fronts, std::vector<int>({0, 1, 2}));
    QCOMPARE(none.backs, std::vector<int>({-1, -1, -1}));

    const DuplexImages last = duplexImages(3, BackImages::Last);
    QCOMPARE(last.fronts, std::vector<int>({0, 1}));
    QCOMPARE(last.backs, std::vector<int>({2, 2}));
    // A single image is the back of nothing.
    QVERIFY(duplexImages(1, BackImages::Last).fronts.empty());
    QVERIFY(duplexImages(0, BackImages::Last).fronts.empty());

    const DuplexImages pairs = duplexImages(4, BackImages::Pairs);
    QCOMPARE(pairs.fronts, std::vector<int>({0, 2}));
    QCOMPARE(pairs.backs, std::vector<int>({1, 3}));
    // An odd image at the end is a front without a back.
    const DuplexImages odd = duplexImages(3, BackImages::Pairs);
    QCOMPARE(odd.fronts, std::vector<int>({0, 2}));
    QCOMPARE(odd.backs, std::vector<int>({1, -1}));
    QVERIFY(lastBackMissing(3, BackImages::Pairs));
    QVERIFY(!lastBackMissing(4, BackImages::Pairs));
    QVERIFY(!lastBackMissing(3, BackImages::Last));
    QVERIFY(!lastBackMissing(3, BackImages::None)); // no backs, none missing
}

void TestDuplex::sheetsTurnOverSidewaysOrTopToBottom()
{
    const QSizeF upright = a4();
    const QSizeF across = upright.transposed();
    QVERIFY(turnsSideways(upright, DuplexFlip::LongEdge));
    QVERIFY(!turnsSideways(upright, DuplexFlip::ShortEdge));
    QVERIFY(!turnsSideways(across, DuplexFlip::LongEdge));
    QVERIFY(turnsSideways(across, DuplexFlip::ShortEdge));
    // A square sheet counts as upright.
    QVERIFY(turnsSideways(QSizeF(100, 100), DuplexFlip::LongEdge));
}

void TestDuplex::behindMirrorsTheSheet()
{
    // 100 x 200 pt upright: turned over on its long edge, left and right trade places.
    const QSizeF sheet(100, 200);
    const QRectF rect(10, 20, 30, 40);
    QCOMPARE(behind(rect, sheet, DuplexFlip::LongEdge), QRectF(60, 20, 30, 40));
    QCOMPARE(behind(QPointF(10, 20), sheet, DuplexFlip::LongEdge), QPointF(90, 20));
    QCOMPARE(behind(QLineF(0, 0, 10, 20), sheet, DuplexFlip::LongEdge), QLineF(100, 0, 90, 20));
    QCOMPARE(behind(QMarginsF(1, 2, 3, 4), sheet, DuplexFlip::LongEdge), QMarginsF(3, 2, 1, 4));

    // On its short edge, top and bottom do.
    QCOMPARE(behind(rect, sheet, DuplexFlip::ShortEdge), QRectF(10, 140, 30, 40));
    QCOMPARE(behind(QPointF(10, 20), sheet, DuplexFlip::ShortEdge), QPointF(10, 180));
    QCOMPARE(behind(QMarginsF(1, 2, 3, 4), sheet, DuplexFlip::ShortEdge), QMarginsF(1, 4, 3, 2));

    // A sheet lying across turns over top to bottom on its long edge.
    const QSizeF across(200, 100);
    QCOMPARE(behind(rect, across, DuplexFlip::LongEdge), QRectF(10, 40, 30, 40));
    QCOMPARE(behind(rect, across, DuplexFlip::ShortEdge), QRectF(160, 20, 30, 40));
}

void TestDuplex::behindTwiceIsWhereItWas()
{
    const QRectF rect(mmToPt(12.5), mmToPt(30.0), mmToPt(85.0), mmToPt(55.0));
    for (const QSizeF sheet : {a4(), a4().transposed()}) {
        for (const DuplexFlip flip : {DuplexFlip::LongEdge, DuplexFlip::ShortEdge}) {
            const QRectF back = behind(rect, sheet, flip);
            QCOMPARE(back.size(), rect.size());
            QCOMPARE(behind(back, sheet, flip), rect);
        }
    }
}

void TestDuplex::backTurns_data()
{
    QTest::addColumn<QSizeF>("sheet");
    QTest::addColumn<DuplexFlip>("flip");
    QTest::addColumn<int>("frontTurns");
    QTest::addColumn<int>("expected");

    // Turned over sideways, a turn to the right becomes one to the left.
    QTest::newRow("long, upright, 0") << a4() << DuplexFlip::LongEdge << 0 << 0;
    QTest::newRow("long, upright, 1") << a4() << DuplexFlip::LongEdge << 1 << 3;
    QTest::newRow("long, upright, 2") << a4() << DuplexFlip::LongEdge << 2 << 2;
    QTest::newRow("long, upright, 3") << a4() << DuplexFlip::LongEdge << 3 << 1;
    // Turned over top to bottom, the back stands on its head.
    QTest::newRow("short, upright, 0") << a4() << DuplexFlip::ShortEdge << 0 << 2;
    QTest::newRow("short, upright, 1") << a4() << DuplexFlip::ShortEdge << 1 << 1;
    QTest::newRow("short, upright, 2") << a4() << DuplexFlip::ShortEdge << 2 << 0;
    QTest::newRow("short, upright, 3") << a4() << DuplexFlip::ShortEdge << 3 << 3;
    QTest::newRow("long, across, 0") << a4().transposed() << DuplexFlip::LongEdge << 0 << 2;
    QTest::newRow("short, across, 1") << a4().transposed() << DuplexFlip::ShortEdge << 1 << 3;
}

void TestDuplex::backTurns()
{
    QFETCH(QSizeF, sheet);
    QFETCH(DuplexFlip, flip);
    QFETCH(int, frontTurns);
    QFETCH(int, expected);
    QCOMPARE(pk::core::backTurns(frontTurns, sheet, flip), expected);
}

void TestDuplex::backReadsUprightHeadToHead()
{
    // Whatever the sheet and its flip, the top of the back lies right behind the top of
    // the front: the cut piece turned over on its own side shows the back upright.
    const QRectF piece(mmToPt(20.0), mmToPt(35.0), mmToPt(55.0), mmToPt(85.0));
    for (const QSizeF sheet : {a4(), a4().transposed(), QSizeF(300, 300)}) {
        for (const DuplexFlip flip : {DuplexFlip::LongEdge, DuplexFlip::ShortEdge}) {
            for (int turns = 0; turns < 4; ++turns) {
                const QRectF back = behind(piece, sheet, flip);
                const QPointF backTop = topOf(back, pk::core::backTurns(turns, sheet, flip));
                QVERIFY2(near(behind(backTop, sheet, flip), topOf(piece, turns)),
                         qPrintable(QStringLiteral("%1 x %2, flip %3, turns %4")
                                        .arg(sheet.width())
                                        .arg(sheet.height())
                                        .arg(static_cast<int>(flip))
                                        .arg(turns)));
            }
        }
    }
}

void TestDuplex::backSheetCarriesTheMarks()
{
    Sheet front;
    front.size = QSizeF(100, 200);
    front.name = QStringLiteral("B3");
    front.placements.push_back({0, QRectF(0, 0, 1, 1), QRectF(10, 20, 30, 40), {}, 0, 0.0});
    front.cropMarks = {QLineF(5, 20, 8, 20)};
    front.cutLines = {QLineF(10, 0, 10, 200)};
    front.registrationMarks = {QPointF(50, 5)};
    front.guides = {QLineF(0, 100, 100, 100)};
    front.labels.push_back({QRectF(0, 190, 100, 10), QStringLiteral("B3")});
    front.trimBox = QRectF(10, 20, 30, 40);
    front.bleedBox = QRectF(7, 17, 36, 46);

    const QPointF offset(1.0, -2.0);
    const Sheet back = backSheet(front, DuplexFlip::LongEdge, offset);
    QVERIFY(back.back);
    QCOMPARE(back.size, front.size);
    QVERIFY(back.name.isEmpty());
    QVERIFY(back.placements.empty());
    QCOMPARE(back.cropMarks, std::vector<QLineF>({QLineF(96, 18, 93, 18)}));
    QCOMPARE(back.registrationMarks, std::vector<QPointF>({QPointF(51, 3)}));
    QCOMPARE(back.trimBox, QRectF(61, 18, 30, 40));
    QCOMPARE(back.bleedBox, QRectF(58, 15, 36, 46));
    // What helps cutting and reading the front stays there.
    QVERIFY(back.cutLines.empty());
    QVERIFY(back.guides.empty());
    QVERIFY(back.labels.empty());

    // A sheet with no single piece has no boxes on its back either.
    front.trimBox = QRectF();
    front.bleedBox = QRectF();
    const Sheet plain = backSheet(front, DuplexFlip::ShortEdge, {});
    QVERIFY(plain.trimBox.isNull());
    QVERIFY(plain.bleedBox.isNull());
    QCOMPARE(plain.cropMarks, std::vector<QLineF>({QLineF(5, 180, 8, 180)}));
}

void TestDuplex::shiftedMovesTheTrim()
{
    const Placement placement{3, QRectF(0.1, 0.2, 0.5, 0.5), QRectF(10, 20, 30, 40),
                              QMarginsF(1, 2, 3, 4), 1, 2.5};
    const Placement moved = shifted(placement, QPointF(-1.5, 2.0));
    QCOMPARE(moved.trim, QRectF(8.5, 22, 30, 40));
    QCOMPARE(moved.bleed, placement.bleed);
    QCOMPARE(moved.source, placement.source);
    QCOMPARE(moved.image, 3);
    QCOMPARE(moved.quarterTurns, 1);
    QCOMPARE(moved.straighten, 2.5);
}

QTEST_GUILESS_MAIN(TestDuplex)
#include "tst_duplex.moc"
