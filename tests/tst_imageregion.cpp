// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/imageregion.h"

#include <QColorSpace>
#include <QFile>
#include <QImageReader>
#include <QImageWriter>
#include <QTemporaryDir>
#include <QTest>

#include <png.h>
#include <tiffio.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace pk::render;

namespace {

// A picture whose every pixel tells where it is: red grows to the right, green down, blue
// along the diagonal, and the alpha, when there is one, fades downwards. Smooth, so that
// different ways of scaling it down agree to a step or two.
QImage smoothPicture(QSize size, bool alpha = false)
{
    QImage image(size, alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    const int w = size.width() - 1;
    const int h = size.height() - 1;
    for (int y = 0; y <= h; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x <= w; ++x) {
            line[x] = qRgba(x * 255 / w, y * 255 / h, (x + y) * 255 / (w + h),
                            alpha ? 255 - y * 155 / h : 255);
        }
    }
    return image;
}

// A picture with a palette of a colour for each column, which holds the colours exactly:
// smooth across, the same down.
QImage palettePicture(QSize size, bool alpha)
{
    QImage image(size, QImage::Format_Indexed8);
    QList<QRgb> colours;
    const int w = size.width() - 1;
    for (int x = 0; x <= w; ++x)
        colours.append(qRgba(x * 255 / w, 128, 255 - x * 255 / w, alpha ? 255 - x * 155 / w : 255));
    image.setColorTable(colours);
    for (int y = 0; y < size.height(); ++y) {
        uchar *line = image.scanLine(y);
        for (int x = 0; x <= w; ++x)
            line[x] = uchar(x);
    }
    return image;
}

// The largest difference of a colour or alpha between two pictures, premultiplied; 1000 when
// their sizes differ.
int difference(const QImage &a, const QImage &b)
{
    if (a.size() != b.size() || a.isNull())
        return 1000;
    const QImage first = a.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QImage second = b.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    int largest = 0;
    for (int y = 0; y < first.height(); ++y) {
        const auto *one = reinterpret_cast<const QRgb *>(first.constScanLine(y));
        const auto *other = reinterpret_cast<const QRgb *>(second.constScanLine(y));
        for (int x = 0; x < first.width(); ++x) {
            largest = std::max({largest, std::abs(qRed(one[x]) - qRed(other[x])),
                                std::abs(qGreen(one[x]) - qGreen(other[x])),
                                std::abs(qBlue(one[x]) - qBlue(other[x])),
                                std::abs(qAlpha(one[x]) - qAlpha(other[x]))});
        }
    }
    return largest;
}

// Scaled as Qt scales a picture of 32 bits; pictures with a palette it scales otherwise.
QImage smoothlyScaled(const QImage &image, QSize size)
{
    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied)
        .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

bool isOneOfTheFormats(const QImage &image)
{
    return image.format() == QImage::Format_RGB32
           || image.format() == QImage::Format_ARGB32_Premultiplied
           || image.format() == QImage::Format_Grayscale8;
}

void writeToFile(png_structp png, png_bytep data, png_size_t length)
{
    static_cast<QFile *>(png_get_io_ptr(png))
        ->write(reinterpret_cast<const char *>(data), static_cast<qint64>(length));
}

void flushNothing(png_structp)
{
}

// A PNG of RGB with libpng, for what Qt does not write: Adam7 interlacing, a gamma, and
// the primaries of the picture.
bool writePngWithLibpng(const QString &path, const QImage &picture, bool interlaced,
                        double gamma, bool primaries)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QImage image = picture.convertToFormat(QImage::Format_RGB888);
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    png_infop info = png_create_info_struct(png);
    png_set_write_fn(png, &file, writeToFile, flushNothing);
    png_set_IHDR(png, info, static_cast<png_uint_32>(image.width()),
                 static_cast<png_uint_32>(image.height()), 8, PNG_COLOR_TYPE_RGB,
                 interlaced ? PNG_INTERLACE_ADAM7 : PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    if (gamma > 0.0)
        png_set_gAMA(png, info, gamma);
    if (primaries)
        png_set_cHRM(png, info, 0.3127, 0.3290, 0.64, 0.33, 0.21, 0.71, 0.15, 0.06);
    png_write_info(png, info);
    std::vector<png_bytep> rows(static_cast<size_t>(image.height()));
    for (int y = 0; y < image.height(); ++y)
        rows[static_cast<size_t>(y)] = const_cast<png_bytep>(image.constScanLine(y));
    png_write_image(png, rows.data());
    png_write_end(png, info);
    png_destroy_write_struct(&png, &info);
    return true;
}

// The kinds of TIFF written below.
enum class Tiff {
    RgbStrips,
    RgbLzw,
    RgbTiles,
    RgbaAssociated,
    RgbaUnassociated,
    Gray,
    Gray16,
    MinIsWhite,
    Palette,
    Oriented,
    Cmyk,
};

// Writes `source` as a TIFF of the kind, with libtiff, and gives back the picture a reader
// should see in it.
QImage writeTiff(const QString &path, Tiff kind, const QImage &source)
{
    const QImage picture = source.convertToFormat(QImage::Format_ARGB32);
    const auto width = static_cast<uint32_t>(picture.width());
    const auto height = static_cast<uint32_t>(picture.height());
    TIFF *tiff = TIFFOpen(QFile::encodeName(path).constData(), "w");
    if (!tiff)
        return {};
    const bool gray = kind == Tiff::Gray || kind == Tiff::Gray16 || kind == Tiff::MinIsWhite;
    const bool alpha = kind == Tiff::RgbaAssociated || kind == Tiff::RgbaUnassociated;
    uint16_t samples = 3;
    if (gray || kind == Tiff::Palette)
        samples = 1;
    else if (alpha || kind == Tiff::Cmyk)
        samples = 4;
    const auto bits = static_cast<uint16_t>(kind == Tiff::Gray16 ? 16 : 8);
    uint16_t photometric = PHOTOMETRIC_RGB;
    if (kind == Tiff::Gray || kind == Tiff::Gray16)
        photometric = PHOTOMETRIC_MINISBLACK;
    else if (kind == Tiff::MinIsWhite)
        photometric = PHOTOMETRIC_MINISWHITE;
    else if (kind == Tiff::Palette)
        photometric = PHOTOMETRIC_PALETTE;
    else if (kind == Tiff::Cmyk)
        photometric = PHOTOMETRIC_SEPARATED;
    TIFFSetField(tiff, TIFFTAG_IMAGEWIDTH, width);
    TIFFSetField(tiff, TIFFTAG_IMAGELENGTH, height);
    TIFFSetField(tiff, TIFFTAG_SAMPLESPERPIXEL, samples);
    TIFFSetField(tiff, TIFFTAG_BITSPERSAMPLE, bits);
    TIFFSetField(tiff, TIFFTAG_PHOTOMETRIC, photometric);
    TIFFSetField(tiff, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tiff, TIFFTAG_COMPRESSION,
                 kind == Tiff::RgbLzw ? COMPRESSION_LZW : COMPRESSION_NONE);
    if (kind == Tiff::Oriented)
        TIFFSetField(tiff, TIFFTAG_ORIENTATION, ORIENTATION_RIGHTTOP);
    if (alpha) {
        const auto extra = static_cast<uint16_t>(
            kind == Tiff::RgbaAssociated ? EXTRASAMPLE_ASSOCALPHA : EXTRASAMPLE_UNASSALPHA);
        TIFFSetField(tiff, TIFFTAG_EXTRASAMPLES, 1, &extra);
    }
    if (kind == Tiff::RgbStrips) {
        const QByteArray icc = QColorSpace(QColorSpace::AdobeRgb).iccProfile();
        TIFFSetField(tiff, TIFFTAG_ICCPROFILE, static_cast<uint32_t>(icc.size()), icc.constData());
    }
    std::vector<uint16_t> red(256), green(256), blue(256);
    if (kind == Tiff::Palette) {
        for (int i = 0; i < 256; ++i) {
            red[static_cast<size_t>(i)] = static_cast<uint16_t>(i * 257);
            green[static_cast<size_t>(i)] = static_cast<uint16_t>((255 - i) * 257);
            blue[static_cast<size_t>(i)] = static_cast<uint16_t>(i / 2 * 257);
        }
        TIFFSetField(tiff, TIFFTAG_COLORMAP, red.data(), green.data(), blue.data());
    }
    const uint32_t tileSize = 32;
    if (kind == Tiff::RgbTiles) {
        TIFFSetField(tiff, TIFFTAG_TILEWIDTH, tileSize);
        TIFFSetField(tiff, TIFFTAG_TILELENGTH, tileSize);
    } else {
        TIFFSetField(tiff, TIFFTAG_ROWSPERSTRIP, kind == Tiff::RgbStrips ? 7u : 16u);
    }

    // What the file holds, row by row, and what it shows.
    const size_t bytesPerPixel = size_t(samples) * bits / 8;
    std::vector<uchar> rows(size_t(width) * height * bytesPerPixel);
    QImage expected(picture.size(), gray ? QImage::Format_Grayscale8
                                    : alpha ? QImage::Format_ARGB32_Premultiplied
                                            : QImage::Format_RGB32);
    for (uint32_t y = 0; y < height; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(picture.constScanLine(int(y)));
        for (uint32_t x = 0; x < width; ++x) {
            const QRgb pixel = line[x];
            uchar *out = rows.data() + (size_t(y) * width + x) * bytesPerPixel;
            const int level = (qRed(pixel) + qGreen(pixel)) / 2;
            switch (kind) {
            case Tiff::Gray:
                out[0] = uchar(level);
                break;
            case Tiff::MinIsWhite:
                out[0] = uchar(255 - level);
                break;
            case Tiff::Gray16: {
                const auto value = static_cast<uint16_t>(level * 257);
                std::memcpy(out, &value, 2);
                break;
            }
            case Tiff::Palette:
                out[0] = uchar(qRed(pixel));
                break;
            case Tiff::RgbaAssociated: {
                const QRgb premultiplied = qPremultiply(pixel);
                out[0] = uchar(qRed(premultiplied));
                out[1] = uchar(qGreen(premultiplied));
                out[2] = uchar(qBlue(premultiplied));
                out[3] = uchar(qAlpha(premultiplied));
                break;
            }
            case Tiff::Cmyk:
                out[0] = uchar(255 - qRed(pixel));
                out[1] = uchar(255 - qGreen(pixel));
                out[2] = uchar(255 - qBlue(pixel));
                out[3] = 0;
                break;
            default:
                out[0] = uchar(qRed(pixel));
                out[1] = uchar(qGreen(pixel));
                out[2] = uchar(qBlue(pixel));
                if (alpha)
                    out[3] = uchar(qAlpha(pixel));
                break;
            }
            if (gray) {
                expected.scanLine(int(y))[x] = uchar(level);
            } else {
                QRgb shown = qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel),
                                   alpha ? qAlpha(pixel) : 255);
                if (kind == Tiff::Palette)
                    shown = qRgb(qRed(pixel), 255 - qRed(pixel), qRed(pixel) / 2);
                reinterpret_cast<QRgb *>(expected.scanLine(int(y)))[x] =
                    alpha ? qPremultiply(shown) : shown;
            }
        }
    }
    bool written = true;
    if (kind == Tiff::RgbTiles) {
        std::vector<uchar> tile(size_t(tileSize) * tileSize * bytesPerPixel);
        for (uint32_t top = 0; top < height; top += tileSize) {
            for (uint32_t left = 0; left < width; left += tileSize) {
                std::fill(tile.begin(), tile.end(), uchar(0));
                for (uint32_t r = 0; r < tileSize && top + r < height; ++r) {
                    const uint32_t across = std::min(tileSize, width - left);
                    std::memcpy(tile.data() + size_t(r) * tileSize * bytesPerPixel,
                                rows.data() + ((size_t(top) + r) * width + left) * bytesPerPixel,
                                across * bytesPerPixel);
                }
                written = written
                          && TIFFWriteTile(tiff, tile.data(), left, top, 0, 0) >= 0;
            }
        }
    } else {
        for (uint32_t y = 0; y < height; ++y) {
            written = written
                      && TIFFWriteScanline(tiff, rows.data() + size_t(y) * width * bytesPerPixel,
                                           y, 0) >= 0;
        }
    }
    TIFFClose(tiff);
    if (!written)
        return {};
    if (kind == Tiff::RgbStrips)
        expected.setColorSpace(QColorSpace(QColorSpace::AdobeRgb));
    return expected;
}

bool qtReadsTiff()
{
    return QImageReader::supportedImageFormats().contains("tiff");
}

} // namespace

class TestImageRegion : public QObject
{
    Q_OBJECT

private slots:
    void readsPngParts_data();
    void readsPngParts();
    void interlacedPngIsReadWhole();
    void readsTiffParts_data();
    void readsTiffParts();
    void turnedOrCmykTiffIsReadWhole_data();
    void turnedOrCmykTiffIsReadWhole();
    void jpegPartsFollowTheOrientation_data();
    void jpegPartsFollowTheOrientation();
    void readsOtherFormatsWhole();
    void regionIsCutToThePicture();

private:
    QTemporaryDir m_dir;
};

// The kinds of PNG the test writes.
enum class Png { Rgb, Rgba, Gray, GrayWithProfile, Gray16, Rgba16, Palette, PaletteAlpha,
                 Mono, Profile, Srgb, Gamma, GammaAndPrimaries };

void TestImageRegion::readsPngParts_data()
{
    QTest::addColumn<Png>("kind");
    QTest::addColumn<int>("tolerance");
    QTest::newRow("RGB") << Png::Rgb << 0;
    QTest::newRow("RGB with alpha") << Png::Rgba << 0;
    QTest::newRow("grey") << Png::Gray << 0;
    QTest::newRow("grey with a grey profile") << Png::GrayWithProfile << 0;
    QTest::newRow("grey, 16 bits") << Png::Gray16 << 1;
    QTest::newRow("RGB with alpha, 16 bits") << Png::Rgba16 << 1;
    QTest::newRow("palette") << Png::Palette << 0;
    QTest::newRow("palette with alpha") << Png::PaletteAlpha << 0;
    QTest::newRow("one bit") << Png::Mono << 0;
    QTest::newRow("embedded profile") << Png::Profile << 0;
    QTest::newRow("sRGB") << Png::Srgb << 0;
    QTest::newRow("gamma") << Png::Gamma << 0;
    QTest::newRow("gamma and primaries") << Png::GammaAndPrimaries << 0;
}

void TestImageRegion::readsPngParts()
{
    QFETCH(Png, kind);
    QFETCH(int, tolerance);
    const QString path = m_dir.filePath(QStringLiteral("part-%1.png").arg(int(kind)));
    const bool alpha = kind == Png::Rgba || kind == Png::Rgba16 || kind == Png::PaletteAlpha;
    const QImage source = smoothPicture(QSize(240, 180), alpha);
    if (kind == Png::Gamma || kind == Png::GammaAndPrimaries) {
        QVERIFY(writePngWithLibpng(path, source, false, 1.0 / 1.8,
                                   kind == Png::GammaAndPrimaries));
    } else {
        QImage image = source;
        switch (kind) {
        case Png::Gray:
            image = source.convertToFormat(QImage::Format_Grayscale8);
            break;
        case Png::GrayWithProfile:
            image = source.convertToFormat(QImage::Format_Grayscale8);
            image.setColorSpace(QColorSpace(QColorSpace(QColorSpace::SRgb).whitePoint(),
                                            QColorSpace::TransferFunction::Gamma, 2.2f));
            break;
        case Png::Gray16:
            image = source.convertToFormat(QImage::Format_Grayscale16);
            break;
        case Png::Rgba16:
            image = source.convertToFormat(QImage::Format_RGBA64);
            break;
        case Png::Palette:
        case Png::PaletteAlpha:
            image = palettePicture(source.size(), alpha);
            break;
        case Png::Mono:
            image = source.convertToFormat(QImage::Format_Mono, Qt::ThresholdDither);
            break;
        case Png::Profile:
            image.setColorSpace(QColorSpace(QColorSpace::DisplayP3));
            break;
        case Png::Srgb:
            image.setColorSpace(QColorSpace(QColorSpace::SRgb));
            break;
        default:
            break;
        }
        QVERIFY(QImageWriter(path, "png").write(image));
    }
    const QImage reference = QImageReader(path).read();
    QVERIFY(!reference.isNull());
    QVERIFY(readsRegions(path));

    // A part as it is, pixel for pixel, in a format the renderer takes and the colour space
    // Qt sees.
    const QRect region(30, 20, 100, 70);
    QString error;
    const QImage part = readImageRegion(path, region, {}, &error);
    QVERIFY2(!part.isNull(), qPrintable(error));
    QVERIFY(isOneOfTheFormats(part));
    QCOMPARE(part.format() == QImage::Format_Grayscale8, reference.isGrayscale()
                                                             && !reference.hasAlphaChannel()
                                                             && reference.depth() >= 8
                                                             && reference.format()
                                                                    != QImage::Format_Indexed8);
    QCOMPARE(part.hasAlphaChannel(), reference.hasAlphaChannel());
    QCOMPARE(part.colorSpace(), reference.colorSpace());
    QVERIFY(difference(part, reference.copy(region)) <= tolerance);

    // Smaller, by a whole factor (200 / 50) and by one with a remainder (3 and a half). A
    // picture of one bit has hard edges, which two ways of scaling down place a fraction of
    // a pixel apart.
    if (kind == Png::Mono)
        return;
    const QRect larger(10, 5, 200, 150);
    for (const QSize size : {QSize(50, 37), QSize(57, 43)}) {
        const QImage smaller = readImageRegion(path, larger, size);
        QCOMPARE(smaller.size(), size);
        const int off = difference(smaller, smoothlyScaled(reference.copy(larger), size));
        QVERIFY2(off <= tolerance + 3, qPrintable(QString::number(off)));
    }
}

void TestImageRegion::interlacedPngIsReadWhole()
{
    const QString path = m_dir.filePath(QStringLiteral("interlaced.png"));
    const QImage source = smoothPicture(QSize(120, 90));
    QVERIFY(writePngWithLibpng(path, source, true, 0.0, false));
    QVERIFY(!readsRegions(path));
    const QRect region(10, 20, 50, 40);
    QCOMPARE(difference(readImageRegion(path, region), source.copy(region)), 0);
}

void TestImageRegion::readsTiffParts_data()
{
    QTest::addColumn<Tiff>("kind");
    QTest::addColumn<int>("tolerance");
    QTest::newRow("RGB in strips, with a profile") << Tiff::RgbStrips << 0;
    QTest::newRow("RGB, LZW") << Tiff::RgbLzw << 0;
    QTest::newRow("RGB in tiles") << Tiff::RgbTiles << 0;
    QTest::newRow("premultiplied alpha") << Tiff::RgbaAssociated << 0;
    QTest::newRow("straight alpha") << Tiff::RgbaUnassociated << 1;
    QTest::newRow("grey") << Tiff::Gray << 0;
    QTest::newRow("grey, 16 bits") << Tiff::Gray16 << 0;
    QTest::newRow("white is zero") << Tiff::MinIsWhite << 0;
    QTest::newRow("palette") << Tiff::Palette << 0;
}

void TestImageRegion::readsTiffParts()
{
    QFETCH(Tiff, kind);
    QFETCH(int, tolerance);
    const QString path = m_dir.filePath(QStringLiteral("part-%1.tif").arg(int(kind)));
    const bool alpha = kind == Tiff::RgbaAssociated || kind == Tiff::RgbaUnassociated;
    const QImage expected = writeTiff(path, kind, smoothPicture(QSize(240, 180), alpha));
    QVERIFY(!expected.isNull());
    QVERIFY(readsRegions(path));

    // Strips of 7 rows and tiles of 32 do not line up with the part.
    const QRect region(37, 21, 100, 70);
    QString error;
    const QImage part = readImageRegion(path, region, {}, &error);
    QVERIFY2(!part.isNull(), qPrintable(error));
    QVERIFY(isOneOfTheFormats(part));
    QCOMPARE(part.format() == QImage::Format_Grayscale8,
             expected.format() == QImage::Format_Grayscale8);
    QCOMPARE(part.hasAlphaChannel(), alpha);
    QCOMPARE(part.colorSpace(), expected.colorSpace());
    const int off = difference(part, expected.copy(region));
    QVERIFY2(off <= tolerance, qPrintable(QString::number(off)));
    // To the right and bottom edges, through the partial tiles there.
    const QRect corner(200, 150, 40, 30);
    QVERIFY(difference(readImageRegion(path, corner), expected.copy(corner)) <= tolerance);

    const QRect larger(10, 5, 200, 150);
    for (const QSize size : {QSize(50, 37), QSize(57, 43)}) {
        const QImage smaller = readImageRegion(path, larger, size);
        QCOMPARE(smaller.size(), size);
        const int scaledOff = difference(smaller, smoothlyScaled(expected.copy(larger), size));
        QVERIFY2(scaledOff <= tolerance + 3, qPrintable(QString::number(scaledOff)));
    }
    // A single pixel.
    QVERIFY(difference(readImageRegion(path, QRect(239, 0, 1, 1)),
                       expected.copy(QRect(239, 0, 1, 1)))
            <= tolerance);
}

void TestImageRegion::turnedOrCmykTiffIsReadWhole_data()
{
    QTest::addColumn<Tiff>("kind");
    QTest::newRow("turned by its orientation") << Tiff::Oriented;
    QTest::newRow("CMYK") << Tiff::Cmyk;
}

void TestImageRegion::turnedOrCmykTiffIsReadWhole()
{
    QFETCH(Tiff, kind);
    const QString path = m_dir.filePath(QStringLiteral("whole-%1.tif").arg(int(kind)));
    QVERIFY(!writeTiff(path, kind, smoothPicture(QSize(120, 90))).isNull());
    QVERIFY(!readsRegions(path));
    if (!qtReadsTiff())
        QSKIP("Qt has no TIFF reader here to compare with.");
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QImage reference = reader.read();
    QVERIFY(!reference.isNull());
    const QRect region(10, 20, 50, 40);
    const QImage part = readImageRegion(path, region);
    QCOMPARE(part.size(), region.size());
    QCOMPARE(difference(part, reference.copy(region)), 0);
}

void TestImageRegion::jpegPartsFollowTheOrientation_data()
{
    QTest::addColumn<QImageIOHandler::Transformations>("transformation");
    QTest::newRow("upright") << QImageIOHandler::Transformations(QImageIOHandler::TransformationNone);
    QTest::newRow("mirrored")
        << QImageIOHandler::Transformations(QImageIOHandler::TransformationMirror);
    QTest::newRow("upside down")
        << QImageIOHandler::Transformations(QImageIOHandler::TransformationRotate180);
    QTest::newRow("flipped") << QImageIOHandler::Transformations(QImageIOHandler::TransformationFlip);
    QTest::newRow("mirrored and turned a quarter")
        << QImageIOHandler::Transformations(QImageIOHandler::TransformationMirrorAndRotate90);
    QTest::newRow("turned a quarter clockwise")
        << QImageIOHandler::Transformations(QImageIOHandler::TransformationRotate90);
    QTest::newRow("flipped and turned a quarter")
        << QImageIOHandler::Transformations(QImageIOHandler::TransformationFlipAndRotate90);
    QTest::newRow("turned a quarter anticlockwise")
        << QImageIOHandler::Transformations(QImageIOHandler::TransformationRotate270);
}

void TestImageRegion::jpegPartsFollowTheOrientation()
{
    QFETCH(QImageIOHandler::Transformations, transformation);
    const QString path = m_dir.filePath(QStringLiteral("turned-%1.jpg").arg(int(transformation)));
    QImageWriter writer(path, "jpeg");
    writer.setQuality(95);
    writer.setTransformation(transformation);
    QVERIFY(writer.write(smoothPicture(QSize(240, 160))));
    QVERIFY(readsRegions(path));
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QImage reference = reader.read();
    QVERIFY(!reference.isNull());

    // A part of the picture as shown, which lies elsewhere in the file.
    const QRect region(20, 30, 100, 70);
    const QImage part = readImageRegion(path, region);
    QCOMPARE(part.format(), QImage::Format_RGB32);
    int off = difference(part, reference.copy(region));
    QVERIFY2(off <= 4, qPrintable(QString::number(off)));
    const QSize size(40, 28);
    off = difference(readImageRegion(path, region, size),
                     smoothlyScaled(reference.copy(region), size));
    QVERIFY2(off <= 6, qPrintable(QString::number(off)));
}

void TestImageRegion::readsOtherFormatsWhole()
{
    const QString path = m_dir.filePath(QStringLiteral("other.bmp"));
    const QImage source = smoothPicture(QSize(120, 90));
    QVERIFY(QImageWriter(path, "bmp").write(source));
    QVERIFY(!readsRegions(path));
    const QRect region(10, 20, 50, 40);
    QCOMPARE(difference(readImageRegion(path, region), source.copy(region)), 0);
    QVERIFY(difference(readImageRegion(path, region, QSize(25, 20)),
                       smoothlyScaled(source.copy(region), QSize(25, 20)))
            <= 1);
}

void TestImageRegion::regionIsCutToThePicture()
{
    const QString path = m_dir.filePath(QStringLiteral("edges.png"));
    const QImage source = smoothPicture(QSize(120, 90));
    QVERIFY(QImageWriter(path, "png").write(source));

    // Cut to the picture, and never enlarged.
    QCOMPARE(difference(readImageRegion(path, QRect(100, 80, 50, 50)),
                        source.copy(QRect(100, 80, 20, 10))),
             0);
    QCOMPARE(readImageRegion(path, QRect(0, 0, 120, 90), QSize(500, 400)).size(), QSize(120, 90));
    QCOMPARE(readImageRegion(path, QRect(-10, -10, 1000, 1000)).size(), QSize(120, 90));

    QString error;
    QVERIFY(readImageRegion(path, QRect(200, 0, 10, 10), {}, &error).isNull());
    QVERIFY(!error.isEmpty());
    error.clear();
    QVERIFY(readImageRegion(m_dir.filePath(QStringLiteral("missing.png")), QRect(0, 0, 10, 10),
                            {}, &error)
                .isNull());
    QVERIFY(!error.isEmpty());
    QVERIFY(!readsRegions(m_dir.filePath(QStringLiteral("missing.png"))));

    // A file that only looks like a PNG.
    const QString broken = m_dir.filePath(QStringLiteral("broken.png"));
    QFile file(broken);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QFile original(path);
    QVERIFY(original.open(QIODevice::ReadOnly));
    file.write(original.read(original.size() / 2));
    file.close();
    error.clear();
    QVERIFY(readImageRegion(broken, QRect(0, 0, 120, 90), {}, &error).isNull());
    QVERIFY(!error.isEmpty());
}

QTEST_MAIN(TestImageRegion)
#include "tst_imageregion.moc"
