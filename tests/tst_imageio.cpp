// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/drawing.h"
#include "render/imageio.h"
#include "render/pdf_boxes.h"
#include "render/printimages.h"

#include <QColorSpace>
#include <QFile>
#include <QImageReader>
#include <QImageWriter>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <cstdlib>

using namespace pk::render;

namespace {

// The whole picture `index` of `parts`, as a placement of all of it gets it.
QImage wholeImage(const PartSource &parts, int index)
{
    pk::core::Placement placement;
    placement.image = index;
    placement.source = QRectF(0, 0, 1, 1);
    return parts(placement).image;
}

} // namespace

class TestImageIo : public QObject
{
    Q_OBJECT

private slots:
    void previewOfLargeImageIsSmall_data();
    void previewOfLargeImageIsSmall();
    void previewKeepsSmallImage();
    void previewAppliesExifOrientation();
    void previewReportsNonImage();
    void loadAppliesExifOrientation();
    void sizeComesFromTheHeader();
    void loadForPrintScalesDown_data();
    void loadForPrintScalesDown();
    void loadForPrintNeverEnlarges();
    void loadForPrintTurnsTheMinimum();
    void printImagesLoadWhatThePrintNeeds();
    void printImagesKeepRecentOnes();
    void printImagesGetTheirTones();
    void printImagesReadBandsOfLargePictures();
    void printImagesReadOtherLargePicturesWhole();
    void sortsNamesNaturally();
    void sourcePathsNamePages();
    void svgPrintsSharpAtAnySize();
    void drawingRenderSizeHasALimit();
    void pdfPagesAreSources();
    void pdfPagesRenderTurned();
    void pdfTrimBoxIsTheCrop();
    void foldersListDrawings();
    void readsPhonePictures_data();
    void readsPhonePictures();

private:
    QString writeImage(const QString &name, QSize size, const char *format,
                       QImageIOHandler::Transformations transformation = {});

    QTemporaryDir m_dir;
};

QString TestImageIo::writeImage(const QString &name, QSize size, const char *format,
                                QImageIOHandler::Transformations transformation)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(QColor(0x1d, 0x4e, 0x89));
    const QString path = m_dir.filePath(name);
    QImageWriter writer(path, format);
    writer.setTransformation(transformation);
    return writer.write(image) ? path : QString();
}

void TestImageIo::previewOfLargeImageIsSmall_data()
{
    QTest::addColumn<QString>("format");
    QTest::newRow("png (decoded in full, then scaled)") << QStringLiteral("png");
    QTest::newRow("jpeg (decoded at reduced size)") << QStringLiteral("jpeg");
}

void TestImageIo::previewOfLargeImageIsSmall()
{
    QFETCH(QString, format);
    const QString path = writeImage(QStringLiteral("large.") + format, QSize(1600, 1200),
                                    qPrintable(format));
    QVERIFY(!path.isEmpty());

    const ImagePreview preview = loadImagePreview(path, 256);
    QVERIFY2(preview.error.isEmpty(), qPrintable(preview.error));
    QCOMPARE(preview.pixelSize, QSize(1600, 1200));
    QCOMPARE(preview.thumbnail.size(), QSize(256, 192));
}

void TestImageIo::previewKeepsSmallImage()
{
    const QString path = writeImage(QStringLiteral("small.png"), QSize(100, 50), "png");
    const ImagePreview preview = loadImagePreview(path, 256);
    QCOMPARE(preview.pixelSize, QSize(100, 50));
    QCOMPARE(preview.thumbnail.size(), QSize(100, 50));
}

void TestImageIo::previewAppliesExifOrientation()
{
    // Stored 400 x 200 with "rotate 90°" in EXIF, as cameras save portrait photos.
    const QString path = writeImage(QStringLiteral("rotated.jpg"), QSize(400, 200), "jpeg",
                                    QImageIOHandler::TransformationRotate90);
    QVERIFY(!path.isEmpty());

    const ImagePreview preview = loadImagePreview(path, 100);
    QCOMPARE(preview.pixelSize, QSize(200, 400));
    QCOMPARE(preview.thumbnail.size(), QSize(50, 100));
}

void TestImageIo::previewReportsNonImage()
{
    QFile file(m_dir.filePath(QStringLiteral("notes.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("not an image\n");
    file.close();

    const ImagePreview preview = loadImagePreview(file.fileName(), 256);
    QVERIFY(!preview.error.isEmpty());
    QVERIFY(preview.thumbnail.isNull());
}

void TestImageIo::loadAppliesExifOrientation()
{
    const QString path = writeImage(QStringLiteral("rotated-full.jpg"), QSize(400, 200), "jpeg",
                                    QImageIOHandler::TransformationRotate90);
    QCOMPARE(loadImage(path).size(), QSize(200, 400));
}

void TestImageIo::sizeComesFromTheHeader()
{
    const QString path = writeImage(QStringLiteral("rotated-size.jpg"), QSize(400, 200), "jpeg",
                                    QImageIOHandler::TransformationRotate90);
    QCOMPARE(readImageSize(path), QSize(200, 400));
    QCOMPARE(readImageSize(writeImage(QStringLiteral("size.png"), QSize(30, 20), "png")),
             QSize(30, 20));
    QString error;
    QVERIFY(!readImageSize(m_dir.filePath(QStringLiteral("none.png")), &error).isValid());
    QVERIFY(!error.isEmpty());
}

void TestImageIo::loadForPrintScalesDown_data()
{
    QTest::addColumn<QString>("format");
    QTest::newRow("png") << QStringLiteral("png");
    QTest::newRow("jpeg") << QStringLiteral("jpeg");
}

void TestImageIo::loadForPrintScalesDown()
{
    QFETCH(QString, format);
    const QString path = writeImage(QStringLiteral("print.") + format, QSize(2000, 1000),
                                    qPrintable(format));
    // The wider need decides: a quarter across.
    QCOMPARE(loadImageForPrint(path, QSizeF(500, 100)).size(), QSize(500, 250));
    QCOMPARE(loadImageForPrint(path, QSizeF(100, 400)).size(), QSize(800, 400));
    // Fractions round up, so the image is never short of the minimum.
    QCOMPARE(loadImageForPrint(path, QSizeF(499.2, 10)).size(), QSize(500, 250));
    QCOMPARE(loadImageForPrint(path, QSizeF()).size(), QSize(2000, 1000));
}

void TestImageIo::loadForPrintNeverEnlarges()
{
    const QString path = writeImage(QStringLiteral("small-print.png"), QSize(300, 200), "png");
    QCOMPARE(loadImageForPrint(path, QSizeF(3000, 10)).size(), QSize(300, 200));
    QString error;
    QVERIFY(loadImageForPrint(m_dir.filePath(QStringLiteral("missing.png")), QSizeF(10, 10),
                              &error)
                .isNull());
    QVERIFY(!error.isEmpty());
}

void TestImageIo::loadForPrintTurnsTheMinimum()
{
    // Stored 400 x 200, shown 200 x 400: 150 px across what is shown are 3/4 of it.
    const QString path = writeImage(QStringLiteral("rotated-print.jpg"), QSize(400, 200), "jpeg",
                                    QImageIOHandler::TransformationRotate90);
    QCOMPARE(loadImageForPrint(path, QSizeF(150, 100)).size(), QSize(150, 300));
}

// Each image the tones of its index, before the conversion.
void TestImageIo::printImagesGetTheirTones()
{
    const QString first = writeImage(QStringLiteral("tones-a.png"), QSize(20, 10), "png");
    const QString second = writeImage(QStringLiteral("tones-b.png"), QSize(20, 10), "png");
    pk::core::Layout layout;
    const pk::render::ImageConversion convert = [](const QImage &image) {
        QImage converted = image.convertToFormat(QImage::Format_RGB32);
        converted.setText(QStringLiteral("converted"), QStringLiteral("yes"));
        return converted;
    };
    const pk::render::PartSource images = pk::render::printImages(
        {first, second}, layout, 300.0, 0, convert, {pk::core::ImageTones{100, 0, 1.0}});
    const QImage lighter = wholeImage(images, 0);
    QCOMPARE(lighter.pixel(5, 5), qRgb(255, 255, 255));
    QCOMPARE(lighter.text(QStringLiteral("converted")), QStringLiteral("yes"));
    QCOMPARE(wholeImage(images, 1).pixel(5, 5), qRgb(0x1d, 0x4e, 0x89));
}

void TestImageIo::printImagesLoadWhatThePrintNeeds()
{
    const QString large = writeImage(QStringLiteral("a.png"), QSize(2000, 1000), "png");
    const QString small = writeImage(QStringLiteral("b.png"), QSize(400, 200), "png");
    // Image 0 printed 2 x 1 in on two sheets, once whole and once half of it; image 1
    // whole at 1 x 0.5 in.
    pk::core::Layout layout;
    layout.sheets.resize(2);
    layout.sheets[0].placements.push_back({0, QRectF(0, 0, 1, 1), QRectF(0, 0, 144, 72), {}, 0});
    layout.sheets[1].placements.push_back({0, QRectF(0, 0, 0.5, 1), QRectF(0, 0, 144, 144), {}, 0});
    layout.sheets[1].placements.push_back({1, QRectF(0, 0, 1, 1), QRectF(0, 0, 72, 36), {}, 0});

    const PartSource images = printImages({large, small}, layout, 300.0);
    // 2 in from half the width needs 1200 px across the whole; 2 in down needs 600.
    QCOMPARE(wholeImage(images, 0).size(), QSize(1200, 600));
    QCOMPARE(wholeImage(images, 1).size(), QSize(300, 150));
    QVERIFY(wholeImage(images, 2).isNull());
    QVERIFY(wholeImage(images, -1).isNull());
    // At half the resolution half as many pixels; at more, never more than the file has.
    QCOMPARE(wholeImage(printImages({large, small}, layout, 150.0), 0).size(), QSize(600, 300));
    QCOMPARE(wholeImage(printImages({large, small}, layout, 2400.0), 1).size(), QSize(400, 200));
    QVERIFY(
        wholeImage(printImages({m_dir.filePath(QStringLiteral("missing.png"))}, layout, 300.0), 0)
            .isNull());
}

void TestImageIo::printImagesKeepRecentOnes()
{
    const QString a = writeImage(QStringLiteral("c.png"), QSize(40, 20), "png");
    const QString b = writeImage(QStringLiteral("d.png"), QSize(40, 20), "png");
    const pk::core::Layout empty;

    const PartSource images = printImages({a, b}, empty, 300.0, 1);
    const qint64 first = wholeImage(images, 0).cacheKey();
    QCOMPARE(wholeImage(images, 0).cacheKey(), first); // kept
    const PartSource copy = images;
    QCOMPARE(wholeImage(copy, 0).cacheKey(), first); // copies share the cache
    wholeImage(images, 1);
    QVERIFY(wholeImage(images, 0).cacheKey() != first); // pushed out by the other image

    const PartSource uncached = printImages({a}, empty, 300.0, 0);
    QVERIFY(wholeImage(uncached, 0).cacheKey() != wholeImage(uncached, 0).cacheKey());
}

// Placements of a 2 × 2 poster of a 400 × 300 px picture, each a quarter of it, needing all
// its pixels at 300 dpi.
pk::core::Layout quarters(double straighten = 0.0)
{
    pk::core::Layout layout;
    for (int row = 0; row < 2; ++row) {
        for (int column = 0; column < 2; ++column) {
            pk::core::Sheet sheet;
            pk::core::Placement placement;
            placement.image = 0;
            placement.source = QRectF(column * 0.5, row * 0.5, 0.5, 0.5);
            placement.trim = QRectF(0, 0, 48, 36);
            placement.straighten = straighten;
            sheet.placements.push_back(placement);
            layout.sheets.push_back(sheet);
        }
    }
    return layout;
}

void TestImageIo::printImagesReadBandsOfLargePictures()
{
    QImage picture(400, 300, QImage::Format_RGB32);
    for (int y = 0; y < picture.height(); ++y) {
        for (int x = 0; x < picture.width(); ++x)
            picture.setPixel(x, y, qRgb(x * 255 / 399, y * 255 / 299, 0x40));
    }
    const QString path = m_dir.filePath(QStringLiteral("large-poster.png"));
    QVERIFY(QImageWriter(path, "png").write(picture));
    const pk::core::Layout layout = quarters();
    const auto placement = [&](int sheet) { return layout.sheets[size_t(sheet)].placements[0]; };
    const auto rows = [](int top, int bottom) {
        return QRectF(0, top / 300.0, 1, (bottom - top) / 300.0);
    };

    // The whole picture takes 480 000 bytes: with room for 300 000, each placement gets the
    // rows it shows, and 8 more around them, right across the picture.
    const PartSource bands = printImages({path}, layout, 300.0, 2, {}, {}, 300000);
    const PicturePart top = bands(placement(0));
    QCOMPARE(top.image.size(), QSize(400, 158));
    QCOMPARE(top.share, rows(0, 158));
    QCOMPARE(top.image.pixel(123, 45), picture.pixel(123, 45));
    // The placement beside it finds its rows in the same band.
    QCOMPARE(bands(placement(1)).image.cacheKey(), top.image.cacheKey());
    const PicturePart bottom = bands(placement(2));
    QCOMPARE(bottom.share, rows(142, 300));
    QCOMPARE(bottom.image.pixel(321, 12), picture.pixel(321, 154));
    QCOMPARE(bands(placement(3)).image.cacheKey(), bottom.image.cacheKey());
    // Two bands do not fit in the room together: the first one is gone.
    QVERIFY(bands(placement(0)).image.cacheKey() != top.image.cacheKey());

    // With room for 100 000 bytes, only as many columns as fit, from the placement's left
    // edge on, or the placement's own ones, if more.
    const PartSource narrow = printImages({path}, layout, 300.0, 2, {}, {}, 100000);
    QCOMPARE(narrow(placement(0)).share, QRectF(0, 0, 208 / 400.0, 158 / 300.0));
    const PicturePart right = narrow(placement(3));
    QCOMPARE(right.share, QRectF(192 / 400.0, 142 / 300.0, 208 / 400.0, 158 / 300.0));
    QCOMPARE(right.image.pixel(0, 0), picture.pixel(192, 142));

    // At 150 dpi the picture needs half its pixels, and the band is half as large.
    const PartSource half = printImages({path}, layout, 150.0, 2, {}, {}, 100000);
    const PicturePart smaller = half(placement(0));
    QCOMPARE(smaller.image.size(), QSize(200, 79));
    QCOMPARE(smaller.share, rows(0, 158));

    // A straightened placement turns the whole picture.
    const pk::core::Layout straightened = quarters(2.0);
    const PicturePart whole = printImages({path}, straightened, 300.0, 2, {}, {}, 100000)(
        straightened.sheets[0].placements[0]);
    QCOMPARE(whole.image.size(), QSize(400, 300));
    QCOMPARE(whole.share, QRectF(0, 0, 1, 1));

    // With room enough, the whole picture.
    const PicturePart all = printImages({path}, layout, 300.0)(placement(3));
    QCOMPARE(all.image.size(), QSize(400, 300));
    QCOMPARE(all.share, QRectF(0, 0, 1, 1));
}

void TestImageIo::printImagesReadOtherLargePicturesWhole()
{
    // Qt decodes a BMP at once anyway.
    const QString path = writeImage(QStringLiteral("large-poster.bmp"), QSize(400, 300), "bmp");
    const pk::core::Layout layout = quarters();
    const PicturePart part =
        printImages({path}, layout, 300.0, 2, {}, {}, 100000)(layout.sheets[3].placements[0]);
    QCOMPARE(part.image.size(), QSize(400, 300));
    QCOMPARE(part.share, QRectF(0, 0, 1, 1));
}

void TestImageIo::sortsNamesNaturally()
{
    const QStringList expected{
        QStringLiteral("a.png"),    QStringLiteral("a1.png"),    QStringLiteral("a2b.png"),
        QStringLiteral("A10.png"),  QStringLiteral("a010x.png"), QStringLiteral("a10x.png"),
        QStringLiteral("Img 2.jpg"), QStringLiteral("img 9.jpg"), QStringLiteral("IMG 10.jpg"),
        QStringLiteral("img 10.jpg"), QStringLiteral("img00099999999999999999999.jpg"),
        QStringLiteral("img100000000000000000000.jpg"), QStringLiteral("zebra.png"),
    };
    QStringList names = expected;
    std::reverse(names.begin(), names.end());
    std::sort(names.begin(), names.end(),
              [](const QString &a, const QString &b) { return naturalLess(a, b); });
    QCOMPARE(names, expected);

    for (const QString &name : expected)
        QVERIFY(!naturalLess(name, name));
}

void TestImageIo::sourcePathsNamePages()
{
    const SourceFile page = splitSource(QStringLiteral("/photos/cards.pdf#page=12"));
    QCOMPARE(page.file, QStringLiteral("/photos/cards.pdf"));
    QCOMPARE(page.page, 12);
    QCOMPARE(pageSource(page.file, page.page), QStringLiteral("/photos/cards.pdf#page=12"));
    QCOMPARE(pageSource(page.file, 0), page.file);
    QCOMPARE(splitSource(QStringLiteral("CARDS.PDF#page=2")).page, 2);
    // Only PDF files have pages, from 1, and nothing may follow the number.
    for (const char *path : {"cards.pdf", "a.png#page=2", "cards.pdf#page=0",
                             "cards.pdf#page=2x", "cards.pdf#page=1234567", "#page=2"}) {
        const SourceFile whole = splitSource(QString::fromLatin1(path));
        QCOMPARE(whole.file, QString::fromLatin1(path));
        QCOMPARE(whole.page, 0);
    }
    QCOMPARE(sourceName(QStringLiteral("/photos/cards.pdf#page=2")),
             QStringLiteral("cards.pdf, page 2"));
    QCOMPARE(sourceName(QStringLiteral("/photos/a.b.png")), QStringLiteral("a.b.png"));
    QCOMPARE(sourceBaseName(QStringLiteral("/photos/cards.pdf#page=2")), QStringLiteral("cards-2"));
    QCOMPARE(sourceBaseName(QStringLiteral("/photos/a.b.png")), QStringLiteral("a.b"));

    QVERIFY(isVectorSource(QStringLiteral("logo.SVG")));
    QVERIFY(isVectorSource(QStringLiteral("logo.svgz")));
    QCOMPARE(isVectorSource(QStringLiteral("cards.pdf#page=2")), canReadPdf());
    QVERIFY(!isVectorSource(QStringLiteral("photo.jpg")));
}

void TestImageIo::svgPrintsSharpAtAnySize()
{
    // 60 x 40 px: blue, with an orange circle in the middle.
    const QString svg = QFINDTESTDATA("data/vector/drawing.svg");
    QVERIFY(!svg.isEmpty());
    QCOMPARE(readImageSize(svg), QSize(60, 40));
    QCOMPARE(loadImage(svg).size(), QSize(60, 40));

    // Unlike a photo, a drawing grows to what the print needs.
    const QImage print = loadImageForPrint(svg, QSizeF(600, 100));
    QCOMPARE(print.size(), QSize(600, 400));
    QVERIFY(!print.hasAlphaChannel());
    QCOMPARE(print.pixelColor(300, 200), QColor(0xd9, 0x54, 0x1a));
    QCOMPARE(print.pixelColor(5, 5), QColor(0x1d, 0x4e, 0x89));
    QCOMPARE(loadImageForPrint(svg, QSizeF(30, 10)).size(), QSize(30, 20));

    const ImagePreview preview = loadImagePreview(svg, 300);
    QVERIFY2(preview.error.isEmpty(), qPrintable(preview.error));
    QVERIFY(preview.vector);
    QCOMPARE(preview.pages, 0);
    QCOMPARE(preview.pixelSize, QSize(60, 40));
    QCOMPARE(preview.thumbnail.size(), QSize(300, 200));
    QVERIFY(preview.trim.isEmpty());

    // Not an SVG at all.
    QFile file(m_dir.filePath(QStringLiteral("broken.svg")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("not a drawing\n");
    file.close();
    QString error;
    QVERIFY(!readImageSize(file.fileName(), &error).isValid());
    QVERIFY(!error.isEmpty());
    QVERIFY(!loadImagePreview(file.fileName(), 100).error.isEmpty());
}

void TestImageIo::drawingRenderSizeHasALimit()
{
    QCOMPARE(drawingRenderSize(QSizeF(100, 50), QSizeF(1000, 100)), QSize(1000, 500));
    QCOMPARE(drawingRenderSize(QSizeF(100, 50), QSizeF(10, 1)), QSize(10, 5));
    QCOMPARE(drawingRenderSize(QSizeF(100.4, 50.2), QSizeF()), QSize(101, 51));
    QCOMPARE(drawingRenderSize(QSizeF(), QSizeF(10, 10)), QSize());
    // A wall: the most pixels there may be, in its shape.
    const QSize wall = drawingRenderSize(QSizeF(200, 100), QSizeF(200000, 100000));
    QVERIFY(double(wall.width()) * wall.height() <= kMaxDrawingPixels);
    QVERIFY(double(wall.width()) * wall.height() > 0.99 * kMaxDrawingPixels);
    QCOMPARE(wall.width() / 2, wall.height());
}

void TestImageIo::pdfPagesAreSources()
{
    if (!canReadPdf())
        QSKIP("built without Qt PDF");
    // Two pages: a business card of 91 x 61 mm with a 3 mm bleed, and its back.
    const QString pdf = QFINDTESTDATA("data/vector/cards.pdf");
    QVERIFY(!pdf.isEmpty());
    const QString first = pageSource(pdf, 1);
    const QString second = pageSource(pdf, 2);
    const QString png = writeImage(QStringLiteral("between.png"), QSize(30, 20), "png");
    QCOMPARE(expandSources({pdf, png, second}), (QStringList{first, second, png, second}));
    QCOMPARE(expandSources({m_dir.filePath(QStringLiteral("missing.pdf"))}),
             QStringList{m_dir.filePath(QStringLiteral("missing.pdf"))});

    // In points; the back is turned upright by /Rotate.
    QCOMPARE(readImageSize(first), QSize(258, 173));
    QCOMPARE(readImageSize(pdf), QSize(258, 173));
    QCOMPARE(readImageSize(second), QSize(173, 258));
    QString error;
    QVERIFY(!readImageSize(pageSource(pdf, 3), &error).isValid());
    QVERIFY2(error.contains(u"page 3"), qPrintable(error));

    const ImagePreview preview = loadImagePreview(first, 200);
    QVERIFY2(preview.error.isEmpty(), qPrintable(preview.error));
    QVERIFY(preview.vector);
    QCOMPARE(preview.pages, 2);
    QCOMPARE(preview.pixelSize, QSize(258, 173));
    QCOMPARE(preview.thumbnail.width(), 200);
    // The page is paper: white where it leaves it transparent.
    QVERIFY(!preview.thumbnail.hasAlphaChannel());
    QCOMPARE(preview.thumbnail.pixelColor(100, 30), QColor(Qt::white));

    // Rendered at 300 dpi: 91 mm are 1075 px.
    const QImage print = loadImageForPrint(first, QSizeF(1075, 10));
    QCOMPARE(print.width(), 1075);
    QVERIFY(qAbs(print.height() - 721) <= 1);
}

void TestImageIo::pdfPagesRenderTurned()
{
    if (!canReadPdf())
        QSKIP("built without Qt PDF");
    // The back is landscape in the file, with a blue strip on its left edge; /Rotate 90
    // shows it upright with the strip on top.
    const QImage back = loadImage(pageSource(QFINDTESTDATA("data/vector/cards.pdf"), 2));
    QCOMPARE(back.size(), QSize(173, 258));
    const QColor blue(0x1c, 0x4f, 0x8a);
    const QColor orange(0xd9, 0x54, 0x1a);
    const auto near = [](QColor a, QColor b) {
        return qAbs(a.red() - b.red()) < 6 && qAbs(a.green() - b.green()) < 6
               && qAbs(a.blue() - b.blue()) < 6;
    };
    QVERIFY(near(back.pixelColor(86, 3), blue));
    QVERIFY(near(back.pixelColor(86, 129), orange));
    QVERIFY(near(back.pixelColor(3, 129), orange));
}

void TestImageIo::pdfTrimBoxIsTheCrop()
{
    if (!canReadPdf() || !canWritePageBoxes())
        QSKIP("built without Qt PDF or qpdf");
    const QString pdf = QFINDTESTDATA("data/vector/cards.pdf");
    const auto fuzzy = [](const QRectF &a, const QRectF &b) {
        return qAbs(a.left() - b.left()) < 1e-3 && qAbs(a.top() - b.top()) < 1e-3
               && qAbs(a.right() - b.right()) < 1e-3 && qAbs(a.bottom() - b.bottom()) < 1e-3;
    };
    // 3 mm (8.5 pt) inside the 257.95 x 172.91 pt page on every side.
    const QRectF card(8.5 / 257.95, 8.5 / 172.91, 240.95 / 257.95, 155.91 / 172.91);
    const std::optional<QRectF> front = sourceTrim(pageSource(pdf, 1));
    QVERIFY(front);
    QVERIFY(fuzzy(*front, card));
    QVERIFY(fuzzy(loadImagePreview(pageSource(pdf, 1), 100).trim, card));
    // The back is cut 3 mm from the edge that /Rotate 90 turns to the top.
    const std::optional<QRectF> back = sourceTrim(pageSource(pdf, 2));
    QVERIFY(back);
    QVERIFY(fuzzy(*back, QRectF(0.0, 8.5 / 257.95, 1.0, 249.45 / 257.95)));

    QVERIFY(!sourceTrim(QFINDTESTDATA("data/vector/drawing.svg")));
    QVERIFY(!sourceTrim(writeImage(QStringLiteral("trim.png"), QSize(30, 20), "png")));
    QVERIFY(!sourceTrim(pageSource(pdf, 3)));
}

void TestImageIo::foldersListDrawings()
{
    QTemporaryDir dir;
    for (const char *name : {"b.svg", "a.png", "c.pdf", "notes.txt"}) {
        QFile file(dir.filePath(QString::fromLatin1(name)));
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    const QString pdf = dir.filePath(QStringLiteral("c.pdf"));
    QStringList found = imageFilesIn(dir.path());
    if (canReadPdf())
        QVERIFY(found.contains(pdf));
    // Without Qt PDF, an image plugin of Qt's may still list it.
    found.removeAll(pdf);
    QCOMPARE(found, (QStringList{dir.filePath(QStringLiteral("a.png")),
                                 dir.filePath(QStringLiteral("b.svg"))}));
    QVERIFY(imageFilePatterns().contains(QStringLiteral("*.svg")));
}

void TestImageIo::readsPhonePictures_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QByteArray>("format");
    QTest::addColumn<QSize>("size");
    QTest::addColumn<QColorSpace::Primaries>("primaries");
    // As a phone held upright saves it: stored landscape with a quarter turn clockwise to
    // show it, in Display P3.
    QTest::newRow("heic") << QStringLiteral("data/phone/photo.heic") << QByteArray("heic")
                          << QSize(64, 96) << QColorSpace::Primaries::DciP3D65;
    QTest::newRow("avif") << QStringLiteral("data/phone/photo.avif") << QByteArray("avif")
                          << QSize(96, 64) << QColorSpace::Primaries::SRgb;
}

void TestImageIo::readsPhonePictures()
{
    QFETCH(QString, file);
    QFETCH(QByteArray, format);
    QFETCH(QSize, size);
    QFETCH(QColorSpace::Primaries, primaries);
    // The plugins of KImageFormats read them, which the packages bring along; a Qt
    // without them does not.
    if (!QImageReader::supportedImageFormats().contains(format))
        QSKIP("No image plugin for this format here");
    const QString path = QFINDTESTDATA(file);
    QVERIFY(imageFilePatterns().contains(QStringLiteral("*.") + QString::fromLatin1(format)));

    QCOMPARE(readImageSize(path), size);
    const ImagePreview preview = loadImagePreview(path, 48);
    QVERIFY2(preview.error.isEmpty(), qPrintable(preview.error));
    QCOMPARE(preview.pixelSize, size);
    QCOMPARE(std::max(preview.thumbnail.width(), preview.thumbnail.height()), 48);

    // Turned the right way: red, green / blue, yellow quadrants, in their own colours.
    const QImage image = loadImage(path);
    QCOMPARE(image.size(), size);
    QCOMPARE(image.colorSpace().primaries(), primaries);
    const int w = size.width() / 4;
    const int h = size.height() / 4;
    const struct
    {
        QPoint at;
        QColor colour;
    } quadrants[] = {{{w, h}, QColor(220, 40, 40)},
                     {{3 * w, h}, QColor(40, 180, 60)},
                     {{w, 3 * h}, QColor(40, 60, 200)},
                     {{3 * w, 3 * h}, QColor(230, 200, 40)}};
    for (const auto &quadrant : quadrants) {
        const QColor found = image.pixelColor(quadrant.at);
        const int off = std::max({std::abs(found.red() - quadrant.colour.red()),
                                  std::abs(found.green() - quadrant.colour.green()),
                                  std::abs(found.blue() - quadrant.colour.blue())});
        QVERIFY2(off <= 6, qPrintable(found.name() + QStringLiteral(" at %1, %2")
                                                         .arg(quadrant.at.x())
                                                         .arg(quadrant.at.y())));
    }
}

QTEST_MAIN(TestImageIo)
#include "tst_imageio.moc"
