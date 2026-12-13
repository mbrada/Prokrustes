// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/contact.h"
#include "core/paper.h"
#include "core/units.h"

#include <QTest>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-6;

bool nearMm(double pt, double mm)
{
    return qAbs(ptToMm(pt) - mm) < kTolerance;
}

// 4 x 5 cells with 5 mm gaps on portrait A4 with 10 mm margins.
ContactSpec a4Spec()
{
    ContactSpec spec;
    spec.grid.paperSize = findPaperFormat(u"A4")->sizePt();
    const double margin = mmToPt(10.0);
    spec.grid.margins = QMarginsF(margin, margin, margin, margin);
    spec.grid.orientation = OrientationMode::Portrait;
    spec.grid.cells = GridCells::Count;
    spec.grid.columns = 4;
    spec.grid.rows = 5;
    spec.grid.columnGap = mmToPt(5.0);
    spec.grid.rowGap = mmToPt(5.0);
    return spec;
}

std::vector<GridImage> photos(int count)
{
    std::vector<GridImage> images;
    for (int i = 0; i < count; ++i)
        images.push_back({QSizeF(300, 200), {}, QStringLiteral("photo-%1.jpg").arg(i), {}, {}});
    return images;
}

int captionCount(const Sheet &sheet)
{
    int count = 0;
    for (const SheetLabel &label : sheet.labels)
        count += label.text.startsWith(u"photo-") ? 1 : 0;
    return count;
}

} // namespace

class TestContact : public QObject
{
    Q_OBJECT

private slots:
    void planLeavesRoomForHeaderAndCaptions();
    void planWithoutCaptions();
    void photosAreFittedAsTheyAre();
    void layoutLabelsEveryPhotoAndPage();
    void layoutWithoutTitle();
    void autoOrientationCountsTheCaptions();
    void cellsTooSmallForCaptions();
    void invalidGridKeepsItsError();
    void captionShowsNameAndPixels();
    void layoutCaptionsImagesByTheirNames();
};

void TestContact::planLeavesRoomForHeaderAndCaptions()
{
    const ContactPlan plan = planContactSheet(a4Spec());
    QVERIFY2(plan.isValid(), qPrintable(plan.error()));
    // The header sits on the top margin; the grid starts 10 mm lower.
    QVERIFY(nearMm(plan.header.top(), 10.0));
    QVERIFY(nearMm(plan.header.left(), 10.0));
    QVERIFY(nearMm(plan.header.width(), 190.0));
    QVERIFY(plan.header.bottom() < plan.grid.cells[0].top());
    QVERIFY(nearMm(plan.grid.cells[0].top(), 20.0));
    // Cells of (190 - 15) / 4 by (267 - 20) / 5 mm, less 8 mm for the caption.
    QVERIFY(nearMm(plan.grid.cellSize.width(), 43.75));
    QVERIFY(nearMm(plan.grid.cellSize.height(), 247.0 / 5.0 - 8.0));
    QVERIFY(nearMm(plan.grid.cells[0].height(), 247.0 / 5.0 - 8.0));
    QCOMPARE(plan.captions.size(), plan.grid.cells.size());
    // Each caption below its cell, inside the old cell.
    for (size_t i = 0; i < plan.captions.size(); ++i) {
        const QRectF &cell = plan.grid.cells[i];
        const QRectF &caption = plan.captions[i];
        QVERIFY(caption.top() > cell.bottom());
        QVERIFY(nearMm(caption.bottom(), ptToMm(cell.bottom()) + 8.0));
        QCOMPARE(caption.left(), cell.left());
        QCOMPARE(caption.width(), cell.width());
    }
    // The last row still ends on the bottom margin.
    QVERIFY(nearMm(plan.captions.back().bottom(), 287.0));
    QCOMPARE(plan.grid.margins, a4Spec().grid.margins);
}

void TestContact::planWithoutCaptions()
{
    ContactSpec spec = a4Spec();
    spec.captions = false;
    const ContactPlan plan = planContactSheet(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error()));
    QVERIFY(plan.captions.empty());
    QVERIFY(nearMm(plan.grid.cellSize.height(), 247.0 / 5.0));
}

void TestContact::photosAreFittedAsTheyAre()
{
    ContactSpec spec = a4Spec();
    spec.grid.sizing = CellSizing::Fill;
    spec.grid.bleed = mmToPt(3.0);
    spec.grid.autoRotate = true;
    const ContactPlan plan = planContactSheet(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error()));
    const Layout layout = contactLayout(plan, photos(1), QString());
    const Placement &placement = layout.sheets[0].placements[0];
    QCOMPARE(placement.source, QRectF(0, 0, 1, 1));
    QCOMPARE(placement.quarterTurns, 0);
    QCOMPARE(placement.bleed, QMarginsF());
    QVERIFY(plan.grid.cells[0].contains(placement.trim));
    const Sheet &sheet = layout.sheets[0];
    QVERIFY(sheet.cropMarks.empty() && sheet.cutLines.empty() && sheet.registrationMarks.empty());
}

void TestContact::layoutLabelsEveryPhotoAndPage()
{
    const ContactPlan plan = planContactSheet(a4Spec());
    const Layout layout = contactLayout(plan, photos(25), QStringLiteral("Holidays 2026"));
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(captionCount(layout.sheets[0]), 20);
    QCOMPARE(captionCount(layout.sheets[1]), 5);
    for (int page = 0; page < 2; ++page) {
        const auto &labels = layout.sheets[size_t(page)].labels;
        QCOMPARE(labels[0].text, QStringLiteral("Holidays 2026"));
        QVERIFY(labels[0].alignment & Qt::AlignLeft);
        QVERIFY(plan.header.contains(labels[0].box));
        QCOMPARE(labels[1].text, QStringLiteral("Page %1 of 2").arg(page + 1));
        QVERIFY(labels[1].alignment & Qt::AlignRight);
        QCOMPARE(labels[1].box, plan.header);
        // The title leaves the page number its own room.
        QVERIFY(labels[0].box.right() < labels[1].box.right());
    }
    // The sixth photo is the second of the second row; its caption sits below its cell.
    const SheetLabel &caption = layout.sheets[0].labels[2 + 5];
    QCOMPARE(caption.text, QStringLiteral("photo-5.jpg"));
    QCOMPARE(caption.box, plan.captions[5]);
    QVERIFY(caption.alignment & Qt::AlignTop);
    QCOMPARE(layout.sheets[1].labels[2].text, QStringLiteral("photo-20.jpg"));
}

void TestContact::layoutWithoutTitle()
{
    std::vector<GridImage> images = photos(2);
    images[1].caption.clear();
    const Layout layout = contactLayout(planContactSheet(a4Spec()), images, QString());
    const auto &labels = layout.sheets[0].labels;
    QCOMPARE(labels.size(), size_t(2)); // the page number and one caption
    QCOMPARE(labels[0].text, QStringLiteral("Page 1 of 1"));
    QCOMPARE(labels[1].text, QStringLiteral("photo-0.jpg"));
}

void TestContact::autoOrientationCountsTheCaptions()
{
    // 4 x 5 cells on landscape A4 are 65.5 x 32 mm, but only 24 mm tall without the
    // caption: a 3:2 photo shows 36 x 24 mm there, 43.75 x 29.2 mm on portrait A4.
    ContactSpec spec = a4Spec();
    spec.grid.orientation = OrientationMode::Auto;
    QCOMPARE(planContactSheet(spec, 1.5).grid.orientation, Orientation::Portrait);
    // Without captions the wide cells print it larger.
    spec.captions = false;
    QCOMPARE(planContactSheet(spec, 1.5).grid.orientation, Orientation::Landscape);
    // Both orientations keep the header above the grid and the real margins.
    spec.captions = true;
    const ContactPlan plan = planContactSheet(spec, 1.5);
    QVERIFY(nearMm(plan.header.top(), 10.0));
    QCOMPARE(plan.grid.margins, spec.grid.margins);
}

void TestContact::cellsTooSmallForCaptions()
{
    ContactSpec spec = a4Spec();
    spec.grid.rows = 25; // 267 mm for 25 rows with 5 mm gaps: 5.9 mm each
    ContactPlan plan = planContactSheet(spec);
    QVERIFY(!plan.isValid());
    QVERIFY(plan.error().contains(u"captions"));
    spec.captions = false;
    plan = planContactSheet(spec);
    QVERIFY2(plan.isValid(), qPrintable(plan.error()));
}

void TestContact::invalidGridKeepsItsError()
{
    ContactSpec spec = a4Spec();
    spec.grid.columns = 0;
    const ContactPlan plan = planContactSheet(spec);
    QVERIFY(!plan.isValid());
    const Layout layout = contactLayout(plan, photos(3), QStringLiteral("x"));
    QCOMPARE(layout.error, plan.error());
    QCOMPARE(layout.sheetCount(), 0);
}

void TestContact::captionShowsNameAndPixels()
{
    QCOMPARE(contactCaption(QStringLiteral("IMG_0042.jpg"), QSize(6000, 4000)),
             QStringLiteral("IMG_0042.jpg\n6000 × 4000 px"));
    QCOMPARE(contactCaption(QStringLiteral("broken.jpg"), QSize()),
             QStringLiteral("broken.jpg"));
}

void TestContact::layoutCaptionsImagesByTheirNames()
{
    // An image without a caption of its own is named with its size in pixels; a drawing,
    // whose natural size is no pixel count, and an unreadable file by their names alone.
    std::vector<GridImage> images(4);
    images[0] = {QSizeF(6000, 4000), {}, {}, QStringLiteral("IMG_0042.jpg"), {}};
    images[1] = {QSizeF(252, 360), {}, {}, QStringLiteral("logo.svg"), {}, true};
    images[2] = {QSizeF(), {}, {}, QStringLiteral("broken.jpg"), {}};
    images[3] = {QSizeF(300, 200), {}, QStringLiteral("Own caption"), QStringLiteral("x.jpg"), {}};
    const Layout layout = contactLayout(planContactSheet(a4Spec()), images, QString());
    QStringList captions;
    for (const SheetLabel &label : layout.sheets[0].labels)
        captions << label.text;
    QCOMPARE(captions, QStringList({QStringLiteral("Page 1 of 1"),
                                    QStringLiteral("IMG_0042.jpg\n6000 × 4000 px"),
                                    QStringLiteral("logo.svg"), QStringLiteral("broken.jpg"),
                                    QStringLiteral("Own caption")}));
    // Without room for captions there are none.
    ContactSpec spec = a4Spec();
    spec.captions = false;
    QCOMPARE(contactLayout(planContactSheet(spec), images, QString()).sheets[0].labels.size(),
             size_t(1));
}

QTEST_GUILESS_MAIN(TestContact)
#include "tst_contact.moc"
