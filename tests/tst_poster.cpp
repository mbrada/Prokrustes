// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/paper.h"
#include "core/poster.h"
#include "core/units.h"

#include <QTest>

#include <limits>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-6;

bool near(double a, double b)
{
    return qAbs(a - b) < kTolerance;
}

PosterSpec a4Spec(double widthMm, double heightMm, double marginMm = 10.0,
                  double overlapMm = 10.0, OrientationMode mode = OrientationMode::Auto)
{
    PosterSpec spec;
    spec.posterSize = QSizeF(mmToPt(widthMm), mmToPt(heightMm));
    spec.paperSize = findPaperFormat(u"A4")->sizePt();
    const double margin = mmToPt(marginMm);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.overlap = mmToPt(overlapMm);
    spec.orientation = mode;
    return spec;
}

} // namespace

// A4 with 10 mm margins shows 190 x 277 mm; with 10 mm overlap every further sheet
// adds 180 mm across and 267 mm down (portrait), or 267 / 180 mm (landscape).
class TestPoster : public QObject
{
    Q_OBJECT

private slots:
    void fitsOnOneSheet();
    void a0OnA4PicksPortrait();
    void forcedLandscape();
    void exactFitDoesNotAddSheet();
    void tilesCoverPosterWithOverlap();
    void paperOrientationIsNormalised();
    void overlapIgnoredOnSingleSheet();
    void rejectsInvalidInput();
    void lastStripUsage();
    void fitToColumns();
    void fitToRows();
    void fitToBothUsesTighterLimit();
    void fitAutoPicksLargerPoster();
    void fitSingleSheetIgnoresOverlap();
    void fitNeverExceedsGridAndFillsIt();
    void fitRejectsInvalidInput();
    void tileLabels();
    void layoutHasOneSheetPerTile();
    void layoutSourcesAreShareOfPoster();
    void layoutGuidesShowOverlap();
    void layoutLabelsSitBelowImage();
    void layoutLeavesOutUnwantedMarks();
    void layoutOfInvalidPlanKeepsError();
    void layoutShowsAdjustedImage();
    void bleedOnlyOnOuterEdges();
    void bleedKeepsTilesInLine();
    void bleedMustFitTheMargins();
    void assemblySheetShowsThePoster();
    void assemblySheetOutlinesEachSheet();
    void assemblySheetComesLast();
};

void TestPoster::fitsOnOneSheet()
{
    const PosterPlan plan = planPoster(a4Spec(190.0, 277.0));
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.columns, 1);
    QCOMPARE(plan.rows, 1);
    QCOMPARE(plan.orientation, Orientation::Portrait);

    const PosterTile &tile = plan.tiles.front();
    QCOMPARE(tile.source, QRectF(QPointF(0, 0), plan.posterSize));
    QCOMPARE(tile.target.topLeft(), QPointF(mmToPt(10.0), mmToPt(10.0)));
    QCOMPARE(tile.target.size(), plan.posterSize);
}

void TestPoster::a0OnA4PicksPortrait()
{
    // Portrait: 5 x 5 = 25 sheets, landscape: 4 x 7 = 28.
    const PosterPlan plan = planPoster(a4Spec(841.0, 1189.0));
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Portrait);
    QCOMPARE(plan.columns, 5);
    QCOMPARE(plan.rows, 5);
    QCOMPARE(plan.sheetCount(), 25);
    QVERIFY(plan.sheetSize.width() < plan.sheetSize.height());
}

void TestPoster::forcedLandscape()
{
    const PosterPlan plan =
        planPoster(a4Spec(841.0, 1189.0, 10.0, 10.0, OrientationMode::Landscape));
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Landscape);
    QCOMPARE(plan.columns, 4);
    QCOMPARE(plan.rows, 7);
    QVERIFY(plan.sheetSize.width() > plan.sheetSize.height());
}

void TestPoster::exactFitDoesNotAddSheet()
{
    // 190 + 180 = 370 mm is exactly two columns, despite the mm -> pt rounding.
    PosterPlan plan = planPoster(a4Spec(370.0, 277.0, 10.0, 10.0, OrientationMode::Portrait));
    QCOMPARE(plan.columns, 2);
    QCOMPARE(plan.rows, 1);

    plan = planPoster(a4Spec(370.5, 277.0, 10.0, 10.0, OrientationMode::Portrait));
    QCOMPARE(plan.columns, 3);
}

void TestPoster::tilesCoverPosterWithOverlap()
{
    const PosterPlan plan = planPoster(a4Spec(841.0, 1189.0));
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.sheetCount(), plan.columns * plan.rows);

    const QPointF contentOrigin(mmToPt(10.0), mmToPt(10.0));
    for (int i = 0; i < plan.sheetCount(); ++i) {
        const PosterTile &tile = plan.tiles[static_cast<size_t>(i)];
        QCOMPARE(tile.row, i / plan.columns);
        QCOMPARE(tile.column, i % plan.columns);
        QCOMPARE(tile.target.topLeft(), contentOrigin);
        QCOMPARE(tile.target.size(), tile.source.size());

        if (tile.column > 0) {
            const PosterTile &left = plan.tiles[static_cast<size_t>(i - 1)];
            QVERIFY(near(left.source.right() - tile.source.left(), plan.overlap));
        }
        if (tile.row > 0) {
            const PosterTile &above = plan.tiles[static_cast<size_t>(i - plan.columns)];
            QVERIFY(near(above.source.bottom() - tile.source.top(), plan.overlap));
        }
        if (tile.column == plan.columns - 1)
            QVERIFY(near(tile.source.right(), plan.posterSize.width()));
        if (tile.row == plan.rows - 1)
            QVERIFY(near(tile.source.bottom(), plan.posterSize.height()));
    }
}

void TestPoster::paperOrientationIsNormalised()
{
    PosterSpec spec = a4Spec(100.0, 100.0, 10.0, 10.0, OrientationMode::Portrait);
    spec.paperSize = spec.paperSize.transposed(); // landscape A4 given
    const PosterPlan plan = planPoster(spec);
    QVERIFY(plan.sheetSize.width() < plan.sheetSize.height());
}

void TestPoster::overlapIgnoredOnSingleSheet()
{
    const PosterPlan plan = planPoster(a4Spec(100.0, 100.0, 10.0, 500.0));
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.sheetCount(), 1);
}

void TestPoster::rejectsInvalidInput()
{
    QVERIFY(!planPoster(a4Spec(0.0, 100.0)).isValid());
    QVERIFY(!planPoster(a4Spec(100.0, 100.0, -1.0)).isValid());
    QVERIFY(!planPoster(a4Spec(100.0, 100.0, 10.0, -1.0)).isValid());

    PosterSpec noPaper = a4Spec(100.0, 100.0);
    noPaper.paperSize = QSizeF();
    QVERIFY(!planPoster(noPaper).isValid());

    // 150 mm margins on both sides of a 210 mm sheet leave nothing.
    QVERIFY(!planPoster(a4Spec(100.0, 100.0, 150.0)).isValid());

    // A 190 mm overlap on 190 mm of content would never advance.
    QVERIFY(!planPoster(a4Spec(1000.0, 1000.0, 10.0, 190.0, OrientationMode::Portrait))
                 .isValid());

    // 100 x 100 m would need hundreds of thousands of A4 sheets.
    const PosterPlan huge = planPoster(a4Spec(100000.0, 100000.0));
    QVERIFY(!huge.isValid());
    QVERIFY(huge.tiles.empty());
}

void TestPoster::lastStripUsage()
{
    // A0 on A4 portrait: the last column and row keep 841 - 4 * 180 = 121 mm
    // and 1189 - 4 * 267 = 121 mm.
    const PosterPlan plan = planPoster(a4Spec(841.0, 1189.0));
    QVERIFY(near(plan.lastColumnUsage(), 121.0 / 190.0));
    QVERIFY(near(plan.lastRowUsage(), 121.0 / 277.0));

    const PosterPlan single = planPoster(a4Spec(100.0, 100.0));
    QCOMPARE(single.lastColumnUsage(), 1.0);
    QCOMPARE(single.lastRowUsage(), 1.0);

    // Only a strip below a quarter of its sheets is worth a warning: here the row.
    QVERIFY(!plan.thinLastColumn());
    QVERIFY(!plan.thinLastRow());
    const PosterPlan thin = planPoster(a4Spec(841.0, 1189.0 - 121.0 + 40.0));
    QVERIFY(!thin.thinLastColumn());
    QVERIFY(thin.thinLastRow());
    QVERIFY(near(ptToMm(*thin.thinLastRow()), 40.0));
    QVERIFY(!single.thinLastColumn());
}

void TestPoster::fitToColumns()
{
    // Three portrait columns cover 190 + 2 * 180 = 550 mm.
    const PosterSpec spec = a4Spec(1.0, 1.0, 10.0, 10.0, OrientationMode::Portrait);
    const PosterPlan plan = planPosterToFit(spec, 1.0, 3, 0);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.columns, 3);
    QVERIFY(near(ptToMm(plan.posterSize.width()), 550.0));
    QVERIFY(near(ptToMm(plan.posterSize.height()), 550.0));
    QVERIFY(near(plan.lastColumnUsage(), 1.0));
}

void TestPoster::fitToRows()
{
    // Two portrait rows cover 277 + 267 = 544 mm; at 1:2 the poster is 272 mm wide.
    const PosterSpec spec = a4Spec(1.0, 1.0, 10.0, 10.0, OrientationMode::Portrait);
    const PosterPlan plan = planPosterToFit(spec, 0.5, 0, 2);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.rows, 2);
    QCOMPARE(plan.columns, 2);
    QVERIFY(near(ptToMm(plan.posterSize.height()), 544.0));
    QVERIFY(near(ptToMm(plan.posterSize.width()), 272.0));
    QVERIFY(near(plan.lastRowUsage(), 1.0));
}

void TestPoster::fitToBothUsesTighterLimit()
{
    // 2 x 2 portrait allows 370 x 544 mm; a 2:1 image is limited by the width.
    const PosterSpec spec = a4Spec(1.0, 1.0, 10.0, 10.0, OrientationMode::Portrait);
    const PosterPlan plan = planPosterToFit(spec, 2.0, 2, 2);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(near(ptToMm(plan.posterSize.width()), 370.0));
    QVERIFY(near(ptToMm(plan.posterSize.height()), 185.0));
    QCOMPARE(plan.columns, 2);
    QCOMPARE(plan.rows, 1);
}

void TestPoster::fitAutoPicksLargerPoster()
{
    // 3:2 on 2 x 2: portrait gives 370 mm across, landscape 277 + 267 = 544 mm.
    const PosterPlan plan = planPosterToFit(a4Spec(1.0, 1.0), 1.5, 2, 2);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Landscape);
    QVERIFY(near(ptToMm(plan.posterSize.width()), 544.0));
    QCOMPARE(plan.columns, 2);
    QCOMPARE(plan.rows, 2);
}

void TestPoster::fitSingleSheetIgnoresOverlap()
{
    const PosterSpec spec = a4Spec(1.0, 1.0, 10.0, 500.0, OrientationMode::Portrait);
    const PosterPlan plan = planPosterToFit(spec, 1.0, 1, 1);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.sheetCount(), 1);
    QVERIFY(near(ptToMm(plan.posterSize.width()), 190.0));
}

void TestPoster::fitNeverExceedsGridAndFillsIt()
{
    const double aspects[] = {0.2, 0.5, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 5.0};
    const OrientationMode modes[] = {OrientationMode::Auto, OrientationMode::Portrait,
                                     OrientationMode::Landscape};
    for (OrientationMode mode : modes) {
        const PosterSpec spec = a4Spec(1.0, 1.0, 10.0, 10.0, mode);
        for (double aspect : aspects) {
            for (int columns = 0; columns <= 4; ++columns) {
                for (int rows = 0; rows <= 4; ++rows) {
                    if (columns == 0 && rows == 0)
                        continue;
                    const PosterPlan plan = planPosterToFit(spec, aspect, columns, rows);
                    const QByteArray where = QStringLiteral("mode %1, aspect %2, %3 x %4")
                                                 .arg(static_cast<int>(mode))
                                                 .arg(aspect)
                                                 .arg(columns)
                                                 .arg(rows)
                                                 .toUtf8();
                    QVERIFY2(plan.isValid(), where.constData());
                    QVERIFY2(columns == 0 || plan.columns <= columns, where.constData());
                    QVERIFY2(rows == 0 || plan.rows <= rows, where.constData());
                    // The limiting direction uses all its sheets, the last one fully.
                    const bool fullAcross = columns > 0 && plan.columns == columns
                                            && near(plan.lastColumnUsage(), 1.0);
                    const bool fullDown =
                        rows > 0 && plan.rows == rows && near(plan.lastRowUsage(), 1.0);
                    QVERIFY2(fullAcross || fullDown, where.constData());
                    QVERIFY(near(plan.posterSize.width() / plan.posterSize.height(), aspect));
                }
            }
        }
    }
}

void TestPoster::fitRejectsInvalidInput()
{
    const PosterSpec spec = a4Spec(1.0, 1.0, 10.0, 10.0, OrientationMode::Portrait);
    QVERIFY(!planPosterToFit(spec, 1.0, 0, 0).isValid());
    QVERIFY(!planPosterToFit(spec, 1.0, -1, 2).isValid());
    QVERIFY(!planPosterToFit(spec, 0.0, 2, 2).isValid());
    QVERIFY(!planPosterToFit(spec, std::numeric_limits<double>::quiet_NaN(), 2, 2).isValid());
    QVERIFY(!planPosterToFit(a4Spec(1.0, 1.0, 150.0), 1.0, 2, 2).isValid());
    QVERIFY(!planPosterToFit(a4Spec(1.0, 1.0, 10.0, 190.0, OrientationMode::Portrait), 1.0, 2, 0)
                 .isValid());
    // A square on 100 columns needs 100 x 68 sheets, over kMaxPosterSheets.
    QVERIFY(!planPosterToFit(spec, 1.0, 100, 100).isValid());
}

void TestPoster::tileLabels()
{
    QCOMPARE(tileLabel(0, 0), QStringLiteral("A1"));
    QCOMPARE(tileLabel(1, 2), QStringLiteral("B3"));
    QCOMPARE(tileLabel(25, 0), QStringLiteral("Z1"));
    QCOMPARE(tileLabel(26, 0), QStringLiteral("AA1"));
    QCOMPARE(tileLabel(27, 9), QStringLiteral("AB10"));
    QCOMPARE(tileLabel(701, 0), QStringLiteral("ZZ1"));
    QCOMPARE(tileLabel(702, 0), QStringLiteral("AAA1"));
}

namespace {

// 300 x 400 mm on portrait A4 with 10 mm margins and overlap: 2 x 2 sheets, the
// first column 190 mm wide, the second 300 - 180 = 120 mm.
PosterPlan twoByTwo(double marginMm = 10.0, double overlapMm = 10.0)
{
    return planPoster(a4Spec(300.0, 400.0, marginMm, overlapMm, OrientationMode::Portrait));
}

} // namespace

void TestPoster::layoutHasOneSheetPerTile()
{
    const PosterPlan plan = twoByTwo();
    QCOMPARE(plan.sheetCount(), 4);
    const Layout layout = posterLayout(plan);
    QVERIFY(layout.isValid());
    QCOMPARE(layout.sheetCount(), 4);
    for (int i = 0; i < layout.sheetCount(); ++i) {
        const Sheet &sheet = layout.sheets[static_cast<size_t>(i)];
        QCOMPARE(sheet.size, plan.sheetSize);
        QCOMPARE(sheet.placements.size(), size_t(1));
        QCOMPARE(sheet.placements.front().image, 0);
        QCOMPARE(sheet.placements.front().trim, plan.tiles[static_cast<size_t>(i)].target);
        QCOMPARE(sheet.cropMarks.size(), size_t(8));
    }
}

void TestPoster::layoutSourcesAreShareOfPoster()
{
    const Layout layout = posterLayout(twoByTwo());
    const QRectF first = layout.sheets[0].placements.front().source;
    const QRectF last = layout.sheets[3].placements.front().source;
    QVERIFY(near(first.left(), 0.0) && near(first.top(), 0.0));
    QVERIFY(near(first.width(), 190.0 / 300.0) && near(first.height(), 277.0 / 400.0));
    // The second column starts one step (content minus overlap) in and runs to the edge.
    QVERIFY(near(last.left(), 180.0 / 300.0) && near(last.top(), 267.0 / 400.0));
    QVERIFY(near(last.right(), 1.0) && near(last.bottom(), 1.0));
}

void TestPoster::layoutGuidesShowOverlap()
{
    const PosterPlan plan = twoByTwo();
    const Layout layout = posterLayout(plan);
    const QRectF target = plan.tiles.front().target;
    const double overlap = mmToPt(10.0);

    // A1 has neighbours to the right and below; B2 has none.
    const std::vector<QLineF> &guides = layout.sheets[0].guides;
    QCOMPARE(guides.size(), size_t(2));
    QCOMPARE(guides[0], QLineF(target.right() - overlap, target.top(),
                               target.right() - overlap, target.bottom()));
    QCOMPARE(guides[1], QLineF(target.left(), target.bottom() - overlap, target.right(),
                               target.bottom() - overlap));
    QCOMPARE(layout.sheets[1].guides.size(), size_t(1)); // A2: only the row below
    QVERIFY(layout.sheets[3].guides.empty());

    // Without overlap there is nothing to glue on.
    for (const Sheet &sheet : posterLayout(twoByTwo(10.0, 0.0)).sheets)
        QVERIFY(sheet.guides.empty());
}

void TestPoster::layoutLabelsSitBelowImage()
{
    const PosterPlan plan = twoByTwo();
    const Layout layout = posterLayout(plan);
    QCOMPARE(layout.sheets[0].labels.size(), size_t(1));
    QCOMPARE(layout.sheets[0].labels.front().text, QStringLiteral("A1  ·  1 / 4"));
    QCOMPARE(layout.sheets[3].labels.front().text, QStringLiteral("B2  ·  4 / 4"));

    const QRectF target = plan.tiles.back().target;
    const QRectF box = layout.sheets[3].labels.front().box;
    QVERIFY(near(box.top(), target.bottom()));
    QVERIFY(near(box.bottom(), plan.sheetSize.height()));
    // Inside the crop marks, so the text never runs into them.
    QVERIFY(box.left() > target.left() && box.right() < target.right());

    // A 3 mm margin has no room for text.
    for (const Sheet &sheet : posterLayout(twoByTwo(3.0)).sheets)
        QVERIFY(sheet.labels.empty());
}

void TestPoster::layoutLeavesOutUnwantedMarks()
{
    MarkOptions none;
    none.cropMarks = false;
    none.guides = false;
    none.labels = false;
    const Layout layout = posterLayout(twoByTwo(), none);
    QCOMPARE(layout.sheetCount(), 4);
    for (const Sheet &sheet : layout.sheets) {
        QCOMPARE(sheet.placements.size(), size_t(1));
        QVERIFY(sheet.cropMarks.empty());
        QVERIFY(sheet.guides.empty());
        QVERIFY(sheet.labels.empty());
    }
}

void TestPoster::layoutOfInvalidPlanKeepsError()
{
    PosterSpec spec = a4Spec(300.0, 400.0);
    spec.overlap = -1.0;
    const PosterPlan plan = planPoster(spec);
    QVERIFY(!plan.isValid());
    const Layout layout = posterLayout(plan);
    QCOMPARE(layout.error, plan.error);
    QCOMPARE(layout.sheetCount(), 0);
}

void TestPoster::layoutShowsAdjustedImage()
{
    ImageAdjust adjust;
    adjust.quarterTurns = 1;
    adjust.crop = QRectF(0.0, 0.5, 1.0, 0.5); // bottom half of the turned image
    const Layout layout = posterLayout(twoByTwo(), {}, adjust);

    QRectF covered;
    for (const Sheet &sheet : layout.sheets) {
        QCOMPARE(sheet.placements.front().quarterTurns, 1);
        covered |= sheet.placements.front().source;
    }
    // The bottom half of the turned image is the right half of the stored one.
    QVERIFY(near(covered.left(), 0.5) && near(covered.right(), 1.0));
    QVERIFY(near(covered.top(), 0.0) && near(covered.bottom(), 1.0));
}

void TestPoster::bleedOnlyOnOuterEdges()
{
    PosterSpec spec = a4Spec(300.0, 400.0, 10.0, 10.0, OrientationMode::Portrait);
    spec.bleed = mmToPt(3.0);
    const PosterPlan plan = planPoster(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    const Layout layout = posterLayout(plan);
    const double b = mmToPt(3.0);

    // 2 x 2: every sheet has two outer edges.
    QCOMPARE(layout.sheets[0].placements.front().bleed, QMarginsF(b, b, 0, 0));
    QCOMPARE(layout.sheets[1].placements.front().bleed, QMarginsF(0, b, b, 0));
    QCOMPARE(layout.sheets[3].placements.front().bleed, QMarginsF(0, 0, b, b));
    QCOMPARE(layout.sheets[3].bleedBox, plan.tiles.back().target.marginsAdded({0, 0, b, b}));
    // The label moves below the bleed.
    QVERIFY(layout.sheets[3].labels.front().box.top() >= plan.tiles.back().target.bottom() + b);
}

void TestPoster::bleedKeepsTilesInLine()
{
    PosterSpec spec = a4Spec(300.0, 400.0, 10.0, 10.0, OrientationMode::Portrait);
    spec.bleed = mmToPt(3.0);
    const PosterPlan plan = planPoster(spec);
    const Layout layout = posterLayout(plan);

    // One picture scale on every sheet, so the tiles still meet.
    QRectF covered;
    double scale = 0.0;
    for (int i = 0; i < layout.sheetCount(); ++i) {
        const Placement &p = layout.sheets[static_cast<size_t>(i)].placements.front();
        const double s = p.source.width() / p.drawn().width();
        if (i == 0)
            scale = s;
        QVERIFY(near(s, scale));
        covered |= p.source;
    }
    // Without picture beyond the image, the bleed takes all of it.
    QVERIFY(near(covered.left(), 0.0) || near(covered.top(), 0.0));
    QVERIFY(covered.left() >= -1e-9 && covered.right() <= 1.0 + 1e-9);
    QVERIFY(covered.top() >= -1e-9 && covered.bottom() <= 1.0 + 1e-9);
    // Neighbours: the second column starts one step after the first, in picture terms.
    const QRectF a1 = layout.sheets[0].placements.front().source;
    const QRectF a2 = layout.sheets[1].placements.front().source;
    QVERIFY(near(a2.left() - (a1.left() + mmToPt(3.0) * scale), mmToPt(180.0) * scale));
}

void TestPoster::bleedMustFitTheMargins()
{
    PosterSpec spec = a4Spec(300.0, 400.0, 2.0);
    spec.bleed = mmToPt(3.0);
    QVERIFY(!planPoster(spec).isValid());
    spec.bleed = -1.0;
    QVERIFY(!planPoster(spec).isValid());
}

void TestPoster::assemblySheetShowsThePoster()
{
    // 811 x 541 mm on 3 x 3 landscape A4 sheets: the overview lies landscape too.
    PosterSpec spec = a4Spec(0, 0);
    const PosterPlan plan = planPosterToFit(spec, 1.5, 3, 3);
    QVERIFY(plan.isValid());
    const Sheet sheet = posterAssemblySheet(plan);
    QCOMPARE(sheet.size, QSizeF(mmToPt(297.0), mmToPt(210.0)));
    QCOMPARE(sheet.placements.size(), size_t(1));
    const Placement &poster = sheet.placements.front();
    QCOMPARE(poster.image, 0);
    QCOMPARE(poster.source, QRectF(0, 0, 1, 1)); // the whole poster, nothing else
    // As large as fits inside the margins below the title, in the poster's shape.
    const QRectF &trim = poster.trim;
    QVERIFY(near(trim.width() / trim.height(), plan.posterSize.width() / plan.posterSize.height()));
    const QRectF inside = QRectF(QPointF(), sheet.size).marginsRemoved(plan.margins);
    QVERIFY(inside.contains(trim));
    QVERIFY(trim.top() > inside.top() + 20.0); // the title is above it
    QVERIFY(near(trim.bottom(), inside.bottom()) || near(trim.width(), inside.width()));
    // Nothing to cut: no marks, no trim box.
    QVERIFY(sheet.cropMarks.empty());
    QVERIFY(sheet.trimBox.isEmpty());

    // A tall poster on the same sheets gets an upright overview.
    const PosterPlan tall = planPoster(a4Spec(300.0, 1000.0));
    QCOMPARE(posterAssemblySheet(tall).size, QSizeF(mmToPt(210.0), mmToPt(297.0)));
    // An invalid plan has nothing to show.
    QVERIFY(posterAssemblySheet(planPoster(a4Spec(0, 0))).placements.empty());
}

void TestPoster::assemblySheetOutlinesEachSheet()
{
    const PosterPlan plan = planPosterToFit(a4Spec(0, 0), 1.5, 3, 3);
    Sheet sheet = posterAssemblySheet(plan);
    // The poster's outline, and inside it both edges of every overlap: 6 edges across
    // and 6 down, each twice.
    QCOMPARE(sheet.guides.size(), size_t(4 + 2 * 12));
    // Every sheet's name in its part, on paper over the picture, and the title above.
    QCOMPARE(sheet.labels.size(), size_t(9 + 1));
    QCOMPARE(sheet.labels[5].text, QStringLiteral("B3"));
    QVERIFY(sheet.labels[5].onPicture);
    QVERIFY(sheet.placements.front().trim.contains(sheet.labels[5].box));
    const SheetLabel &title = sheet.labels.back();
    QVERIFY(!title.onPicture);
    QVERIFY(title.text.startsWith(QStringLiteral("Putting the poster together: 3 × 3 sheets")));
    QVERIFY(title.text.contains(QStringLiteral("overlap")));

    // Without overlap, neighbours share their edges, drawn once.
    PosterSpec flush = a4Spec(0, 0, 10.0, 0.0);
    sheet = posterAssemblySheet(planPosterToFit(flush, 1.5, 3, 3));
    QCOMPARE(sheet.guides.size(), size_t(4 + 12));
    QVERIFY(!sheet.labels.back().text.contains(u'\n'));
}

void TestPoster::assemblySheetComesLast()
{
    const PosterPlan plan = twoByTwo();
    ImageAdjust adjust;
    adjust.quarterTurns = 1;
    const Layout layout = posterLayout(plan, MarkOptions(), adjust, true);
    QCOMPARE(layout.sheetCount(), 5);
    const Sheet &last = layout.sheets.back();
    QCOMPARE(last.placements.front().quarterTurns, 1);
    QCOMPARE(last.labels.front().text, QStringLiteral("A1"));
    // The poster's own sheets are as they were, named for --sheets and the print field.
    QCOMPARE(layout.sheets[3].name, QStringLiteral("B2"));
    QVERIFY(last.name.isEmpty());
    QCOMPARE(posterLayout(plan).sheetCount(), 4);
}

QTEST_GUILESS_MAIN(TestPoster)
#include "tst_poster.moc"
