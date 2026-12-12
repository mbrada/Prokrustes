// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/paper.h"
#include "core/units.h"

#include <QTest>

using namespace cs::core;

class TestPaper : public QObject
{
    Q_OBJECT

private slots:
    void lookupByKey();
    void photoSizes();
    void lookupBySize();
    void parsesSizes_data();
    void parsesSizes();
};

void TestPaper::lookupByKey()
{
    const PaperFormat *a4 = findPaperFormat(u"a4");
    QVERIFY(a4);
    QCOMPARE(a4->widthMm, 210.0);
    QCOMPARE(a4->heightMm, 297.0);

    const PaperFormat *letter = findPaperFormat(u"LETTER");
    QVERIFY(letter);
    QCOMPARE(letter->sizePt(), QSizeF(612.0, 792.0));

    QVERIFY(!findPaperFormat(u"B5"));
}

void TestPaper::photoSizes()
{
    const PaperFormat *photo = findPaperFormat(u"10x15cm");
    QVERIFY(photo);
    QCOMPARE(QString::fromUtf8(photo->label), QStringLiteral("10 × 15 cm"));
    QCOMPARE(findPaperFormat(u"4x6in")->sizePt(), QSizeF(288.0, 432.0));
    // Every format is upright and has a label.
    for (const PaperFormat &format : paperFormats()) {
        QVERIFY(format.widthMm <= format.heightMm);
        QVERIFY(qstrlen(format.label) > 0);
    }
}

void TestPaper::lookupBySize()
{
    QCOMPARE(findPaperFormat(QSizeF(mmToPt(210.0), mmToPt(297.0)))->key, "A4");
    QCOMPARE(findPaperFormat(QSizeF(mmToPt(297.0), mmToPt(210.0)))->key, "A4");
    QCOMPARE(findPaperFormat(QSizeF(288.0, 432.0))->key, "4x6in");
    QCOMPARE(findPaperFormat(QSizeF(mmToPt(100.0), mmToPt(150.0)))->key, "10x15cm");
    QVERIFY(!findPaperFormat(QSizeF(mmToPt(210.0), mmToPt(298.0))));
    QVERIFY(!findPaperFormat(QSizeF()));
}

void TestPaper::parsesSizes_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QSizeF>("sizeMm"); // empty when the text is not a size

    QTest::newRow("key") << "a3" << QSizeF(297, 420);
    QTest::newRow("photo key") << "13x18cm" << QSizeF(130, 180);
    QTest::newRow("mm") << "100x150mm" << QSizeF(100, 150);
    QTest::newRow("no unit") << "100x150" << QSizeF(100, 150);
    QTest::newRow("inches") << "4 x 6 in" << QSizeF(101.6, 152.4);
    QTest::newRow("times sign") << "21×29,7cm" << QSizeF(210, 297);
    QTest::newRow("both units") << "10cm X 15cm" << QSizeF(100, 150);
    QTest::newRow("mixed units") << "100mm x 15cm" << QSizeF(100, 150);
    QTest::newRow("landscape") << "150x100mm" << QSizeF(150, 100);
    QTest::newRow("unknown key") << "B5" << QSizeF();
    QTest::newRow("one side") << "100x" << QSizeF();
    QTest::newRow("zero") << "0x150mm" << QSizeF();
    QTest::newRow("bad unit") << "10x15km" << QSizeF();
}

void TestPaper::parsesSizes()
{
    QFETCH(QString, text);
    QFETCH(QSizeF, sizeMm);

    const std::optional<QSizeF> size = parsePaperSize(text);
    QCOMPARE(size.has_value(), !sizeMm.isEmpty());
    if (size) {
        QVERIFY2(qAbs(ptToMm(size->width()) - sizeMm.width()) < 1e-9,
                 qPrintable(QString::number(ptToMm(size->width()))));
        QVERIFY2(qAbs(ptToMm(size->height()) - sizeMm.height()) < 1e-9,
                 qPrintable(QString::number(ptToMm(size->height()))));
    }
}

QTEST_GUILESS_MAIN(TestPaper)
#include "tst_paper.moc"
