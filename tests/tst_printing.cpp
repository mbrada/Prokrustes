// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/printing.h"
#include "core/paper.h"
#include "core/printing.h"
#include "core/units.h"

#include <QTest>

#include <algorithm>
#include <cmath>

using namespace cs;
using core::mmToPt;

namespace {

bool near(double a, double b)
{
    return std::abs(a - b) < 1e-6;
}

bool near(const QMarginsF &a, const QMarginsF &b)
{
    return near(a.left(), b.left()) && near(a.top(), b.top()) && near(a.right(), b.right())
           && near(a.bottom(), b.bottom());
}

QSizeF paper(const char *key)
{
    return core::findPaperFormat(QString::fromLatin1(key))->sizePt();
}

} // namespace

class TestPrinting : public QObject
{
    Q_OBJECT

private slots:
    void marginsPerSide();
    void squareFitsThePaper();
    void calibrationPage();
    void actualSizeOptions();
};

void TestPrinting::marginsPerSide()
{
    // An inkjet that needs 12 mm at the bottom of the paper and 3 mm elsewhere.
    const QMarginsF hardware(mmToPt(3.0), mmToPt(3.0), mmToPt(3.0), mmToPt(12.0));
    const double margin = mmToPt(5.0);
    QVERIFY(near(core::printerMargins(hardware, core::Orientation::Portrait, margin),
                 QMarginsF(margin, margin, margin, mmToPt(12.0))));
    // Turned, the bottom may end up left or right.
    QVERIFY(near(core::printerMargins(hardware, core::Orientation::Landscape, margin),
                 QMarginsF(mmToPt(12.0), margin, mmToPt(12.0), margin)));
    // A wide margin wins on every side.
    QVERIFY(near(core::printerMargins(hardware, core::Orientation::Portrait, mmToPt(20.0)),
                 QMarginsF(mmToPt(20.0), mmToPt(20.0), mmToPt(20.0), mmToPt(20.0))));
    // Borderless: nothing to keep clear of.
    QVERIFY(near(core::printerMargins({}, core::Orientation::Landscape, 0.0), QMarginsF()));
}

void TestPrinting::squareFitsThePaper()
{
    QVERIFY(near(core::calibrationSquareSide(paper("A4")), mmToPt(100.0)));
    QVERIFY(near(core::calibrationSquareSide(paper("Letter")), mmToPt(100.0)));
    QVERIFY(near(core::calibrationSquareSide(paper("A5")), mmToPt(100.0)));
    // Too narrow for 100 mm with its scale.
    QVERIFY(near(core::calibrationSquareSide(paper("10x15cm")), mmToPt(50.0)));
    // Either way round.
    QVERIFY(near(core::calibrationSquareSide(paper("10x15cm").transposed()), mmToPt(50.0)));
    QCOMPARE(core::calibrationSquareSide(QSizeF(mmToPt(60.0), mmToPt(60.0))), 0.0);
}

void TestPrinting::calibrationPage()
{
    const core::Layout layout = core::calibrationLayout(paper("A4"));
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 1);
    const core::Sheet &sheet = layout.sheets.front();
    QCOMPARE(sheet.size, paper("A4"));
    QVERIFY(sheet.placements.empty());
    QVERIFY(sheet.trimBox.isEmpty());

    // The square: 100 mm sides in the middle across.
    const double side = mmToPt(100.0);
    QRectF square;
    for (int i = 0; i < 4; ++i) {
        const QLineF &edge = sheet.cutLines[static_cast<size_t>(i)];
        QVERIFY(near(edge.length(), side));
        square |= QRectF(edge.p1(), edge.p2()).normalized();
    }
    QVERIFY(near(square.width(), side));
    QVERIFY(near(square.height(), side));
    QVERIFY(near(square.center().x(), sheet.size.width() / 2.0));
    // A tick for every millimetre along two edges, outside the square.
    QCOMPARE(sheet.cutLines.size(), size_t(4 + 2 * 101));
    for (size_t i = 4; i < sheet.cutLines.size(); ++i) {
        const QLineF &tick = sheet.cutLines[i];
        QVERIFY(tick.length() <= mmToPt(4.0) + 1e-6);
        QVERIFY(!square.adjusted(0.1, 0.1, -0.1, -0.1).contains(tick.p2()));
    }
    // Numbers every 10 mm on both scales, a title and how to read the page, all on it.
    QCOMPARE(sheet.labels.size(), size_t(2 * 11 + 2));
    const QRectF page(QPointF(), sheet.size);
    for (const core::SheetLabel &label : sheet.labels)
        QVERIFY(page.contains(label.box));
    QVERIFY(std::any_of(sheet.labels.cbegin(), sheet.labels.cend(),
                        [](const core::SheetLabel &label) {
                            return label.text.contains(QStringLiteral("exactly 100 mm"));
                        }));

    // Landscape paper gives an upright page; tiny paper an error.
    QCOMPARE(core::calibrationLayout(paper("A4").transposed()).sheets.front().size,
             paper("A4"));
    const core::Layout small = core::calibrationLayout(paper("10x15cm"));
    QCOMPARE(small.sheets.front().cutLines.size(), size_t(4 + 2 * 51));
    const core::Layout tiny = core::calibrationLayout(QSizeF(mmToPt(60.0), mmToPt(60.0)));
    QVERIFY(!tiny.isValid());
    QVERIFY(tiny.sheets.empty());
}

void TestPrinting::actualSizeOptions()
{
    QCOMPARE(app::actualSizeOptions({}),
             QStringList({QStringLiteral("print-scaling"), QStringLiteral("none"),
                          QStringLiteral("fit-to-page"), QStringLiteral("false")}));
    // What the print dialog chose stays; scaling is replaced where it is.
    const QStringList chosen = {QStringLiteral("print-scaling"), QStringLiteral("fit"),
                                QStringLiteral("media"), QStringLiteral("A4")};
    QCOMPARE(app::actualSizeOptions(chosen),
             QStringList({QStringLiteral("print-scaling"), QStringLiteral("none"),
                          QStringLiteral("media"), QStringLiteral("A4"),
                          QStringLiteral("fit-to-page"), QStringLiteral("false")}));
}

QTEST_GUILESS_MAIN(TestPrinting)
#include "tst_printing.moc"
