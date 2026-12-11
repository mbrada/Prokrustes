// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/imageio.h"
#include "render/printimages.h"

#include <QFile>
#include <QImageWriter>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using namespace bb::render;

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
    void sortsNamesNaturally();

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

void TestImageIo::printImagesLoadWhatThePrintNeeds()
{
    const QString large = writeImage(QStringLiteral("a.png"), QSize(2000, 1000), "png");
    const QString small = writeImage(QStringLiteral("b.png"), QSize(400, 200), "png");
    // Image 0 printed 2 x 1 in on two sheets, once whole and once half of it; image 1
    // whole at 1 x 0.5 in.
    bb::core::Layout layout;
    layout.sheets.resize(2);
    layout.sheets[0].placements.push_back({0, QRectF(0, 0, 1, 1), QRectF(0, 0, 144, 72), {}, 0});
    layout.sheets[1].placements.push_back({0, QRectF(0, 0, 0.5, 1), QRectF(0, 0, 144, 144), {}, 0});
    layout.sheets[1].placements.push_back({1, QRectF(0, 0, 1, 1), QRectF(0, 0, 72, 36), {}, 0});

    const ImageSource images = printImages({large, small}, layout, 300.0);
    // 2 in from half the width needs 1200 px across the whole; 2 in down needs 600.
    QCOMPARE(images(0).size(), QSize(1200, 600));
    QCOMPARE(images(1).size(), QSize(300, 150));
    QVERIFY(images(2).isNull());
    QVERIFY(images(-1).isNull());
    // At half the resolution half as many pixels; at more, never more than the file has.
    QCOMPARE(printImages({large, small}, layout, 150.0)(0).size(), QSize(600, 300));
    QCOMPARE(printImages({large, small}, layout, 2400.0)(1).size(), QSize(400, 200));
    QVERIFY(printImages({m_dir.filePath(QStringLiteral("missing.png"))}, layout, 300.0)(0)
                .isNull());
}

void TestImageIo::printImagesKeepRecentOnes()
{
    const QString a = writeImage(QStringLiteral("c.png"), QSize(40, 20), "png");
    const QString b = writeImage(QStringLiteral("d.png"), QSize(40, 20), "png");
    const bb::core::Layout empty;

    const ImageSource images = printImages({a, b}, empty, 300.0, 1);
    const qint64 first = images(0).cacheKey();
    QCOMPARE(images(0).cacheKey(), first); // kept
    const ImageSource copy = images;
    QCOMPARE(copy(0).cacheKey(), first); // copies share the cache
    images(1);
    QVERIFY(images(0).cacheKey() != first); // pushed out by the other image

    const ImageSource uncached = printImages({a}, empty, 300.0, 0);
    QVERIFY(uncached(0).cacheKey() != uncached(0).cacheKey());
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

QTEST_MAIN(TestImageIo)
#include "tst_imageio.moc"
