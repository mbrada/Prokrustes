// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/paper.h"
#include "core/photo.h"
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

bool nearMm(double pt, double mm)
{
    return qAbs(ptToMm(pt) - mm) < kTolerance;
}

// A4 with 10 mm margins: 190 x 277 mm inside them (277 x 190 mm in landscape).
PhotoSpec a4Spec(PhotoSizing sizing, OrientationMode mode = OrientationMode::Auto)
{
    PhotoSpec spec;
    spec.paperSize = findPaperFormat(u"A4")->sizePt();
    const double margin = mmToPt(10.0);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.sizing = sizing;
    spec.orientation = mode;
    return spec;
}

PhotoSpec exactSpec(double widthMm, double heightMm)
{
    PhotoSpec spec = a4Spec(PhotoSizing::Exact);
    spec.exactSize = QSizeF(mmToPt(widthMm), mmToPt(heightMm));
    return spec;
}

} // namespace

class TestPhoto : public QObject
{
    Q_OBJECT

private slots:
    void fitPicksTheLargerOrientation();
    void fitAlignsInMargins();
    void fillCutsTheImageToThePage();
    void exactFrameFollowsTheImage();
    void exactFrameCutsTheImage();
    void exactPicksTheOrientationThatFits();
    void exactTooLargeIsAnError();
    void rejectsInvalidInput();
    void layoutPlacesTheAdjustedImage();
    void layoutMarksStayInsideMargins();
    void layoutCutLinesFollowTheTrim();
    void layoutOfInvalidPlanKeepsError();
    void bleedStaysInsideTheMargins();
    void layoutDrawsIntoTheBleed();
};

void TestPhoto::fitPicksTheLargerOrientation()
{
    // 3:2 landscape photo: 277 x 184.7 mm on landscape A4, only 190 x 126.7 on portrait.
    const PhotoPlan plan = planPhoto(a4Spec(PhotoSizing::FitPage), 1.5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Landscape);
    QVERIFY(nearMm(plan.frame.width(), 277.0));
    QVERIFY(nearMm(plan.frame.height(), 277.0 / 1.5));
    QCOMPARE(plan.share, QRectF(0, 0, 1, 1));
    // Centred down the sheet.
    QVERIFY(near(plan.frame.center().y(), plan.sheetSize.height() / 2.0));

    const PhotoPlan portrait =
        planPhoto(a4Spec(PhotoSizing::FitPage, OrientationMode::Portrait), 1.5);
    QCOMPARE(portrait.orientation, Orientation::Portrait);
    QVERIFY(nearMm(portrait.frame.width(), 190.0));
}

void TestPhoto::fitAlignsInMargins()
{
    PhotoSpec spec = a4Spec(PhotoSizing::FitPage, OrientationMode::Portrait);
    spec.alignment = Qt::AlignTop | Qt::AlignLeft;
    const PhotoPlan plan = planPhoto(spec, 1.5);
    QVERIFY(nearMm(plan.frame.left(), 10.0));
    QVERIFY(nearMm(plan.frame.top(), 10.0));
}

void TestPhoto::fillCutsTheImageToThePage()
{
    const PhotoPlan portrait =
        planPhoto(a4Spec(PhotoSizing::FillPage, OrientationMode::Portrait), 1.5);
    QVERIFY(nearMm(portrait.frame.width(), 190.0));
    QVERIFY(nearMm(portrait.frame.height(), 277.0));
    // The frame is 190:277; of a 3:2 image only the middle (190/277) / 1.5 of the width shows.
    const double kept = (190.0 / 277.0) / 1.5;
    QVERIFY(near(portrait.share.width(), kept));
    QVERIFY(near(portrait.share.center().x(), 0.5));
    QVERIFY(near(portrait.share.height(), 1.0));
    QVERIFY(near(portrait.cutShare(), 1.0 - kept));
    QVERIFY(portrait.cutShare() > kNoticeableCut);

    // Auto turns the sheet so less of the image is cut.
    const PhotoPlan best = planPhoto(a4Spec(PhotoSizing::FillPage), 1.5);
    QCOMPARE(best.orientation, Orientation::Landscape);
    QVERIFY(best.share.width() * best.share.height() > 0.95);
}

void TestPhoto::exactFrameFollowsTheImage()
{
    // A 10 x 15 cm print of a landscape photo lies down; the image fits it exactly.
    const PhotoPlan plan = planPhoto(exactSpec(100.0, 150.0), 1.5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(nearMm(plan.frame.width(), 150.0));
    QVERIFY(nearMm(plan.frame.height(), 100.0));
    QCOMPARE(plan.share, QRectF(0, 0, 1, 1));
    // It fits either way up, so portrait wins the tie.
    QCOMPARE(plan.orientation, Orientation::Portrait);
    QVERIFY(near(plan.frame.center().x(), plan.sheetSize.width() / 2.0));

    // A portrait photo keeps the frame standing.
    const PhotoPlan standing = planPhoto(exactSpec(100.0, 150.0), 2.0 / 3.0);
    QVERIFY(nearMm(standing.frame.width(), 100.0));
}

void TestPhoto::exactFrameCutsTheImage()
{
    // A square print of a 3:2 photo keeps the middle two thirds of the width.
    const PhotoPlan plan = planPhoto(exactSpec(100.0, 100.0), 1.5);
    QVERIFY(nearMm(plan.frame.width(), 100.0));
    QVERIFY(near(plan.share.width(), 2.0 / 3.0));
    QVERIFY(near(plan.share.left(), 1.0 / 6.0));
}

void TestPhoto::exactPicksTheOrientationThatFits()
{
    // Borderless 10 x 15 cm paper: a landscape print only fits the landscape sheet.
    PhotoSpec spec;
    spec.paperSize = findPaperFormat(u"10x15cm")->sizePt();
    spec.sizing = PhotoSizing::Exact;
    spec.exactSize = QSizeF(mmToPt(100.0), mmToPt(150.0));
    const PhotoPlan plan = planPhoto(spec, 1.5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.orientation, Orientation::Landscape);
    QCOMPARE(plan.frame, QRectF(QPointF(0, 0), plan.sheetSize));

    spec.orientation = OrientationMode::Portrait;
    QVERIFY(!planPhoto(spec, 1.5).isValid());
}

void TestPhoto::exactTooLargeIsAnError()
{
    const PhotoPlan plan = planPhoto(exactSpec(200.0, 300.0), 1.5);
    QVERIFY(!plan.isValid());
    QVERIFY(!plan.error.isEmpty());
}

void TestPhoto::rejectsInvalidInput()
{
    QVERIFY(!planPhoto(a4Spec(PhotoSizing::FitPage), 0.0).isValid());
    QVERIFY(!planPhoto(a4Spec(PhotoSizing::FitPage), std::numeric_limits<double>::infinity())
                 .isValid());
    QVERIFY(!planPhoto(exactSpec(0.0, 150.0), 1.5).isValid());

    PhotoSpec spec = a4Spec(PhotoSizing::FitPage);
    // 2 x 110 mm side margins only leave room on a landscape sheet.
    spec.margins = QMarginsF(mmToPt(110.0), 0, mmToPt(110.0), 0);
    QCOMPARE(planPhoto(spec, 1.5).orientation, Orientation::Landscape);
    spec.orientation = OrientationMode::Portrait;
    QVERIFY(!planPhoto(spec, 1.5).isValid());
    spec.orientation = OrientationMode::Auto;
    spec.margins = QMarginsF(mmToPt(150.0), mmToPt(150.0), mmToPt(150.0), mmToPt(150.0));
    QVERIFY(!planPhoto(spec, 1.5).isValid());
    spec.margins = QMarginsF(-1, 0, 0, 0);
    QVERIFY(!planPhoto(spec, 1.5).isValid());
    spec = a4Spec(PhotoSizing::FitPage);
    spec.paperSize = QSizeF();
    QVERIFY(!planPhoto(spec, 1.5).isValid());
}

void TestPhoto::layoutPlacesTheAdjustedImage()
{
    const PhotoPlan plan = planPhoto(exactSpec(100.0, 100.0), 1.5);
    ImageAdjust adjust;
    adjust.quarterTurns = 2;
    const Layout layout = photoLayout(plan, {}, adjust);
    QVERIFY(layout.isValid());
    QCOMPARE(layout.sheetCount(), 1);
    const Sheet &sheet = layout.sheets.front();
    QCOMPARE(sheet.size, plan.sheetSize);
    QCOMPARE(sheet.placements.size(), size_t(1));
    const Placement &placement = sheet.placements.front();
    QCOMPARE(placement.trim, plan.frame);
    QCOMPARE(placement.quarterTurns, 2);
    QCOMPARE(placement.source, storedShare(plan.share, adjust));
    QVERIFY(sheet.guides.empty() && sheet.labels.empty());
}

void TestPhoto::layoutMarksStayInsideMargins()
{
    // A centred 10 x 10 cm photo has room for every mark.
    const Layout centred = photoLayout(planPhoto(exactSpec(100.0, 100.0), 1.5));
    QCOMPARE(centred.sheets.front().cropMarks.size(), size_t(8));

    // Filling the page leaves no room inside the margins.
    const Layout filled = photoLayout(planPhoto(a4Spec(PhotoSizing::FillPage), 1.5));
    QVERIFY(filled.sheets.front().cropMarks.empty());

    // In the top-left corner only the right and bottom sides have room.
    PhotoSpec spec = exactSpec(100.0, 100.0);
    spec.alignment = Qt::AlignTop | Qt::AlignLeft;
    const Layout corner = photoLayout(planPhoto(spec, 1.0));
    const QRectF margin = QRectF(QPointF(0, 0), corner.sheets.front().size)
                              .marginsRemoved(spec.margins);
    QCOMPARE(corner.sheets.front().cropMarks.size(), size_t(4));
    for (const QLineF &line : corner.sheets.front().cropMarks) {
        QVERIFY(margin.contains(line.p1()));
        QVERIFY(margin.contains(line.p2()));
    }

    MarkOptions none;
    none.cropMarks = false;
    QVERIFY(photoLayout(planPhoto(exactSpec(100.0, 100.0), 1.5), none).sheets.front().cropMarks
                .empty());
}

void TestPhoto::layoutCutLinesFollowTheTrim()
{
    PhotoSpec spec = exactSpec(100.0, 100.0);
    spec.bleed = mmToPt(3.0);
    const PhotoPlan plan = planPhoto(spec, 1.0);
    QVERIFY(photoLayout(plan).sheets.front().cutLines.empty());

    MarkOptions marks;
    marks.cutLines = true;
    const Sheet sheet = photoLayout(plan, marks).sheets.front();
    QCOMPARE(sheet.cutLines.size(), size_t(4));
    // Down the left and right edges, then along the top and bottom, across the bleed.
    const QRectF bleedBox = plan.frame.marginsAdded(QMarginsF(1, 1, 1, 1) * mmToPt(3.0));
    QCOMPARE(sheet.cutLines[0], QLineF(plan.frame.left(), bleedBox.top(), plan.frame.left(),
                                       bleedBox.bottom()));
    QCOMPARE(sheet.cutLines[3], QLineF(bleedBox.left(), plan.frame.bottom(), bleedBox.right(),
                                       plan.frame.bottom()));
}

void TestPhoto::layoutOfInvalidPlanKeepsError()
{
    const PhotoPlan plan = planPhoto(exactSpec(200.0, 300.0), 1.5);
    const Layout layout = photoLayout(plan);
    QCOMPARE(layout.error, plan.error);
    QCOMPARE(layout.sheetCount(), 0);
}

void TestPhoto::bleedStaysInsideTheMargins()
{
    // Filling the sheet with 3 mm of bleed: the trim is 3 mm in from the margins.
    PhotoSpec spec = a4Spec(PhotoSizing::FillPage, OrientationMode::Portrait);
    spec.bleed = mmToPt(3.0);
    const PhotoPlan plan = planPhoto(spec, 1.5);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QVERIFY(nearMm(plan.frame.left(), 13.0));
    QVERIFY(nearMm(plan.frame.width(), 184.0));

    // 190 mm wide inside the margins: a 186 mm print fits, but not with 3 mm of bleed.
    PhotoSpec exact = exactSpec(186.0, 100.0);
    exact.orientation = OrientationMode::Portrait;
    QVERIFY(planPhoto(exact, 1.86).isValid());
    exact.bleed = mmToPt(3.0);
    QVERIFY(!planPhoto(exact, 1.86).isValid());

    exact.bleed = -1.0;
    QVERIFY(!planPhoto(exact, 1.86).isValid());
}

void TestPhoto::layoutDrawsIntoTheBleed()
{
    PhotoSpec spec = exactSpec(100.0, 100.0);
    spec.bleed = mmToPt(3.0);
    MarkOptions marks;
    marks.registrationMarks = true;
    const PhotoPlan plan = planPhoto(spec, 1.5);
    const Layout layout = photoLayout(plan, marks);
    const Sheet &sheet = layout.sheets.front();
    const Placement &placement = sheet.placements.front();

    const double b = mmToPt(3.0);
    QCOMPARE(placement.bleed, QMarginsF(b, b, b, b));
    QCOMPARE(placement.drawn(), plan.frame.marginsAdded(placement.bleed));
    QCOMPARE(sheet.trimBox, plan.frame);
    QCOMPARE(sheet.bleedBox, placement.drawn());
    // The square cut of a 3:2 image has picture to spare across, not down: the picture
    // grows by 106 / 100 so the bleed above and below is covered too.
    QVERIFY(near(placement.source.height(), 1.0));
    QVERIFY(near(placement.source.width(), 2.0 / 3.0));
    // Crop marks start past the bleed; registration marks sit on all four sides.
    for (const QLineF &line : sheet.cropMarks) {
        const QRectF clear = plan.frame.marginsAdded(placement.bleed);
        QVERIFY(!clear.contains(line.p1()) && !clear.contains(line.p2()));
    }
    QCOMPARE(sheet.registrationMarks.size(), size_t(4));
}

QTEST_GUILESS_MAIN(TestPhoto)
#include "tst_photo.moc"
