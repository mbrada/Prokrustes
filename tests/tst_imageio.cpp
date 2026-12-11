// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/imageio.h"

#include <QFile>
#include <QImageWriter>
#include <QTemporaryDir>
#include <QTest>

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

QTEST_MAIN(TestImageIo)
#include "tst_imageio.moc"
