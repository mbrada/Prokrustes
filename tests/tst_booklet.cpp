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

// The sheets as 1-based pages: front left, front right, back left, back right of each.
QList<int> pageNumbers(const std::vector<BookletSheet> &sheets)
{
    QList<int> numbers;
    for (const BookletSheet &sheet : sheets)
        numbers << sheet.frontLeft + 1 << sheet.frontRight + 1 << sheet.backLeft + 1
                << sheet.backRight + 1;
    return numbers;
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
    void blanksGoBeforeTheLastPage_data();
    void blanksGoBeforeTheLastPage();
    void saddleStitchOrder_data();
    void saddleStitchOrder();
    void signatureOrder_data();
    void signatureOrder();
    void everyPageOnceBackToBack();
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
};

void TestBooklet::blanksGoBeforeTheLastPage_data()
{
    QTest::addColumn<int>("count");
    QTest::addColumn<QList<int>>("order");
    QTest::newRow("none") << 0 << QList<int>{};
    // A single page is the front cover alone.
    QTest::newRow("1") << 1 << QList<int>{0, -1, -1, -1};
    QTest::newRow("2") << 2 << QList<int>{0, -1, -1, 1};
    QTest::newRow("3") << 3 << QList<int>{0, 1, -1, 2};
    QTest::newRow("4") << 4 << QList<int>{0, 1, 2, 3};
    QTest::newRow("5") << 5 << QList<int>{0, 1, 2, 3, -1, -1, -1, 4};
    QTest::newRow("6") << 6 << QList<int>{0, 1, 2, 3, 4, -1, -1, 5};
    QTest::newRow("8") << 8 << QList<int>{0, 1, 2, 3, 4, 5, 6, 7};
    QTest::newRow("13") << 13
                        << QList<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, -1, -1, -1, 12};
}

void TestBooklet::blanksGoBeforeTheLastPage()
{
    QFETCH(int, count);
    QFETCH(QList<int>, order);
    const std::vector<int> pages = bookletPages(count);
    QCOMPARE(QList<int>(pages.begin(), pages.end()), order);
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

void TestBooklet::everyPageOnceBackToBack()
{
    for (int count = 1; count <= 41; ++count) {
        const int pages = static_cast<int>(bookletPages(count).size());
        QCOMPARE(pages % 4, 0);
        QVERIFY(pages >= count && pages < count + 4);
        for (int perSignature = 0; perSignature <= 5; ++perSignature) {
            const std::vector<BookletSheet> sheets = imposeBooklet(pages, perSignature);
            QCOMPARE(static_cast<int>(sheets.size()), pages / 4);
            std::vector<int> seen(static_cast<size_t>(pages), 0);
            for (const BookletSheet &sheet : sheets) {
                for (int page :
                     {sheet.frontLeft, sheet.frontRight, sheet.backLeft, sheet.backRight})
                    ++seen[static_cast<size_t>(page)];
                // Turning a leaf: each page's next one is on its back.
                QCOMPARE(sheet.backLeft, sheet.frontRight + 1);
                QCOMPARE(sheet.frontLeft, sheet.backRight + 1);
            }
            QVERIFY(std::all_of(seen.begin(), seen.end(), [](int n) { return n == 1; }));
            // Every signature opens in its middle on its innermost sheet, and the next one
            // starts where it ends.
            int next = 0;
            for (size_t i = 0; i < sheets.size(); ++i) {
                const BookletSheet &sheet = sheets[i];
                if (sheet.depth == 0) {
                    QCOMPARE(sheet.frontRight, next);
                    next = sheet.frontLeft + 1;
                }
                if (i + 1 == sheets.size() || sheets[i + 1].depth == 0)
                    QCOMPARE(sheet.backRight, sheet.backLeft + 1);
            }
            QCOMPARE(next, pages);
        }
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
    for (const BookletSheet &sheet : plan.sheets)
        QVERIFY(near(plan.creep(sheet), sheet.depth * t));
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
    QVERIFY(near(plan.fold(), a4().height() / 2.0));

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
    const double fold = plan.fold();
    const double width = plan.sheetSize.width();
    const double height = plan.sheetSize.height();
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
    QTest::newRow("landscape") << static_cast<int>(OrientationMode::Landscape) << 0.0;
    QTest::newRow("landscape, creep") << static_cast<int>(OrientationMode::Landscape) << 0.3;
    QTest::newRow("upright, creep") << static_cast<int>(OrientationMode::Portrait) << 0.2;
}

void TestBooklet::backPagesLieBehindTheirFronts()
{
    QFETCH(int, orientation);
    QFETCH(double, thickness);
    BookletSpec booklet = a4Spec(12.0);
    booklet.orientation = static_cast<OrientationMode>(orientation);
    booklet.paperThickness = mmToPt(thickness);
    booklet.bleed = mmToPt(2.0);
    const BookletPlan plan = planBooklet(booklet, 16, kA5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    MarkOptions marks;
    marks.registrationMarks = true;
    const Layout layout = bookletLayout(plan, pageImages(16), marks);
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
        // and lies right behind it, upright: held against the light they cover each other.
        for (const auto &[outside, inside] :
             {std::pair{sheet.frontRight, sheet.backLeft}, std::pair{sheet.frontLeft,
                                                                     sheet.backRight}}) {
            QCOMPARE(std::abs(inside - outside), 1);
            const Placement *p = placementOf(front, outside);
            const Placement *q = placementOf(back, inside);
            QVERIFY(p && q);
            QVERIFY(near(q->trim, behind(p->trim, plan.sheetSize, flip)));
            QVERIFY(near(q->drawn(), behind(p->drawn(), plan.sheetSize, flip)));
            QCOMPARE(q->quarterTurns, 0);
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
    const double fold = plan.fold();
    const double w = plan.pageSize.width();
    const int sheets = plan.sheetCount();
    std::vector<double> faceFromSpine;
    for (int i = 0; i < sheets; ++i) {
        const BookletSheet &sheet = plan.sheets[static_cast<size_t>(i)];
        const double creep = i * t;
        const Sheet &front = layout.sheets[static_cast<size_t>(2 * i)];
        const Placement *left = placementOf(front, sheet.frontLeft);
        const Placement *right = placementOf(front, sheet.frontRight);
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
    const double fold = plan.fold();
    const double w = plan.pageSize.width();
    const double creeps[] = {0.0, mmToPt(0.5), 0.0, mmToPt(0.5)};
    for (size_t i = 0; i < 4; ++i) {
        const Placement *right = placementOf(layout.sheets[2 * i], plan.sheets[i].frontRight);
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
    for (const QLineF &mark : front.cropMarks)
        QVERIFY(std::abs(mark.x1() - plan.fold()) > 1.0 || std::abs(mark.x2() - plan.fold()) > 1.0);
    QCOMPARE(front.registrationMarks.size(), size_t(4));
    // Fold marks in line with the fold, beyond the bleed above and below.
    QCOMPARE(front.guides.size(), size_t(2));
    for (const QLineF &mark : front.guides) {
        QVERIFY(near(mark.x1(), plan.fold()));
        QVERIFY(near(mark.x2(), plan.fold()));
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

QTEST_GUILESS_MAIN(TestBooklet)
#include "tst_booklet.moc"
