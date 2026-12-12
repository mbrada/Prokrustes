// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/text.h"

#include "core/units.h"

#include <QLocale>
#include <QTest>

#include <cmath>
#include <numbers>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-6;

bool near(QPointF a, QPointF b)
{
    return std::abs(a.x() - b.x()) < kTolerance && std::abs(a.y() - b.y()) < kTolerance;
}

// The point `p` of a text's box, from its centre as the text reads, on the sheet.
QPointF onSheet(const PictureText &text, QPointF p)
{
    // Clockwise on a sheet whose y axis points down.
    const double radians = text.angle * std::numbers::pi / 180.0;
    const double cos = std::cos(radians);
    const double sin = std::sin(radians);
    return text.centre + QPointF(p.x() * cos - p.y() * sin, p.x() * sin + p.y() * cos);
}

// The corners of a text's box on the sheet.
std::vector<QPointF> corners(const PictureText &text)
{
    const double x = text.size.width() / 2.0;
    const double y = text.size.height() / 2.0;
    return {onSheet(text, {-x, -y}), onSheet(text, {x, -y}), onSheet(text, {x, y}),
            onSheet(text, {-x, y})};
}

bool inside(const QRectF &rect, QPointF p)
{
    return p.x() >= rect.left() - kTolerance && p.x() <= rect.right() + kTolerance
           && p.y() >= rect.top() - kTolerance && p.y() <= rect.bottom() + kTolerance;
}

// One sheet with one picture of `image` in `trim`, turned `turns` quarters on the sheet.
Layout onePicture(const QRectF &trim, int turns, int image = 0, bool back = false)
{
    Sheet sheet;
    sheet.size = QSizeF(595, 842);
    sheet.back = back;
    Placement placement;
    placement.image = image;
    placement.trim = trim;
    placement.source = QRectF(0, 0, 1, 1);
    placement.quarterTurns = turns;
    sheet.placements.push_back(placement);
    Layout layout;
    layout.sheets.push_back(sheet);
    return layout;
}

GridImage photo(const QString &name = QStringLiteral("IMG_0042.jpg"), QDate taken = {})
{
    return {QSizeF(3000, 2000), {}, {}, name, taken};
}

TextSettings captionOf(CaptionContent content, Qt::Alignment alignment = Qt::AlignBottom
                                                                         | Qt::AlignRight)
{
    TextSettings text;
    text.caption.content = content;
    text.caption.alignment = alignment;
    return text;
}

TextSettings watermarkOf(const QString &words)
{
    TextSettings text;
    text.watermark.text = words;
    return text;
}

} // namespace

class TestText : public QObject
{
    Q_OBJECT

private slots:
    void cleanup() { QLocale::setDefault(QLocale::c()); }

    void isOnOnlyWithSomethingToSay()
    {
        TextSettings text;
        QVERIFY(!text.isOn());
        text.caption.content = CaptionContent::Text;
        text.caption.text = QStringLiteral("  ");
        QVERIFY(!text.caption.isOn());
        text.caption.text = QStringLiteral("© 2026");
        QVERIFY(text.caption.isOn());
        QVERIFY(captionOf(CaptionContent::FileName).isOn());
        QVERIFY(!watermarkOf(QStringLiteral(" \t")).isOn());
        QVERIFY(watermarkOf(QStringLiteral("PROOF")).isOn());
    }

    void datesHaveTheYearInFull()
    {
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        QCOMPARE(captionDate(QDate(2026, 3, 5)), QStringLiteral("3/5/2026"));
        QLocale::setDefault(QLocale(QLocale::Czech, QLocale::CzechRepublic));
        QVERIFY(captionDate(QDate(2026, 3, 5)).contains(QStringLiteral("2026")));
        QCOMPARE(captionDate(QDate()), QString());
    }

    void captionSays_data()
    {
        QTest::addColumn<int>("content");
        QTest::addColumn<QDate>("taken");
        QTest::addColumn<QString>("expected");
        const QDate day(2026, 12, 12);
        const QString date = captionDate(day);
        const auto row = [](const char *name, CaptionContent content, QDate taken,
                            const QString &expected) {
            QTest::newRow(name) << static_cast<int>(content) << taken << expected;
        };
        row("none", CaptionContent::None, day, QString());
        row("name", CaptionContent::FileName, day, QStringLiteral("IMG_0042.jpg"));
        row("date", CaptionContent::DateTaken, day, date);
        row("no date", CaptionContent::DateTaken, QDate(), QString());
        row("name and date", CaptionContent::NameAndDate, day,
            QStringLiteral("IMG_0042.jpg, ") + date);
        row("name without a date", CaptionContent::NameAndDate, QDate(),
            QStringLiteral("IMG_0042.jpg"));
        row("text", CaptionContent::Text, day, QStringLiteral("© Jan"));
    }

    void captionSays()
    {
        QFETCH(int, content);
        QFETCH(QDate, taken);
        QFETCH(QString, expected);
        CaptionSettings caption;
        caption.content = static_cast<CaptionContent>(content);
        caption.text = QStringLiteral("  © Jan ");
        QCOMPARE(captionText(caption, QStringLiteral("IMG_0042.jpg"), taken), expected);
    }

    // The bottom-right corner of the caption's box lies in the corner of the photo that is
    // its bottom-right one when it stands upright, inside it by the inset, however the
    // photo lies on the sheet.
    void captionSitsOnTheUprightPhoto_data()
    {
        QTest::addColumn<QRectF>("trim");
        QTest::addColumn<int>("turns");
        QTest::addColumn<int>("imageTurns");
        QTest::addColumn<QPointF>("corner");
        const QRectF wide(100, 50, 300, 200);
        const QRectF tall(100, 50, 200, 300);
        const double inset = captionInset(kDefaultCaptionSize);
        QTest::newRow("upright") << wide << 0 << 0
                                 << QPointF(wide.right() - inset, wide.bottom() - inset);
        // Turned clockwise, its bottom lies on the left.
        QTest::newRow("turned to fit") << tall << 1 << 0
                                       << QPointF(tall.left() + inset, tall.bottom() - inset);
        QTest::newRow("on its head") << wide << 2 << 0
                                     << QPointF(wide.left() + inset, wide.top() + inset);
        QTest::newRow("turned back") << tall << 3 << 0
                                     << QPointF(tall.right() - inset, tall.top() + inset);
        // Turned by its adjustment, the photo stands as it was turned.
        QTest::newRow("turned by hand") << tall << 1 << 1
                                        << QPointF(tall.right() - inset, tall.bottom() - inset);
        QTest::newRow("by hand and to fit") << wide << 2 << 1
                                            << QPointF(wide.left() + inset, wide.bottom() - inset);
    }

    void captionSitsOnTheUprightPhoto()
    {
        QFETCH(QRectF, trim);
        QFETCH(int, turns);
        QFETCH(int, imageTurns);
        QFETCH(QPointF, corner);
        Layout layout = onePicture(trim, turns);
        GridImage image = photo();
        image.adjust.quarterTurns = imageTurns;
        addPictureText(layout, {image}, captionOf(CaptionContent::FileName));
        QCOMPARE(layout.sheets[0].texts.size(), size_t(1));
        const PictureText &caption = layout.sheets[0].texts[0];
        QCOMPARE(caption.text, QStringLiteral("IMG_0042.jpg"));
        QCOMPARE(caption.angle, 90.0 * (turns - imageTurns));
        QCOMPARE(caption.alignment, Qt::AlignRight | Qt::AlignVCenter);
        QCOMPARE(caption.fontSize, kDefaultCaptionSize);
        QCOMPARE(caption.clip, trim);
        const QPointF end =
            onSheet(caption, {caption.size.width() / 2.0, caption.size.height() / 2.0});
        QVERIFY2(near(end, corner),
                 qPrintable(QStringLiteral("(%1, %2)").arg(end.x()).arg(end.y())));
        for (const QPointF &p : corners(caption))
            QVERIFY(inside(trim, p));
    }

    void captionGoesAtTheTopToo()
    {
        const QRectF trim(0, 0, 300, 200);
        Layout layout = onePicture(trim, 0);
        TextSettings text = captionOf(CaptionContent::FileName, Qt::AlignTop | Qt::AlignLeft);
        text.caption.fontSize = 20.0;
        addPictureText(layout, {photo()}, text);
        const PictureText &caption = layout.sheets[0].texts.at(0);
        const double inset = captionInset(20.0);
        QVERIFY(inset > captionInset(kDefaultCaptionSize));
        QVERIFY(near(onSheet(caption, {-caption.size.width() / 2.0, -caption.size.height() / 2.0}),
                     QPointF(inset, inset)));
        QCOMPARE(caption.alignment, Qt::AlignLeft | Qt::AlignVCenter);
        QCOMPARE(caption.size.width(), 300.0 - 2.0 * inset);
    }

    void captionInTheMiddleOfTheEdge()
    {
        const QRectF trim(0, 0, 300, 200);
        Layout layout = onePicture(trim, 0);
        addPictureText(layout, {photo()},
                       captionOf(CaptionContent::FileName, Qt::AlignBottom | Qt::AlignHCenter));
        const PictureText &caption = layout.sheets[0].texts.at(0);
        QCOMPARE(caption.centre.x(), 150.0);
        QCOMPARE(caption.alignment, Qt::AlignHCenter | Qt::AlignVCenter);
    }

    void noCaptionWhereItDoesNotFit()
    {
        Layout layout = onePicture(QRectF(0, 0, 12, 12), 0);
        addPictureText(layout, {photo()}, captionOf(CaptionContent::FileName));
        QVERIFY(layout.sheets[0].texts.empty());
    }

    void noCaptionWithNothingToSay()
    {
        Layout layout = onePicture(QRectF(0, 0, 300, 200), 0);
        addPictureText(layout, {photo()}, captionOf(CaptionContent::DateTaken));
        QVERIFY(layout.sheets[0].texts.empty());
        addPictureText(layout, {photo()}, TextSettings());
        QVERIFY(layout.sheets[0].texts.empty());
    }

    // A back shows the other side of a photo, and an image the layout does not know has no
    // name: the watermark alone.
    void backsAndUnknownImagesGetTheWatermarkAlone()
    {
        TextSettings text = captionOf(CaptionContent::FileName);
        text.watermark.text = QStringLiteral("PROOF");
        for (const Layout &start : {onePicture(QRectF(0, 0, 300, 200), 0, 0, true),
                                    onePicture(QRectF(0, 0, 300, 200), 0, 5)}) {
            Layout layout = start;
            addPictureText(layout, {photo()}, text);
            QCOMPARE(layout.sheets[0].texts.size(), size_t(1));
            QCOMPARE(layout.sheets[0].texts[0].text, QStringLiteral("PROOF"));
        }
    }

    void captionLiesOverTheWatermark()
    {
        Layout layout = onePicture(QRectF(0, 0, 300, 200), 0);
        TextSettings text = captionOf(CaptionContent::FileName);
        text.watermark.text = QStringLiteral("PROOF");
        addPictureText(layout, {photo()}, text);
        QCOMPARE(layout.sheets[0].texts.size(), size_t(2));
        QCOMPARE(layout.sheets[0].texts[0].text, QStringLiteral("PROOF"));
        QCOMPARE(layout.sheets[0].texts[1].text, QStringLiteral("IMG_0042.jpg"));
    }

    // Corner to corner, rising on the upright photo, and wholly inside it.
    void watermarkCrossesThePhoto_data()
    {
        QTest::addColumn<QRectF>("trim");
        QTest::addColumn<int>("turns");
        QTest::newRow("landscape") << QRectF(20, 30, 300, 200) << 0;
        QTest::newRow("portrait") << QRectF(20, 30, 200, 300) << 0;
        QTest::newRow("square") << QRectF(0, 0, 200, 200) << 0;
        QTest::newRow("strip") << QRectF(0, 0, 600, 60) << 0;
        QTest::newRow("turned") << QRectF(20, 30, 200, 300) << 1;
        QTest::newRow("on its head") << QRectF(20, 30, 300, 200) << 2;
        QTest::newRow("turned back") << QRectF(20, 30, 200, 300) << 3;
    }

    void watermarkCrossesThePhoto()
    {
        QFETCH(QRectF, trim);
        QFETCH(int, turns);
        Layout layout = onePicture(trim, turns);
        TextSettings text = watermarkOf(QStringLiteral("  PROOF "));
        text.watermark.ink = TextInk::Black;
        text.watermark.opacity = 40;
        addPictureText(layout, {photo()}, text);
        QCOMPARE(layout.sheets[0].texts.size(), size_t(1));
        const PictureText &watermark = layout.sheets[0].texts[0];
        QCOMPARE(watermark.text, QStringLiteral("PROOF"));
        QCOMPARE(watermark.centre, trim.center());
        QCOMPARE(watermark.fontSize, 0.0);
        QVERIFY(watermark.bold);
        QCOMPARE(watermark.ink, TextInk::Black);
        QCOMPARE(watermark.opacity, 0.4);
        QCOMPARE(watermark.clip, trim);
        const QSizeF upright = turns % 2 ? trim.size().transposed() : trim.size();
        QCOMPARE(watermark.size.height(), 0.2 * std::min(upright.width(), upright.height()));
        const double rise =
            std::atan2(upright.height(), upright.width()) * 180.0 / std::numbers::pi;
        QCOMPARE(watermark.angle, 90.0 * turns - rise);
        for (const QPointF &p : corners(watermark))
            QVERIFY(inside(trim, p));
        // Longer than half the diagonal, so it reads across the photo.
        QVERIFY(watermark.size.width()
                > 0.5 * std::hypot(upright.width(), upright.height()) * 0.9);
    }

    void watermarkIsWhiteOrBlack()
    {
        Layout layout = onePicture(QRectF(0, 0, 300, 200), 0);
        TextSettings text = watermarkOf(QStringLiteral("PROOF"));
        text.watermark.ink = TextInk::BlackOnPaper;
        text.watermark.opacity = 500;
        addPictureText(layout, {photo()}, text);
        QCOMPARE(layout.sheets[0].texts.at(0).ink, TextInk::Black);
        QCOMPARE(layout.sheets[0].texts.at(0).opacity, 1.0);
    }
};

QTEST_GUILESS_MAIN(TestText)
#include "tst_text.moc"
