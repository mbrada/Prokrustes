// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/booklet.h"
#include "core/duplex.h"
#include "core/marks.h"
#include "core/paper.h"
#include "core/units.h"

#include <QTest>

#include <algorithm>
#include <cmath>
#include <map>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-6;

bool near(double a, double b)
{
    return std::abs(a - b) < kTolerance;
}

bool near(const QRectF &a, const QRectF &b)
{
    return near(a.left(), b.left()) && near(a.top(), b.top()) && near(a.right(), b.right())
           && near(a.bottom(), b.bottom());
}

QSizeF a4()
{
    return findPaperFormat(u"A4")->sizePt();
}

// A5: 148.5 × 210 mm, half of A4.
constexpr double kA5 = 148.5 / 210.0;

BookletSpec a4Spec(double marginMm = 0.0)
{
    BookletSpec spec;
    spec.paperSize = a4();
    const double margin = mmToPt(marginMm);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    return spec;
}

// `count` pages of `size`, by default of A5 shape.
std::vector<GridImage> pageImages(int count, QSizeF size = QSizeF(1485.0, 2100.0))
{
    return std::vector<GridImage>(static_cast<size_t>(count), GridImage{size, {}, {}, {}, {}});
}

// The sheets as 1-based pages: the front's, row by row, then the back's, of each.
QList<int> pageNumbers(const std::vector<BookletSheet> &sheets)
{
    QList<int> numbers;
    for (const BookletSheet &sheet : sheets) {
        for (int page : sheet.front)
            numbers << page + 1;
        for (int page : sheet.back)
            numbers << page + 1;
    }
    return numbers;
}

QList<int> listOf(const std::vector<int> &values)
{
    return QList<int>(values.begin(), values.end());
}

// The placement of `image` on `sheet`; fails the test when there is none.
const Placement *placementOf(const Sheet &sheet, int image)
{
    const auto found = std::find_if(sheet.placements.begin(), sheet.placements.end(),
                                    [image](const Placement &p) { return p.image == image; });
    return found == sheet.placements.end() ? nullptr : &*found;
}

} // namespace

class TestBooklet : public QObject
{
    Q_OBJECT

private slots:
    void foldsMakeMorePages();
    void blanksGoBeforeTheLastPage_data();
    void blanksGoBeforeTheLastPage();
    void saddleStitchOrder_data();
    void saddleStitchOrder();
    void signatureOrder_data();
    void signatureOrder();
    void foldedSheetOrder_data();
    void foldedSheetOrder();
    void everyPageOnceBackToBack();
    void spineAtEveryPagesBoundEdge();
    void creepDepthsOfFoldedSheets();
    void creepGrowsSheetBySheet();
    void flipTurnsTheSheetAboutItsFold();
    void pagesFillHalfTheSheet();
    void autoOrientationPrintsLargerPages();
    void refusesWhatCannotWork();
    void pagesLieAgainstTheFold();
    void backPagesLieBehindTheirFronts_data();
    void backPagesLieBehindTheirFronts();
    void creepMovesInnerPagesTowardTheFold();
    void creepStartsAgainInEverySignature();
    void bleedsOnOuterEdgesOnly();
    void marksGoRoundBothPages();
    void pageOfAnotherShapeLeavesPaper();
    void unreadablePageStaysBlank();
    void turnedPagesKeepTheirTurns();
    void rightToLeftMirrorsTheSheets();
    void quartoPagesHeadsToHeads();
    void ownPageSizeAgainstTheSpine();
    void ownPageSizeMustFit();
    void headTrimLeavesRoomAtTheFeet();
    void quartoCreepTowardSpineAndHead();
    void quartoMarksShowEveryCut();
    void octavoCutsTheForeEdgeFold();
};

void TestBooklet::foldsMakeMorePages()
{
    QCOMPARE(foldedPages(1), QSize(2, 1));
    QCOMPARE(foldedPages(2), QSize(2, 2));
    QCOMPARE(foldedPages(3), QSize(4, 2));
    QCOMPARE(pagesPerSheet(1), 4);
    QCOMPARE(pagesPerSheet(2), 8);
    QCOMPARE(pagesPerSheet(3), 16);
    // Out of range, the nearest.
    QCOMPARE(foldedPages(0), QSize(2, 1));
    QCOMPARE(pagesPerSheet(9), 16);
}

void TestBooklet::blanksGoBeforeTheLastPage_data()
{
    QTest::addColumn<int>("count");
    QTest::addColumn<QList<int>>("order");
    QTest::addColumn<int>("perSheet");
    QTest::newRow("none") << 0 << QList<int>{} << 4;
    // A single page is the front cover alone.
    QTest::newRow("1") << 1 << QList<int>{0, -1, -1, -1} << 4;
    QTest::newRow("2") << 2 << QList<int>{0, -1, -1, 1} << 4;
    QTest::newRow("3") << 3 << QList<int>{0, 1, -1, 2} << 4;
    QTest::newRow("4") << 4 << QList<int>{0, 1, 2, 3} << 4;
    QTest::newRow("5") << 5 << QList<int>{0, 1, 2, 3, -1, -1, -1, 4} << 4;
    QTest::newRow("6") << 6 << QList<int>{0, 1, 2, 3, 4, -1, -1, 5} << 4;
    QTest::newRow("8") << 8 << QList<int>{0, 1, 2, 3, 4, 5, 6, 7} << 4;
    QTest::newRow("13") << 13
                        << QList<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, -1, -1, -1, 12} << 4;
    // Sheets of eight and sixteen pages.
    QTest::newRow("5 by 8") << 5 << QList<int>{0, 1, 2, 3, -1, -1, -1, 4} << 8;
    QTest::newRow("9 by 8") << 9
                            << QList<int>{0, 1, 2, 3, 4, 5, 6, 7, -1, -1, -1, -1, -1, -1, -1, 8}
                            << 8;
    QTest::newRow("1 by 16") << 1
                             << QList<int>{0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                           -1, -1, -1}
                             << 16;
    QTest::newRow("16 by 16") << 16
                              << QList<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}
                              << 16;
}

void TestBooklet::blanksGoBeforeTheLastPage()
{
    QFETCH(int, count);
    QFETCH(QList<int>, order);
    QFETCH(int, perSheet);
    QCOMPARE(listOf(bookletPages(count, perSheet)), order);
    if (perSheet == 4)
        QCOMPARE(listOf(bookletPages(count)), order);
}

void TestBooklet::saddleStitchOrder_data()
{
    QTest::addColumn<int>("pages");
    QTest::addColumn<QList<int>>("sheets");
    // Front left, front right, back left, back right of each sheet, from the outermost in.
    QTest::newRow("4") << 4 << QList<int>{4, 1, 2, 3};
    QTest::newRow("8") << 8 << QList<int>{8, 1, 2, 7, 6, 3, 4, 5};
    QTest::newRow("12") << 12 << QList<int>{12, 1, 2, 11, 10, 3, 4, 9, 8, 5, 6, 7};
    QTest::newRow("16") << 16
                        << QList<int>{16, 1, 2, 15, 14, 3, 4, 13, 12, 5, 6, 11, 10, 7, 8, 9};
}

void TestBooklet::saddleStitchOrder()
{
    QFETCH(int, pages);
    QFETCH(QList<int>, sheets);
    const std::vector<BookletSheet> imposed = imposeBooklet(pages, 0);
    QCOMPARE(pageNumbers(imposed), sheets);
    for (size_t i = 0; i < imposed.size(); ++i) {
        QCOMPARE(imposed[i].signature, 0);
        QCOMPARE(imposed[i].depth, static_cast<int>(i));
    }
    // A signature as large as the booklet, or larger, is a saddle stitch.
    QCOMPARE(pageNumbers(imposeBooklet(pages, pages / 4)), sheets);
    QCOMPARE(pageNumbers(imposeBooklet(pages, 16)), sheets);
}

void TestBooklet::signatureOrder_data()
{
    QTest::addColumn<int>("pages");
    QTest::addColumn<int>("perSignature");
    QTest::addColumn<QList<int>>("sheets");
    QTest::addColumn<QList<int>>("signatures");
    QTest::addColumn<QList<int>>("depths");
    // Two signatures of 8 pages, each a small booklet of the next pages.
    QTest::newRow("16 in 2") << 16 << 2
                             << QList<int>{8, 1, 2, 7, 6, 3, 4, 5, 16, 9, 10, 15, 14, 11, 12, 13}
                             << QList<int>{0, 0, 1, 1} << QList<int>{0, 1, 0, 1};
    // The last signature has only the sheet its pages need.
    QTest::newRow("20 in 2") << 20 << 2
                             << QList<int>{8,  1,  2,  7,  6,  3,  4,  5,  16, 9,
                                           10, 15, 14, 11, 12, 13, 20, 17, 18, 19}
                             << QList<int>{0, 0, 1, 1, 2} << QList<int>{0, 1, 0, 1, 0};
    // Folios: one sheet each.
    QTest::newRow("8 in 1") << 8 << 1 << QList<int>{4, 1, 2, 3, 8, 5, 6, 7} << QList<int>{0, 1}
                            << QList<int>{0, 0};
    QTest::newRow("48 in 4") << 48 << 4
                             << QList<int>{16, 1,  2,  15, 14, 3,  4,  13, 12, 5,  6,  11,
                                           10, 7,  8,  9,  32, 17, 18, 31, 30, 19, 20, 29,
                                           28, 21, 22, 27, 26, 23, 24, 25, 48, 33, 34, 47,
                                           46, 35, 36, 45, 44, 37, 38, 43, 42, 39, 40, 41}
                             << QList<int>{0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2}
                             << QList<int>{0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3};
}

void TestBooklet::signatureOrder()
{
    QFETCH(int, pages);
    QFETCH(int, perSignature);
    QFETCH(QList<int>, sheets);
    QFETCH(QList<int>, signatures);
    QFETCH(QList<int>, depths);
    const std::vector<BookletSheet> imposed = imposeBooklet(pages, perSignature);
    QCOMPARE(pageNumbers(imposed), sheets);
    QList<int> signatureOf;
    QList<int> depthOf;
    for (const BookletSheet &sheet : imposed) {
        signatureOf << sheet.signature;
        depthOf << sheet.depth;
    }
    QCOMPARE(signatureOf, signatures);
    QCOMPARE(depthOf, depths);
}

void TestBooklet::foldedSheetOrder_data()
{
    QTest::addColumn<int>("pages");
    QTest::addColumn<int>("perSignature");
    QTest::addColumn<int>("folds");
    QTest::addColumn<bool>("rightToLeft");
    QTest::addColumn<QList<int>>("sheets");
    // Each sheet's front, row by row, then its back; the top rows stand upside down. The
    // common schemes: a quarto of eight pages, an octavo of sixteen.
    QTest::newRow("quarto") << 8 << 0 << 2 << false << QList<int>{5, 4, 8, 1, 3, 6, 2, 7};
    QTest::newRow("octavo") << 16 << 0 << 3 << false
                            << QList<int>{5, 12, 9, 8, 4, 13, 16, 1,
                                          7, 10, 11, 6, 2, 15, 14, 3};
    // Two quartos, the second nested inside the first: pages 5 to 12 inside 1 to 4 and 13 to
    // 16.
    QTest::newRow("quartos nested") << 16 << 0 << 2 << false
                                    << QList<int>{13, 4, 16, 1, 3, 14, 2, 15,
                                                  9, 8, 12, 5, 7, 10, 6, 11};
    // Each quarto a signature of its own.
    QTest::newRow("quarto signatures") << 16 << 1 << 2 << false
                                       << QList<int>{5, 4, 8, 1, 3, 6, 2, 7,
                                                     13, 12, 16, 9, 11, 14, 10, 15};
    // Bound at the right: every row mirrored.
    QTest::newRow("folio, right") << 8 << 0 << 1 << true << QList<int>{1, 8, 7, 2, 3, 6, 5, 4};
    QTest::newRow("quarto, right") << 8 << 0 << 2 << true << QList<int>{4, 5, 1, 8, 6, 3, 7, 2};
    QTest::newRow("octavo, right") << 16 << 0 << 3 << true
                                   << QList<int>{8, 9, 12, 5, 1, 16, 13, 4,
                                                 6, 11, 10, 7, 3, 14, 15, 2};
}

void TestBooklet::foldedSheetOrder()
{
    QFETCH(int, pages);
    QFETCH(int, perSignature);
    QFETCH(int, folds);
    QFETCH(bool, rightToLeft);
    QFETCH(QList<int>, sheets);
    const BindingEdge edge = rightToLeft ? BindingEdge::Right : BindingEdge::Left;
    const std::vector<BookletSheet> imposed = imposeBooklet(pages, perSignature, folds, edge);
    QCOMPARE(pageNumbers(imposed), sheets);
}

void TestBooklet::everyPageOnceBackToBack()
{
    for (int folds = kMinFolds; folds <= kMaxFolds; ++folds) {
        const QSize grid = foldedPages(folds);
        const int perSheet = pagesPerSheet(folds);
        for (BindingEdge edge : {BindingEdge::Left, BindingEdge::Right}) {
            for (int count = 1; count <= 41; ++count) {
                const int pages = static_cast<int>(bookletPages(count, perSheet).size());
                QCOMPARE(pages % perSheet, 0);
                QVERIFY(pages >= count && pages < count + perSheet);
                for (int perSignature = 0; perSignature <= 5; ++perSignature) {
                    const std::vector<BookletSheet> sheets =
                        imposeBooklet(pages, perSignature, folds, edge);
                    QCOMPARE(static_cast<int>(sheets.size()), pages / perSheet);
                    std::vector<int> seen(static_cast<size_t>(pages), 0);
                    int signatureStart = 0;
                    int signatureEnd = 0;
                    for (const BookletSheet &sheet : sheets) {
                        QCOMPARE(static_cast<int>(sheet.front.size()), perSheet / 2);
                        QCOMPARE(sheet.back.size(), sheet.front.size());
                        for (int page : sheet.front)
                            ++seen[static_cast<size_t>(page)];
                        for (int page : sheet.back)
                            ++seen[static_cast<size_t>(page)];
                        // Turning a leaf: behind each odd page (from 1) is the next one.
                        for (int row = 0; row < grid.height(); ++row) {
                            for (int column = 0; column < grid.width(); ++column) {
                                const int outside =
                                    sheet.front[static_cast<size_t>(row * grid.width() + column)];
                                const int inside = sheet.back[static_cast<size_t>(
                                    row * grid.width() + grid.width() - 1 - column)];
                                QCOMPARE(std::abs(outside - inside), 1);
                                QCOMPARE(std::min(outside, inside) % 2, 0);
                            }
                        }
                        // Every signature is the next pages, its first on the front of its
                        // outermost sheet.
                        const auto [low, high] =
                            std::minmax_element(sheet.front.begin(), sheet.front.end());
                        if (sheet.depth == 0) {
                            QCOMPARE(*low, signatureEnd);
                            signatureStart = signatureEnd;
                        }
                        QVERIFY(*low >= signatureStart);
                        signatureEnd = std::max(signatureEnd, *high + 1);
                    }
                    QVERIFY(std::all_of(seen.begin(), seen.end(), [](int n) { return n == 1; }));
                    QCOMPARE(signatureEnd, pages);
                }
            }
        }
    }
}

// Each page lies with the spine on the edge it is bound at: an odd page (from 1) on its left
// as it reads, and an even one on its right, in a booklet bound at the left; the other way
// round in one bound at the right. The spine runs down the left of odd columns and the right
// of even ones, and the pages of the top row of two stand upside down.
void TestBooklet::spineAtEveryPagesBoundEdge()
{
    for (int folds = kMinFolds; folds <= kMaxFolds; ++folds) {
        const QSize grid = foldedPages(folds);
        for (BindingEdge edge : {BindingEdge::Left, BindingEdge::Right}) {
            const std::vector<BookletSheet> sheets =
                imposeBooklet(3 * pagesPerSheet(folds), 2, folds, edge);
            for (const BookletSheet &sheet : sheets) {
                for (const std::vector<int> *side : {&sheet.front, &sheet.back}) {
                    for (int cell = 0; cell < static_cast<int>(side->size()); ++cell) {
                        const int row = cell / grid.width();
                        const int column = cell % grid.width();
                        const bool upsideDown = grid.height() == 2 && row == 0;
                        const bool spineAtItsLeft = (column % 2 == 1) != upsideDown;
                        const bool odd = (*side)[static_cast<size_t>(cell)] % 2 == 0;
                        QCOMPARE(spineAtItsLeft, odd == (edge == BindingEdge::Left));
                    }
                }
            }
        }
    }
}

void TestBooklet::creepDepthsOfFoldedSheets()
{
    // A quarto is two layers at the spine: the pages of the top row, leaves 2 and 3 of 4, lie
    // inside those of the bottom one; one layer at the head, which wraps nothing.
    std::vector<BookletSheet> sheets = imposeBooklet(16, 0, 2);
    QCOMPARE(listOf(sheets[0].spineDepth), (QList<int>{1, 1, 0, 0}));
    QCOMPARE(listOf(sheets[0].headDepth), (QList<int>{0, 0, 0, 0}));
    // The quarto nested inside lies inside both.
    QCOMPARE(listOf(sheets[1].spineDepth), (QList<int>{3, 3, 2, 2}));
    // Each a signature of its own: the creep starts again.
    sheets = imposeBooklet(16, 1, 2);
    QCOMPARE(listOf(sheets[1].spineDepth), (QList<int>{1, 1, 0, 0}));
    // An octavo: four layers at the spine, two at the head, where leaves 2 and 3 lie inside
    // 1 and 4, and 6 and 7 inside 5 and 8.
    sheets = imposeBooklet(16, 0, 3);
    QCOMPARE(listOf(sheets[0].spineDepth), (QList<int>{2, 2, 3, 3, 1, 1, 0, 0}));
    QCOMPARE(listOf(sheets[0].headDepth), (QList<int>{1, 1, 0, 0, 1, 1, 0, 0}));
    // Bound at the right, mirrored with the pages.
    sheets = imposeBooklet(16, 0, 3, BindingEdge::Right);
    QCOMPARE(listOf(sheets[0].spineDepth), (QList<int>{3, 3, 2, 2, 0, 0, 1, 1}));
    QCOMPARE(listOf(sheets[0].headDepth), (QList<int>{0, 0, 1, 1, 0, 0, 1, 1}));
    // A folio's leaves lie as deep as its sheet.
    sheets = imposeBooklet(12, 0, 1);
    for (const BookletSheet &sheet : sheets) {
        QCOMPARE(listOf(sheet.spineDepth), (QList<int>{sheet.depth, sheet.depth}));
        QCOMPARE(listOf(sheet.headDepth), (QList<int>{0, 0}));
    }
}

void TestBooklet::creepGrowsSheetBySheet()
{
    const double t = mmToPt(0.1);
    QCOMPARE(bookletCreep(0, t), 0.0);
    QVERIFY(near(bookletCreep(1, t), t));
    QVERIFY(near(bookletCreep(7, t), 7 * t));
    QCOMPARE(bookletCreep(5, 0.0), 0.0);

    BookletSpec saddle = a4Spec(10.0);
    saddle.paperThickness = t;
    const BookletPlan plan = planBooklet(saddle, 16, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.sheetCount(), 4);
    QCOMPARE(plan.signatureCount(), 1);
    for (const BookletSheet &sheet : plan.sheets) {
        QVERIFY(near(plan.spineCreep(sheet, 0), sheet.depth * t));
        QVERIFY(near(plan.spineCreep(sheet, 1), sheet.depth * t));
        QCOMPARE(plan.headCreep(sheet, 0), 0.0);
    }
    QVERIFY(near(plan.largestCreep(), 3 * t));

    BookletSpec signatures = saddle;
    signatures.binding = Binding::Signatures;
    signatures.sheetsPerSignature = 2;
    const BookletPlan sewn = planBooklet(signatures, 16, kA5);
    QCOMPARE(sewn.signatureCount(), 2);
    QVERIFY(near(sewn.largestCreep(), t));
    // The setting matters only for signatures.
    saddle.sheetsPerSignature = 2;
    QCOMPARE(planBooklet(saddle, 16, kA5).signatureCount(), 1);
}

void TestBooklet::flipTurnsTheSheetAboutItsFold()
{
    const QSizeF across = a4().transposed();
    QCOMPARE(bookletFlip(across), DuplexFlip::ShortEdge);
    QCOMPARE(bookletFlip(a4()), DuplexFlip::LongEdge);
    for (QSizeF size : {across, a4()})
        QVERIFY(turnsSideways(size, bookletFlip(size)));
}

void TestBooklet::pagesFillHalfTheSheet()
{
    // A5 pages on A4 without margins print at their size, side by side on a landscape sheet.
    BookletPlan plan = planBooklet(a4Spec(), 8, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Landscape);
    QCOMPARE(plan.sheetSize, a4().transposed());
    QVERIFY(std::abs(plan.pageSize.width() - mmToPt(148.5)) < 0.01);
    QVERIFY(std::abs(plan.pageSize.height() - mmToPt(210.0)) < 0.01);
    QCOMPARE(plan.pageCount(), 8);
    QCOMPARE(plan.blankPages(), 0);
    QCOMPARE(plan.flip(), DuplexFlip::ShortEdge);
    QCOMPARE(plan.columns, 2);
    QCOMPARE(plan.rows, 1);
    QVERIFY(near(plan.foldedSize().width(), a4().height() / 2.0));
    QVERIFY(!plan.ownPageSize);

    // Margins on the outer edges only: 190 mm high leaves 134.35 mm across.
    plan = planBooklet(a4Spec(10.0), 6, kA5);
    QVERIFY(std::abs(plan.pageSize.height() - mmToPt(190.0)) < 0.01);
    QVERIFY(std::abs(plan.pageSize.width() - mmToPt(190.0) * kA5) < 0.01);
    QCOMPARE(plan.pageCount(), 8);
    QCOMPARE(plan.blankPages(), 2);
    QCOMPARE(plan.givenPages, 6);

    // A bleed stays inside the margins too, except at the fold.
    BookletSpec bleeding = a4Spec(5.0);
    bleeding.bleed = mmToPt(3.0);
    plan = planBooklet(bleeding, 4, 0.5);
    // Pages half as wide as tall: 210 - 2 × 8 = 194 mm down allows 97 mm across.
    QVERIFY(std::abs(plan.pageSize.height() - mmToPt(194.0)) < 0.01);
    QVERIFY(std::abs(plan.pageSize.width() - mmToPt(97.0)) < 0.01);

    // Wider pages are limited by the half's width: 148.5 - 5 - 3 = 140.5 mm.
    plan = planBooklet(bleeding, 4, 1.0);
    QVERIFY(std::abs(plan.pageSize.width() - mmToPt(140.5)) < 0.01);

    // The wider of the left and right margins keeps both pages alike.
    BookletSpec uneven = a4Spec();
    uneven.margins = QMarginsF(mmToPt(4.0), 0.0, mmToPt(12.0), 0.0);
    plan = planBooklet(uneven, 4, 1.0);
    QVERIFY(std::abs(plan.pageSize.width() - mmToPt(136.5)) < 0.01);
}

void TestBooklet::autoOrientationPrintsLargerPages()
{
    // A5 pages are larger on a landscape sheet, very tall ones on an upright one.
    QCOMPARE(planBooklet(a4Spec(10.0), 4, kA5).orientation, Orientation::Landscape);
    QCOMPARE(planBooklet(a4Spec(10.0), 4, 1.5).orientation, Orientation::Landscape);
    const BookletPlan tall = planBooklet(a4Spec(10.0), 4, 0.3);
    QCOMPARE(tall.orientation, Orientation::Portrait);
    QCOMPARE(tall.flip(), DuplexFlip::LongEdge);
    // As asked.
    BookletSpec upright = a4Spec(10.0);
    upright.orientation = OrientationMode::Portrait;
    const BookletPlan forced = planBooklet(upright, 4, kA5);
    QCOMPARE(forced.orientation, Orientation::Portrait);
    QCOMPARE(forced.sheetSize, a4());
}

void TestBooklet::refusesWhatCannotWork()
{
    QVERIFY(!planBooklet(a4Spec(), 0, kA5).isValid());
    QVERIFY(!planBooklet(a4Spec(), 4, 0.0).isValid());
    QVERIFY(!planBooklet(a4Spec(), 4, std::nan("")).isValid());
    QVERIFY(!planBooklet(a4Spec(150.0), 4, kA5).isValid());

    BookletSpec bad = a4Spec();
    bad.bleed = -1.0;
    QVERIFY(!planBooklet(bad, 4, kA5).isValid());
    bad = a4Spec();
    bad.paperThickness = -0.1;
    QVERIFY(!planBooklet(bad, 4, kA5).isValid());
    bad = a4Spec();
    bad.binding = Binding::Signatures;
    bad.sheetsPerSignature = 0;
    QVERIFY(!planBooklet(bad, 4, kA5).isValid());

    // Creep that hides half the innermost pages in the fold: 1 mm paper, 80 sheets.
    BookletSpec thick = a4Spec();
    thick.paperThickness = mmToPt(1.0);
    QVERIFY(planBooklet(thick, 4 * 74, kA5).isValid());
    const BookletPlan tooThick = planBooklet(thick, 4 * 80, kA5);
    QVERIFY(!tooThick.isValid());
    QVERIFY(tooThick.error.contains(QStringLiteral("creep")));
    // Signatures fold one at a time.
    thick.binding = Binding::Signatures;
    QVERIFY(planBooklet(thick, 4 * 80, kA5).isValid());

    const Layout layout = bookletLayout(planBooklet(a4Spec(), 4, kA5), {});
    QVERIFY(!layout.isValid());
    QVERIFY(!bookletLayout(tooThick, pageImages(4)).isValid());
}

void TestBooklet::pagesLieAgainstTheFold()
{
    const BookletPlan plan = planBooklet(a4Spec(), 8, kA5);
    const Layout layout = bookletLayout(plan, pageImages(8), MarkOptions::none());
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    // Each sheet followed by its back, for printing on both sides.
    QCOMPARE(layout.sheetCount(), 4);
    QCOMPARE(layout.duplex, std::optional(DuplexFlip::ShortEdge));
    const double width = plan.sheetSize.width();
    const double height = plan.sheetSize.height();
    const double fold = width / 2.0;
    const QRectF left(0.0, 0.0, fold, height);
    const QRectF right(fold, 0.0, width - fold, height);
    // Pages 8 and 1 outside the outer sheet, 2 and 7 inside it; 6 and 3, 4 and 5 on the next.
    const int expected[4][2] = {{7, 0}, {1, 6}, {5, 2}, {3, 4}};
    for (int i = 0; i < 4; ++i) {
        const Sheet &sheet = layout.sheets[static_cast<size_t>(i)];
        QCOMPARE(sheet.back, i % 2 == 1);
        QCOMPARE(sheet.size, plan.sheetSize);
        QCOMPARE(sheet.placements.size(), size_t(2));
        const Placement *l = placementOf(sheet, expected[i][0]);
        const Placement *r = placementOf(sheet, expected[i][1]);
        QVERIFY(l && r);
        // A page of the size of half the sheet fills it, the whole picture at its size.
        QVERIFY(std::abs(l->trim.left() - left.left()) < 0.01);
        QVERIFY(std::abs(l->trim.right() - left.right()) < 0.01);
        QVERIFY(std::abs(r->trim.left() - right.left()) < 0.01);
        QVERIFY(std::abs(r->trim.right() - right.right()) < 0.01);
        QVERIFY(near(l->source, QRectF(0.0, 0.0, 1.0, 1.0)));
        QVERIFY(near(r->source, QRectF(0.0, 0.0, 1.0, 1.0)));
        QCOMPARE(sheet.trimBox, l->trim.united(r->trim));
    }
}

void TestBooklet::backPagesLieBehindTheirFronts_data()
{
    QTest::addColumn<int>("orientation");
    QTest::addColumn<double>("thickness");
    QTest::addColumn<int>("folds");
    QTest::addColumn<bool>("rightToLeft");
    QTest::newRow("landscape") << static_cast<int>(OrientationMode::Landscape) << 0.0 << 1
                               << false;
    QTest::newRow("landscape, creep") << static_cast<int>(OrientationMode::Landscape) << 0.3
                                      << 1 << false;
    QTest::newRow("upright, creep") << static_cast<int>(OrientationMode::Portrait) << 0.2 << 1
                                    << false;
    QTest::newRow("quarto, creep") << static_cast<int>(OrientationMode::Portrait) << 0.2 << 2
                                   << false;
    QTest::newRow("quarto across, right") << static_cast<int>(OrientationMode::Landscape) << 0.1
                                          << 2 << true;
    QTest::newRow("octavo, creep") << static_cast<int>(OrientationMode::Landscape) << 0.1 << 3
                                   << false;
    QTest::newRow("octavo, right") << static_cast<int>(OrientationMode::Landscape) << 0.0 << 3
                                   << true;
}

void TestBooklet::backPagesLieBehindTheirFronts()
{
    QFETCH(int, orientation);
    QFETCH(double, thickness);
    QFETCH(int, folds);
    QFETCH(bool, rightToLeft);
    BookletSpec booklet = a4Spec(folds == 1 ? 12.0 : 5.0);
    booklet.orientation = static_cast<OrientationMode>(orientation);
    booklet.paperThickness = mmToPt(thickness);
    booklet.bleed = mmToPt(2.0);
    booklet.folds = folds;
    booklet.edge = rightToLeft ? BindingEdge::Right : BindingEdge::Left;
    const int pages = 4 * pagesPerSheet(folds);
    const BookletPlan plan = planBooklet(booklet, pages, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    MarkOptions marks;
    marks.registrationMarks = true;
    const Layout layout = bookletLayout(plan, pageImages(pages), marks);
    QCOMPARE(layout.sheetCount(), 8);
    QVERIFY(layout.duplex);
    const DuplexFlip flip = *layout.duplex;
    QVERIFY(turnsSideways(plan.sheetSize, flip));
    for (size_t i = 0; i < plan.sheets.size(); ++i) {
        const BookletSheet &sheet = plan.sheets[i];
        const Sheet &front = layout.sheets[2 * i];
        const Sheet &back = layout.sheets[2 * i + 1];
        QVERIFY(!front.back);
        QVERIFY(back.back);
        // Each page of the back is the one before or after the page of the front it backs,
        // and lies right behind it, turned as it is: held against the light they cover each
        // other.
        for (int cell = 0; cell < plan.columns * plan.rows; ++cell) {
            const int row = cell / plan.columns;
            const int outside = sheet.front[static_cast<size_t>(cell)];
            const int inside = sheet.back[static_cast<size_t>(
                row * plan.columns + plan.columns - 1 - cell % plan.columns)];
            QCOMPARE(std::abs(inside - outside), 1);
            const Placement *p = placementOf(front, outside);
            const Placement *q = placementOf(back, inside);
            QVERIFY(p && q);
            QVERIFY(near(q->trim, behind(p->trim, plan.sheetSize, flip)));
            QVERIFY(near(q->drawn(), behind(p->drawn(), plan.sheetSize, flip)));
            QCOMPARE(q->quarterTurns, p->quarterTurns);
            QCOMPARE(q->quarterTurns, plan.rows == 2 && row == 0 ? 2 : 0);
        }
        // So do the marks and the page boxes.
        QVERIFY(near(back.trimBox, behind(front.trimBox, plan.sheetSize, flip)));
        QCOMPARE(back.cropMarks.size(), front.cropMarks.size());
        QCOMPARE(back.registrationMarks.size(), front.registrationMarks.size());
        QVERIFY(back.guides.empty());
    }
}

void TestBooklet::creepMovesInnerPagesTowardTheFold()
{
    BookletSpec booklet = a4Spec(10.0);
    const double t = mmToPt(0.25);
    booklet.paperThickness = t;
    const BookletPlan plan = planBooklet(booklet, 16, kA5);
    const Layout layout = bookletLayout(plan, pageImages(16));
    const double fold = plan.sheetSize.width() / 2.0;
    const double w = plan.pageSize.width();
    const int sheets = plan.sheetCount();
    std::vector<double> faceFromSpine;
    for (int i = 0; i < sheets; ++i) {
        const BookletSheet &sheet = plan.sheets[static_cast<size_t>(i)];
        const double creep = i * t;
        const Sheet &front = layout.sheets[static_cast<size_t>(2 * i)];
        const Placement *left = placementOf(front, sheet.front[0]);
        const Placement *right = placementOf(front, sheet.front[1]);
        QVERIFY(left && right);
        // Moved toward the fold by the creep and cut off there.
        QVERIFY(near(left->trim.left(), fold - w + creep));
        QVERIFY(near(left->trim.right(), fold));
        QVERIFY(near(right->trim.left(), fold));
        QVERIFY(near(right->trim.right(), fold + w - creep));
        // What passes the fold is the side of the page that faces it.
        QVERIFY(near(left->source.left(), 0.0));
        QVERIFY(near(left->source.width(), (w - creep) / w));
        QVERIFY(near(right->source.left(), creep / w));
        QVERIFY(near(right->source.right(), 1.0));
        // The crop marks and the trim box move with the pages.
        QVERIFY(near(front.trimBox.left(), fold - w + creep));
        QVERIFY(near(front.trimBox.right(), fold + w - creep));
        // The pages fill the height inside the margins: marks beside them only.
        QCOMPARE(front.cropMarks.size(), size_t(4));
        for (const QLineF &mark : front.cropMarks) {
            QVERIFY(near(mark.y1(), mark.y2()));
            QVERIFY(near(std::max(mark.x1(), mark.x2()), front.trimBox.left() - kCropMarkOffset)
                    || near(std::min(mark.x1(), mark.x2()),
                            front.trimBox.right() + kCropMarkOffset));
        }
        // Folded, a sheet with n sheets inside it reaches n thicknesses less far from the
        // spine; every face edge then lies as far from the spine as the outermost one's.
        const int inside = sheets - 1 - sheet.depth;
        faceFromSpine.push_back(right->trim.right() - fold - inside * t);
    }
    for (double face : faceFromSpine)
        QVERIFY(near(face, faceFromSpine.front()));
    QVERIFY(near(faceFromSpine.front(), w - (sheets - 1) * t));
}

void TestBooklet::creepStartsAgainInEverySignature()
{
    BookletSpec booklet = a4Spec(10.0);
    booklet.binding = Binding::Signatures;
    booklet.sheetsPerSignature = 2;
    booklet.paperThickness = mmToPt(0.5);
    const BookletPlan plan = planBooklet(booklet, 16, kA5);
    const Layout layout = bookletLayout(plan, pageImages(16));
    const double fold = plan.sheetSize.width() / 2.0;
    const double w = plan.pageSize.width();
    const double creeps[] = {0.0, mmToPt(0.5), 0.0, mmToPt(0.5)};
    for (size_t i = 0; i < 4; ++i) {
        const Placement *right = placementOf(layout.sheets[2 * i], plan.sheets[i].front[1]);
        QVERIFY(right);
        QVERIFY(near(right->trim.right(), fold + w - creeps[i]));
    }
}

void TestBooklet::bleedsOnOuterEdgesOnly()
{
    BookletSpec booklet = a4Spec(10.0);
    booklet.bleed = mmToPt(3.0);
    const BookletPlan plan = planBooklet(booklet, 4, kA5);
    const Layout layout = bookletLayout(plan, pageImages(4));
    const Sheet &front = layout.sheets[0];
    const double b = mmToPt(3.0);
    const Placement *left = placementOf(front, 3);
    const Placement *right = placementOf(front, 0);
    QVERIFY(left && right);
    QVERIFY(near(left->bleed.left(), b));
    QVERIFY(near(left->bleed.top(), b));
    QVERIFY(near(left->bleed.bottom(), b));
    QCOMPARE(left->bleed.right(), 0.0);
    QCOMPARE(right->bleed.left(), 0.0);
    QVERIFY(near(right->bleed.right(), b));
    QVERIFY(near(front.bleedBox, front.trimBox.marginsAdded(QMarginsF(b, b, b, b))));
    // The bleed comes from beyond the picture, which is enlarged just enough to cover it.
    QVERIFY(right->source.width() < 1.0);
    // The bleed stays inside the margins.
    QVERIFY(front.bleedBox.top() >= mmToPt(10.0) - kTolerance);
    QVERIFY(front.bleedBox.right() <= plan.sheetSize.width() - mmToPt(10.0) + kTolerance);
}

void TestBooklet::marksGoRoundBothPages()
{
    BookletSpec booklet = a4Spec(15.0);
    booklet.bleed = mmToPt(2.0);
    MarkOptions marks;
    marks.registrationMarks = true;
    // Room for the marks beside pages that fill their half otherwise.
    booklet.markRoom = bookletMarkRoom(marks);
    QVERIFY(std::abs(booklet.markRoom - mmToPt(6.5)) < 0.01);
    QCOMPARE(bookletMarkRoom(MarkOptions::none()), 0.0);
    const BookletPlan plan = planBooklet(booklet, 4, 1.0);
    QVERIFY(std::abs(plan.pageSize.width() - mmToPt(148.5 - 15.0 - 2.0 - 6.5)) < 0.01);
    const Layout layout = bookletLayout(plan, pageImages(4, QSizeF(1000.0, 1000.0)), marks);
    const Sheet &front = layout.sheets[0];
    // Two at each corner of the two pages as one piece, none at the fold.
    QCOMPARE(front.cropMarks.size(), size_t(8));
    const double fold = plan.sheetSize.width() / 2.0;
    for (const QLineF &mark : front.cropMarks)
        QVERIFY(std::abs(mark.x1() - fold) > 1.0 || std::abs(mark.x2() - fold) > 1.0);
    QCOMPARE(front.registrationMarks.size(), size_t(4));
    // Fold marks in line with the fold, beyond the bleed above and below.
    QCOMPARE(front.guides.size(), size_t(2));
    for (const QLineF &mark : front.guides) {
        QVERIFY(near(mark.x1(), fold));
        QVERIFY(near(mark.x2(), fold));
        QVERIFY(std::max(mark.y1(), mark.y2()) <= front.bleedBox.top() + kTolerance
                || std::min(mark.y1(), mark.y2()) >= front.bleedBox.bottom() - kTolerance);
        QVERIFY(std::min(mark.y1(), mark.y2()) >= mmToPt(15.0) - kTolerance);
        QVERIFY(std::max(mark.y1(), mark.y2())
                <= plan.sheetSize.height() - mmToPt(15.0) + kTolerance);
    }
    // The back repeats the marks for cutting, not those for folding.
    QCOMPARE(layout.sheets[1].cropMarks.size(), size_t(8));
    QVERIFY(layout.sheets[1].guides.empty());

    // No marks, and no room for them.
    const Layout bare =
        bookletLayout(plan, pageImages(4, QSizeF(1000.0, 1000.0)), MarkOptions::none());
    QVERIFY(bare.sheets[0].cropMarks.empty());
    QVERIFY(bare.sheets[0].guides.empty());
    QVERIFY(bare.sheets[0].registrationMarks.empty());
    // Pages as large as the margins allow, without room for the marks.
    const Layout tight = bookletLayout(planBooklet(a4Spec(), 4, kA5), pageImages(4), marks);
    QVERIFY(tight.sheets[0].cropMarks.empty());
    QVERIFY(tight.sheets[0].guides.empty());
    QVERIFY(!tight.sheets[0].trimBox.isEmpty());
}

void TestBooklet::pageOfAnotherShapeLeavesPaper()
{
    std::vector<GridImage> images = pageImages(4);
    images[2].size = QSizeF(2100.0, 1485.0); // lying across
    images[3].size = QSizeF(1481.0, 2100.0); // as good as A5
    BookletSpec booklet = a4Spec(10.0);
    booklet.bleed = mmToPt(3.0);
    const BookletPlan plan = planBooklet(booklet, 4, kA5);
    QCOMPARE(pagesOfAnotherShape(plan, images), std::vector<int>{2});
    const Layout layout = bookletLayout(plan, images);
    // Page 3, inside on the right: as wide as the page, centred from top to bottom.
    const Placement *across = placementOf(layout.sheets[1], 2);
    QVERIFY(across);
    const double top = layout.sheets[1].trimBox.top();
    const double bottom = layout.sheets[1].trimBox.bottom();
    QVERIFY(across->trim.top() > top + 1.0);
    QVERIFY(near(across->trim.top() - top, bottom - across->trim.bottom()));
    QVERIFY(near(across->trim.width(), plan.pageSize.width()));
    // It bleeds where it reaches the edge of the page, not where paper is beside it.
    QCOMPARE(across->bleed.top(), 0.0);
    QCOMPARE(across->bleed.bottom(), 0.0);
    QCOMPARE(across->bleed.left(), 0.0); // at the fold
    QVERIFY(near(across->bleed.right(), mmToPt(3.0)));
    // Pages without a size are not counted.
    images[2].size = QSizeF();
    QVERIFY(pagesOfAnotherShape(plan, images).empty());
}

void TestBooklet::unreadablePageStaysBlank()
{
    std::vector<GridImage> images = pageImages(3);
    images[1].size = QSizeF();
    const BookletPlan plan = planBooklet(a4Spec(), 3, kA5);
    QCOMPARE(plan.blankPages(), 1);
    const Layout layout = bookletLayout(plan, images);
    QVERIFY(layout.isValid());
    QCOMPARE(layout.sheetCount(), 2);
    // Outside: the last page and the first; inside: page 2, which cannot be read, and the
    // blank before the last.
    QCOMPARE(layout.sheets[0].placements.size(), size_t(2));
    QVERIFY(placementOf(layout.sheets[0], 2));
    QVERIFY(placementOf(layout.sheets[0], 0));
    QVERIFY(layout.sheets[1].placements.empty());
    QVERIFY(!layout.sheets[1].trimBox.isEmpty());
}

void TestBooklet::turnedPagesKeepTheirTurns()
{
    std::vector<GridImage> images = pageImages(4);
    images[0].size = QSizeF(2100.0, 1485.0);
    images[0].adjust.quarterTurns = 1; // upright after the turn
    const BookletPlan plan = planBooklet(a4Spec(), 4, kA5);
    QVERIFY(pagesOfAnotherShape(plan, images).empty());
    const Layout layout = bookletLayout(plan, images);
    const Placement *first = placementOf(layout.sheets[0], 0);
    QVERIFY(first);
    QCOMPARE(first->quarterTurns, 1);
    QVERIFY(std::abs(first->trim.width() - plan.pageSize.width()) < 0.01);
}

void TestBooklet::rightToLeftMirrorsTheSheets()
{
    // A folio of four pages bound at the right: the front cover on the left of the fold.
    BookletSpec booklet = a4Spec();
    booklet.edge = BindingEdge::Right;
    const BookletPlan plan = planBooklet(booklet, 4, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.edge, BindingEdge::Right);
    const Layout layout = bookletLayout(plan, pageImages(4), MarkOptions::none());
    const double fold = plan.sheetSize.width() / 2.0;
    QCOMPARE(layout.sheets[0].placements.size(), size_t(2));
    QVERIFY(placementOf(layout.sheets[0], 0)->trim.right() <= fold + kTolerance);
    QVERIFY(placementOf(layout.sheets[0], 3)->trim.left() >= fold - kTolerance);
    // Inside, page 2 on the right and page 3 on the left, as the pages run right to left.
    QVERIFY(placementOf(layout.sheets[1], 1)->trim.left() >= fold - kTolerance);
    QVERIFY(placementOf(layout.sheets[1], 2)->trim.right() <= fold + kTolerance);

    // Any booklet bound at the right is the mirror image of the one bound at the left, creep,
    // bleed and marks included.
    for (int folds = kMinFolds; folds <= kMaxFolds; ++folds) {
        BookletSpec left = a4Spec(8.0);
        left.folds = folds;
        left.bleed = mmToPt(1.0);
        left.paperThickness = mmToPt(0.2);
        BookletSpec right = left;
        right.edge = BindingEdge::Right;
        const int pages = 2 * pagesPerSheet(folds) - 3;
        const BookletPlan a = planBooklet(left, pages, kA5);
        const BookletPlan b = planBooklet(right, pages, kA5);
        QVERIFY2(a.isValid() && b.isValid(), qPrintable(a.error + b.error));
        MarkOptions marks;
        marks.registrationMarks = true;
        const Layout ltr = bookletLayout(a, pageImages(pages), marks);
        const Layout rtl = bookletLayout(b, pageImages(pages), marks);
        QCOMPARE(rtl.sheetCount(), ltr.sheetCount());
        const double width = a.sheetSize.width();
        const auto mirrored = [width](const QRectF &rect) {
            return QRectF(width - rect.right(), rect.top(), rect.width(), rect.height());
        };
        for (int i = 0; i < ltr.sheetCount(); ++i) {
            const Sheet &l = ltr.sheets[static_cast<size_t>(i)];
            const Sheet &r = rtl.sheets[static_cast<size_t>(i)];
            QCOMPARE(r.placements.size(), l.placements.size());
            for (const Placement &p : l.placements) {
                const Placement *q = placementOf(r, p.image);
                QVERIFY(q);
                QVERIFY(near(q->trim, mirrored(p.trim)));
                QVERIFY(near(q->bleed.left(), p.bleed.right()));
                QVERIFY(near(q->bleed.top(), p.bleed.top()));
                QCOMPARE(q->quarterTurns, p.quarterTurns);
            }
            QVERIFY(near(r.trimBox, mirrored(l.trimBox)));
            QCOMPARE(r.cropMarks.size(), l.cropMarks.size());
            QCOMPARE(r.guides.size(), l.guides.size());
        }
    }
}

void TestBooklet::quartoPagesHeadsToHeads()
{
    // Eight A6 pages on A4 folded twice: four to each side of an upright sheet, as large as
    // its quarters without margins, the top row upside down with its heads at the head fold.
    BookletSpec booklet = a4Spec();
    booklet.folds = 2;
    const BookletPlan plan = planBooklet(booklet, 8, 105.0 / 148.5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Portrait);
    QCOMPARE(plan.columns, 2);
    QCOMPARE(plan.rows, 2);
    QCOMPARE(plan.sheetCount(), 1);
    QCOMPARE(plan.flip(), DuplexFlip::LongEdge);
    const double w = mmToPt(105.0);
    const double h = mmToPt(148.5);
    QVERIFY(near(plan.foldedSize().width(), w));
    QVERIFY(near(plan.foldedSize().height(), h));
    QVERIFY(std::abs(plan.pageSize.width() - w) < 0.01);
    QVERIFY(std::abs(plan.pageSize.height() - h) < 0.01);
    QCOMPARE(plan.headTrim, 0.0);

    const Layout layout =
        bookletLayout(plan, pageImages(8, QSizeF(1050.0, 1485.0)), MarkOptions::none());
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(layout.duplex, std::optional(DuplexFlip::LongEdge));
    // Front: 5 4 upside down over 8 1; back: 3 6 upside down over 2 7.
    const int images[2][4] = {{4, 3, 7, 0}, {2, 5, 1, 6}};
    for (int side = 0; side < 2; ++side) {
        const Sheet &sheet = layout.sheets[static_cast<size_t>(side)];
        QCOMPARE(sheet.placements.size(), size_t(4));
        for (int cell = 0; cell < 4; ++cell) {
            const Placement *page = placementOf(sheet, images[side][cell]);
            QVERIFY(page);
            const QRectF quarter((cell % 2) * w, (cell / 2) * h, w, h);
            QVERIFY(std::abs(page->trim.left() - quarter.left()) < 0.01);
            QVERIFY(std::abs(page->trim.top() - quarter.top()) < 0.01);
            QVERIFY(std::abs(page->trim.right() - quarter.right()) < 0.01);
            QVERIFY(std::abs(page->trim.bottom() - quarter.bottom()) < 0.01);
            QCOMPARE(page->quarterTurns, cell < 2 ? 2 : 0);
            QVERIFY(near(page->source, QRectF(0.0, 0.0, 1.0, 1.0)));
        }
        QVERIFY(near(sheet.trimBox, QRectF(QPointF(), plan.sheetSize)));
    }
    // A page turned by itself turns upside down with its row.
    std::vector<GridImage> turned = pageImages(8, QSizeF(1050.0, 1485.0));
    turned[4].size = QSizeF(1485.0, 1050.0);
    turned[4].adjust.quarterTurns = 3;
    const Layout withTurn = bookletLayout(plan, turned, MarkOptions::none());
    QCOMPARE(placementOf(withTurn.sheets[0], 4)->quarterTurns, 1);
}

void TestBooklet::ownPageSizeAgainstTheSpine()
{
    // A6 pages folded once: the sheet lying across, whose halves have their shape, the pages
    // against the fold and centred between the margins.
    BookletSpec booklet = a4Spec(10.0);
    booklet.pageSize = QSizeF(mmToPt(105.0), mmToPt(148.0));
    BookletPlan plan = planBooklet(booklet, 4, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(plan.ownPageSize);
    QCOMPARE(plan.orientation, Orientation::Landscape);
    QCOMPARE(plan.pageSize, booklet.pageSize);
    Layout layout = bookletLayout(plan, pageImages(4, QSizeF(1050.0, 1480.0)),
                                  MarkOptions::none());
    const double fold = plan.sheetSize.width() / 2.0;
    const Placement *last = placementOf(layout.sheets[0], 3);
    const Placement *first = placementOf(layout.sheets[0], 0);
    QVERIFY(last && first);
    QVERIFY(near(last->trim, QRectF(fold - mmToPt(105.0), mmToPt(31.0), mmToPt(105.0),
                                    mmToPt(148.0))));
    QVERIFY(near(first->trim, QRectF(fold, mmToPt(31.0), mmToPt(105.0), mmToPt(148.0))));
    QVERIFY(pagesOfAnotherShape(plan, pageImages(4, QSizeF(1050.0, 1480.0))).empty());

    // Without margins either orientation holds A6 pages; the one whose halves have their
    // shape leaves the least paper beside them.
    booklet = a4Spec();
    booklet.pageSize = QSizeF(mmToPt(105.0), mmToPt(148.0));
    QCOMPARE(planBooklet(booklet, 4, kA5).orientation, Orientation::Landscape);
    // The size turns to match pages lying across, which an upright sheet's halves hold.
    plan = planBooklet(booklet, 4, 1.0 / kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.pageSize, booklet.pageSize.transposed());
    QCOMPARE(plan.orientation, Orientation::Landscape);
    booklet.orientation = OrientationMode::Portrait;
    QVERIFY(planBooklet(booklet, 4, kA5).isValid());

    // Folded twice, pages of 100 × 140 mm in quarters of 105 × 148.5 mm: against the spine,
    // their heads 4.25 mm from the head fold.
    booklet = a4Spec();
    booklet.folds = 2;
    booklet.pageSize = QSizeF(mmToPt(100.0), mmToPt(140.0));
    plan = planBooklet(booklet, 8, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Portrait);
    QVERIFY(near(plan.headTrim, mmToPt(4.25)));
    layout = bookletLayout(plan, pageImages(8, QSizeF(1000.0, 1400.0)), MarkOptions::none());
    const Sheet &front = layout.sheets[0];
    const auto mm = [](double x, double y, double width, double height) {
        return QRectF(mmToPt(x), mmToPt(y), mmToPt(width), mmToPt(height));
    };
    QVERIFY(near(placementOf(front, 4)->trim, mm(5.0, 4.25, 100.0, 140.0)));
    QVERIFY(near(placementOf(front, 3)->trim, mm(105.0, 4.25, 100.0, 140.0)));
    QVERIFY(near(placementOf(front, 7)->trim, mm(5.0, 152.75, 100.0, 140.0)));
    QVERIFY(near(placementOf(front, 0)->trim, mm(105.0, 152.75, 100.0, 140.0)));
    QVERIFY(near(front.trimBox, mm(5.0, 4.25, 200.0, 288.5)));
}

void TestBooklet::ownPageSizeMustFit()
{
    // A5 pages do not fit a quarter of A4 either way.
    BookletSpec booklet = a4Spec();
    booklet.folds = 2;
    booklet.pageSize = QSizeF(mmToPt(148.0), mmToPt(210.0));
    BookletPlan plan = planBooklet(booklet, 8, kA5);
    QVERIFY(!plan.isValid());
    QVERIFY2(plan.error.contains(QStringLiteral("larger than the folded sheet")),
             qPrintable(plan.error));

    // A6 pages fill the half of an upright sheet, which leaves no room for its margins.
    booklet = a4Spec(10.0);
    booklet.orientation = OrientationMode::Portrait;
    booklet.pageSize = QSizeF(mmToPt(105.0), mmToPt(148.0));
    plan = planBooklet(booklet, 4, kA5);
    QVERIFY(!plan.isValid());
    QVERIFY2(plan.error.contains(QStringLiteral("inside the margins")), qPrintable(plan.error));
    booklet.bleed = mmToPt(2.0);
    QVERIFY(planBooklet(booklet, 4, kA5).error.contains(QStringLiteral("bleed")));

    // A5 pages fill the halves of A4 without margins: marks find no room, and make do.
    booklet = a4Spec();
    booklet.pageSize = QSizeF(mmToPt(148.0), mmToPt(210.0));
    MarkOptions marks;
    booklet.markRoom = bookletMarkRoom(marks);
    plan = planBooklet(booklet, 4, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    const Layout layout = bookletLayout(plan, pageImages(4), marks);
    QVERIFY(layout.isValid());
    QVERIFY(layout.sheets[0].cropMarks.size() < 8);

    // No such folds, no such size.
    booklet = a4Spec();
    booklet.folds = 0;
    QVERIFY(!planBooklet(booklet, 4, kA5).isValid());
    booklet.folds = 4;
    QVERIFY(!planBooklet(booklet, 4, kA5).isValid());
    booklet.folds = 1;
    booklet.pageSize = QSizeF(std::nan(""), mmToPt(100.0));
    QVERIFY(!planBooklet(booklet, 4, kA5).isValid());
}

void TestBooklet::headTrimLeavesRoomAtTheFeet()
{
    // Pages of 90 × 130 mm in quarters of 148.5 mm: centred, 9.25 mm from the head fold, would
    // leave their feet 9.25 mm from the sheet's edge, inside its 10 mm margin.
    BookletSpec booklet = a4Spec(10.0);
    booklet.folds = 2;
    booklet.pageSize = QSizeF(mmToPt(90.0), mmToPt(130.0));
    BookletPlan plan = planBooklet(booklet, 8, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(near(plan.headTrim, mmToPt(8.5)));
    // With room for crop marks at the feet: 6.5 mm more.
    booklet.markRoom = bookletMarkRoom(MarkOptions());
    plan = planBooklet(booklet, 8, kA5);
    QVERIFY(std::abs(plan.headTrim - mmToPt(2.0)) < 0.01);
    // A bleed keeps its own width from the fold, where the marks no longer fit.
    booklet.bleed = mmToPt(3.0);
    plan = planBooklet(booklet, 8, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(std::abs(plan.headTrim - mmToPt(5.5)) < 0.01);
    // Tall pages as large as fit lie just the bleed from the head fold.
    booklet.pageSize = QSizeF();
    plan = planBooklet(booklet, 8, 0.5);
    QVERIFY(near(plan.headTrim, mmToPt(3.0)));
    // A quarter holds 148.5 mm: 3 mm of bleed, the page, 3 mm of bleed, 6.5 mm for the marks
    // and the margin of 10 mm.
    QVERIFY(std::abs(plan.pageSize.height() - mmToPt(126.0)) < 0.01);
    // The heads bleed up to the fold.
    const Layout layout =
        bookletLayout(plan, pageImages(8, QSizeF(500.0, 1000.0)), MarkOptions::none());
    const Placement *top = placementOf(layout.sheets[0], 4);
    const Placement *bottom = placementOf(layout.sheets[0], 7);
    QVERIFY(top && bottom);
    QVERIFY(near(top->bleed.bottom(), mmToPt(3.0)));
    QVERIFY(near(top->drawn().bottom(), plan.sheetSize.height() / 2.0));
    QVERIFY(near(bottom->bleed.top(), mmToPt(3.0)));
    QVERIFY(near(bottom->drawn().top(), plan.sheetSize.height() / 2.0));
}

void TestBooklet::quartoCreepTowardSpineAndHead()
{
    // Two quartos nested: the leaves of each sheet's top row lie inside those of its bottom
    // row, and the inner sheet inside the outer one.
    BookletSpec booklet = a4Spec();
    booklet.folds = 2;
    const double t = mmToPt(0.25);
    booklet.paperThickness = t;
    const BookletPlan plan = planBooklet(booklet, 16, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(near(plan.largestCreep(), 3 * t));
    const Layout layout = bookletLayout(plan, pageImages(16), MarkOptions::none());
    const double w = plan.pageSize.width();
    const double spine = plan.sheetSize.width() / 2.0;
    for (int i = 0; i < plan.sheetCount(); ++i) {
        const BookletSheet &sheet = plan.sheets[static_cast<size_t>(i)];
        const Sheet &front = layout.sheets[static_cast<size_t>(2 * i)];
        for (int cell = 0; cell < 4; ++cell) {
            const double creep = (2 * i + (cell < 2 ? 1 : 0)) * t;
            QVERIFY(near(plan.spineCreep(sheet, cell), creep));
            QCOMPARE(plan.headCreep(sheet, cell), 0.0);
            const Placement *page = placementOf(front, sheet.front[static_cast<size_t>(cell)]);
            QVERIFY(page);
            // Toward the spine and cut off there; the fore-edge comes in.
            if (cell % 2 == 0) {
                QVERIFY(near(page->trim.right(), spine));
                QVERIFY(near(page->trim.left(), spine - w + creep));
            } else {
                QVERIFY(near(page->trim.left(), spine));
                QVERIFY(near(page->trim.right(), spine + w - creep));
            }
        }
    }

    // An octavo's inner leaves at the head move toward it by a thickness.
    booklet.folds = 3;
    booklet.paperThickness = t;
    const BookletPlan octavo = planBooklet(booklet, 16, 74.0 / 105.0);
    QVERIFY2(octavo.isValid(), qPrintable(octavo.error));
    QCOMPARE(octavo.orientation, Orientation::Landscape);
    const Layout folded = bookletLayout(octavo, pageImages(16, QSizeF(740.0, 1050.0)),
                                        MarkOptions::none());
    const BookletSheet &sheet = octavo.sheets.front();
    const double head = octavo.sheetSize.height() / 2.0;
    for (int cell = 0; cell < 8; ++cell) {
        const Placement *page =
            placementOf(folded.sheets.front(), sheet.front[static_cast<size_t>(cell)]);
        QVERIFY(page);
        const double creep = sheet.headDepth[static_cast<size_t>(cell)] * t;
        QVERIFY(near(octavo.headCreep(sheet, cell), creep));
        // The pages fill the height of their parts; moved, they are cut off at the fold.
        if (cell < 4)
            QVERIFY(near(page->trim.top(), octavo.headTrim + creep));
        else
            QVERIFY(near(page->trim.bottom(), octavo.sheetSize.height() - octavo.headTrim
                                                  - creep));
        QVERIFY(cell < 4 ? page->trim.bottom() <= head + kTolerance
                         : page->trim.top() >= head - kTolerance);
    }
}

void TestBooklet::quartoMarksShowEveryCut()
{
    // Pages of 80 × 120 mm folded twice inside margins of 10 mm, with room for the marks at
    // their feet: 12 mm from the head fold.
    BookletSpec booklet = a4Spec(10.0);
    booklet.folds = 2;
    booklet.pageSize = QSizeF(mmToPt(80.0), mmToPt(120.0));
    MarkOptions marks;
    booklet.markRoom = bookletMarkRoom(marks);
    BookletPlan plan = planBooklet(booklet, 8, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(std::abs(plan.headTrim - mmToPt(12.0)) < 0.01);
    Layout layout = bookletLayout(plan, pageImages(8), marks);
    const Sheet &front = layout.sheets[0];
    const QRectF block(QPointF(mmToPt(25.0), mmToPt(16.5)), QPointF(mmToPt(185.0), mmToPt(280.5)));
    QVERIFY(std::abs(front.trimBox.left() - block.left()) < 0.01);
    QVERIFY(std::abs(front.trimBox.top() - block.top()) < 0.01);
    QVERIFY(std::abs(front.trimBox.right() - block.right()) < 0.01);
    QVERIFY(std::abs(front.trimBox.bottom() - block.bottom()) < 0.01);
    // At the fore-edges above and below, at the feet and both sides of the head fold left
    // and right: never at the spine.
    QCOMPARE(front.cropMarks.size(), size_t(12));
    const double spine = plan.sheetSize.width() / 2.0;
    const double head = plan.sheetSize.height() / 2.0;
    std::vector<double> across;
    for (const QLineF &mark : front.cropMarks) {
        QVERIFY(std::abs(mark.x1() - spine) > 1.0);
        if (near(mark.y1(), mark.y2()))
            across.push_back(mark.y1());
    }
    QCOMPARE(across.size(), size_t(8));
    const auto atHead = [&](double y) { return std::abs(y - (head - mmToPt(12.0))) < 0.01; };
    QCOMPARE(static_cast<int>(std::count_if(across.begin(), across.end(), atHead)), 2);
    // Fold marks at the ends of the spine and of the head fold, which is cut on both sides.
    QCOMPARE(front.guides.size(), size_t(4));
    int down = 0;
    for (const QLineF &mark : front.guides) {
        if (near(mark.x1(), mark.x2())) {
            ++down;
            QVERIFY(near(mark.x1(), spine));
        } else {
            QVERIFY(near(mark.y1(), head));
        }
    }
    QCOMPARE(down, 2);
    QCOMPARE(layout.sheets[1].cropMarks.size(), size_t(12));

    // Tall pages as large as fit lie at the head fold, cut there once: no fold mark.
    booklet.pageSize = QSizeF();
    plan = planBooklet(booklet, 8, 0.5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.headTrim, 0.0);
    layout = bookletLayout(plan, pageImages(8, QSizeF(500.0, 1000.0)), marks);
    QCOMPARE(layout.sheets[0].cropMarks.size(), size_t(10));
    QCOMPARE(layout.sheets[0].guides.size(), size_t(2));
}

void TestBooklet::octavoCutsTheForeEdgeFold()
{
    // A7 pages on A4 folded three times: eight on each side of a sheet lying across, the
    // pages in the middle columns facing each other across the first fold, which is cut.
    BookletSpec booklet = a4Spec();
    booklet.folds = 3;
    booklet.bleed = mmToPt(2.0);
    const double a7 = 74.0 / 105.0;
    const BookletPlan plan = planBooklet(booklet, 16, a7);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Landscape);
    QCOMPARE(plan.columns, 4);
    QCOMPARE(plan.rows, 2);
    QCOMPARE(plan.flip(), DuplexFlip::ShortEdge);
    QVERIFY(near(plan.headTrim, mmToPt(2.0)));
    // 105 mm less two bleeds high.
    QVERIFY(std::abs(plan.pageSize.height() - mmToPt(101.0)) < 0.01);
    const Layout layout = bookletLayout(plan, pageImages(16, QSizeF(740.0, 1050.0)),
                                        MarkOptions::none());
    const Sheet &front = layout.sheets[0];
    const double quarter = plan.sheetSize.width() / 4.0;
    const double middle = plan.sheetSize.width() / 2.0;
    const double w = plan.pageSize.width();
    // Bottom row: 4 13 16 1, against the spines between columns 0 and 1 and 2 and 3.
    const int bottom[4] = {3, 12, 15, 0};
    const double lefts[4] = {quarter - w, quarter, 3 * quarter - w, 3 * quarter};
    for (int column = 0; column < 4; ++column) {
        const Placement *page = placementOf(front, bottom[column]);
        QVERIFY(page);
        QVERIFY(near(page->trim.left(), lefts[column]));
        QCOMPARE(page->quarterTurns, 0);
        // No bleed at the spine; at the fore-edge in the middle no more than to the fold.
        if (column % 2 == 1) {
            QCOMPARE(page->bleed.left(), 0.0);
            QVERIFY(near(page->bleed.right(), std::min(mmToPt(2.0), quarter - w)));
            QVERIFY(page->drawn().right() <= (column == 1 ? middle : plan.sheetSize.width())
                                                 + kTolerance);
        } else {
            QCOMPARE(page->bleed.right(), 0.0);
            QVERIFY(page->drawn().left() >= (column == 2 ? middle : 0.0) - kTolerance);
        }
    }
    // Top row upside down: 5 12 9 8.
    for (int image : {4, 11, 8, 7})
        QCOMPARE(placementOf(front, image)->quarterTurns, 2);
}

QTEST_GUILESS_MAIN(TestBooklet)
#include "tst_booklet.moc"
