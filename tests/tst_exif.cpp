// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/exif.h"
#include "render/imageio.h"

#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

using namespace pk::render;

namespace {

const QDate kOriginal(2024, 7, 14);
const QDate kDigitized(2024, 7, 15);
const QDate kChanged(2025, 1, 2);

QByteArray stamp(QDate date)
{
    return date.toString(QStringLiteral("yyyy:MM:dd")).toLatin1() + " 10:20:30";
}

// A number of `bytes` bytes in the byte order of a TIFF structure, or big-endian.
QByteArray number(quint64 value, int bytes, bool little = false)
{
    QByteArray data(bytes, '\0');
    for (int i = 0; i < bytes; ++i) {
        const int shift = 8 * (little ? i : bytes - 1 - i);
        data[i] = static_cast<char>((value >> shift) & 0xFF);
    }
    return data;
}

// EXIF data as cameras write it: the day it was last changed in the first directory, the
// days it was taken and digitised in the EXIF directory; empty ones are left out.
QByteArray tiff(bool little, const QByteArray &changed, const QByteArray &original,
                const QByteArray &digitized = {})
{
    struct Entry
    {
        quint16 tag;
        QByteArray text;
    };
    std::vector<Entry> first;
    if (!changed.isEmpty())
        first.push_back({0x0132, changed});
    std::vector<Entry> exif;
    if (!original.isEmpty())
        exif.push_back({0x9003, original});
    if (!digitized.isEmpty())
        exif.push_back({0x9004, digitized});

    const auto directorySize = [](size_t entries) {
        return 2 + 12 * static_cast<int>(entries) + 4;
    };
    const int firstAt = 8;
    const int exifAt = firstAt + directorySize(first.size() + 1);
    int textAt = exifAt + directorySize(exif.size());
    QByteArray texts;
    const auto directory = [&](const std::vector<Entry> &entries, int exifPointer) {
        QByteArray data = number(entries.size() + (exifPointer ? 1 : 0), 2, little);
        for (const Entry &entry : entries) {
            const QByteArray text = entry.text + '\0';
            data += number(entry.tag, 2, little) + number(2, 2, little)
                    + number(static_cast<quint64>(text.size()), 4, little)
                    + number(static_cast<quint64>(textAt + texts.size()), 4, little);
            texts += text;
        }
        if (exifPointer)
            data += number(0x8769, 2, little) + number(4, 2, little) + number(1, 4, little)
                    + number(static_cast<quint64>(exifPointer), 4, little);
        return data + number(0, 4, little);
    };
    QByteArray data = little ? QByteArray("II") : QByteArray("MM");
    data += number(42, 2, little) + number(firstAt, 4, little);
    data += directory(first, exifAt);
    data += directory(exif, 0);
    Q_ASSERT(data.size() == textAt);
    return data + texts;
}

QByteArray exifData()
{
    return tiff(false, stamp(kChanged), stamp(kOriginal));
}

QByteArray encoded(const char *format)
{
    QImage image(8, 6, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return data;
}

// A JPEG file with its EXIF data in an APP1 segment after the JFIF one, as cameras and
// editors leave them.
QByteArray jpeg(const QByteArray &exif)
{
    QByteArray data = encoded("JPEG");
    const QByteArray segment = QByteArray("Exif\0\0", 6) + exif;
    int at = 2;
    if (static_cast<uchar>(data[3]) == 0xE0) // after the JFIF segment
        at += 2 + ((static_cast<uchar>(data[4]) << 8) | static_cast<uchar>(data[5]));
    data.insert(at, QByteArray("\xFF\xE1") + number(static_cast<quint64>(segment.size()) + 2, 2)
                        + segment);
    return data;
}

quint32 crc32(const QByteArray &data)
{
    quint32 crc = 0xFFFFFFFF;
    for (char c : data) {
        crc ^= static_cast<uchar>(c);
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320 & (0u - (crc & 1)));
    }
    return ~crc;
}

// A PNG file with an eXIf chunk after its header chunk.
QByteArray png(const QByteArray &exif)
{
    QByteArray data = encoded("PNG");
    const QByteArray body = QByteArray("eXIf") + exif;
    data.insert(8 + 25, number(static_cast<quint64>(exif.size()), 4) + body
                            + number(crc32(body), 4));
    return data;
}

QByteArray riffChunk(const QByteArray &type, const QByteArray &payload)
{
    QByteArray chunk = type + number(static_cast<quint64>(payload.size()), 4, true) + payload;
    if (payload.size() % 2)
        chunk += '\0';
    return chunk;
}

// The chunks of a WebP file, an odd one before the EXIF one, which carries "Exif\0\0" in
// front as some programs write it.
QByteArray webp(const QByteArray &exif)
{
    const QByteArray chunks = riffChunk("VP8X", QByteArray(10, '\0'))
                              + riffChunk("ICCP", QByteArray(3, 'x'))
                              + riffChunk("EXIF", QByteArray("Exif\0\0", 6) + exif);
    return "RIFF" + number(static_cast<quint64>(chunks.size()) + 4, 4, true) + "WEBP" + chunks;
}

QByteArray box(const QByteArray &type, const QByteArray &payload)
{
    return number(static_cast<quint64>(payload.size()) + 8, 4) + type + payload;
}

// A JPEG XL container: its signature, a file type and an Exif box that says where in it the
// TIFF structure starts.
QByteArray jpegXl(const QByteArray &exif)
{
    return QByteArray("\0\0\0\x0CJXL \r\n\x87\n", 12) + box("ftyp", "jxl \0\0\0\0jxl ")
           + box("jxlc", QByteArray(16, '\0'))
           + box("Exif", number(6, 4) + QByteArray("Exif\0\0", 6) + exif);
}

QString write(const QTemporaryDir &dir, const QString &name, const QByteArray &data)
{
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
        return {};
    return path;
}

} // namespace

class TestExif : public QObject
{
    Q_OBJECT

private slots:
    void prefersTheDayTaken_data()
    {
        QTest::addColumn<QByteArray>("exif");
        QTest::addColumn<QDate>("expected");
        for (bool little : {false, true}) {
            const QByteArray order = little ? "little-endian " : "big-endian ";
            QTest::newRow(order + "taken") << tiff(little, stamp(kChanged), stamp(kOriginal),
                                                   stamp(kDigitized))
                                           << kOriginal;
            QTest::newRow(order + "digitised")
                << tiff(little, stamp(kChanged), {}, stamp(kDigitized)) << kDigitized;
            QTest::newRow(order + "changed") << tiff(little, stamp(kChanged), {}) << kChanged;
        }
        QTest::newRow("none") << tiff(true, {}, {}) << QDate();
        QTest::newRow("dashes") << tiff(true, {}, "2024-07-14 10:20:30") << kOriginal;
        QTest::newRow("blank taken") << tiff(true, stamp(kChanged), "    :  :     :  :  ")
                                     << kChanged;
        QTest::newRow("no TIFF") << QByteArray("Hello, world") << QDate();
        QTest::newRow("empty") << QByteArray() << QDate();
    }

    void prefersTheDayTaken()
    {
        QFETCH(QByteArray, exif);
        QFETCH(QDate, expected);
        QCOMPARE(exifTakenOn(exif), expected);
    }

    void readsPhotoFiles_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("data");
        QTest::addColumn<QDate>("expected");
        QTest::newRow("jpeg") << QStringLiteral("photo.jpg") << jpeg(exifData()) << kOriginal;
        QTest::newRow("png") << QStringLiteral("photo.png") << png(exifData()) << kOriginal;
        QTest::newRow("webp") << QStringLiteral("photo.webp") << webp(exifData()) << kOriginal;
        QTest::newRow("tiff") << QStringLiteral("photo.tif") << exifData() << kOriginal;
        QTest::newRow("jpeg xl") << QStringLiteral("photo.jxl") << jpegXl(exifData()) << kOriginal;
        // By its contents, not its name.
        QTest::newRow("misnamed") << QStringLiteral("photo.png") << jpeg(exifData()) << kOriginal;
        QTest::newRow("jpeg without") << QStringLiteral("plain.jpg") << encoded("JPEG") << QDate();
        QTest::newRow("png without") << QStringLiteral("plain.png") << encoded("PNG") << QDate();
        QTest::newRow("text") << QStringLiteral("notes.txt") << QByteArray("not a photo")
                              << QDate();
    }

    void readsPhotoFiles()
    {
        QFETCH(QString, name);
        QFETCH(QByteArray, data);
        QFETCH(QDate, expected);
        QTemporaryDir dir;
        const QString path = write(dir, name, data);
        QVERIFY(!path.isEmpty());
        QCOMPARE(photoTakenOn(path), expected);
    }

    // The JPEG and PNG files stay readable as pictures.
    void writtenFilesArePictures()
    {
        for (const QByteArray &data : {jpeg(exifData()), png(exifData())}) {
            QBuffer buffer;
            buffer.setData(data);
            QImageReader reader(&buffer);
            QCOMPARE(reader.read().size(), QSize(8, 6));
        }
    }

    // As phones save them, the EXIF data an item of the HEIF file's meta box, and a JPEG
    // file as exiftool writes it.
    void readsPhotosOfTheTests_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QDate>("expected");
        QTest::newRow("heic") << QStringLiteral("data/phone/photo.heic") << QDate(2026, 12, 12);
        QTest::newRow("avif") << QStringLiteral("data/phone/photo.avif") << QDate(2026, 12, 12);
        QTest::newRow("jpeg") << QStringLiteral("data/camera/dated.jpg") << QDate(2026, 6, 21);
        QTest::newRow("png") << QStringLiteral("data/sample.png") << QDate();
    }

    void readsPhotosOfTheTests()
    {
        QFETCH(QString, file);
        QFETCH(QDate, expected);
        const QString path = QFINDTESTDATA(file);
        QVERIFY(!path.isEmpty());
        QCOMPARE(photoTakenOn(path), expected);
    }

    void previewsCarryTheDay()
    {
        QTemporaryDir dir;
        const QString path = write(dir, QStringLiteral("photo.jpg"), jpeg(exifData()));
        QCOMPARE(loadImagePreview(path, 64).taken, kOriginal);
        QVERIFY(!photoTakenOn(QFINDTESTDATA("data/vector/drawing.svg")).isValid());
        QVERIFY(!photoTakenOn(dir.filePath(QStringLiteral("missing.jpg"))).isValid());
    }

    // Cut short or garbled, files give no date, and nothing reads past their end.
    void survivesBrokenData()
    {
        const QByteArray exif = exifData();
        for (qsizetype length = 0; length < exif.size(); ++length) {
            const QDate date = exifTakenOn(exif.first(length));
            QVERIFY(!date.isValid() || date == kChanged || date == kOriginal);
        }
        QTemporaryDir dir;
        for (const QByteArray &whole : {jpeg(exif), png(exif), webp(exif), jpegXl(exif)}) {
            for (qsizetype length = 0; length < whole.size(); length += 7)
                photoTakenOn(write(dir, QStringLiteral("cut"), whole.first(length)));
        }
        QRandomGenerator random(42);
        for (int i = 0; i < 2000; ++i) {
            QByteArray garbled = exif;
            for (int j = 0; j < 4; ++j)
                garbled[random.bounded(static_cast<int>(garbled.size()))] =
                    static_cast<char>(random.bounded(256));
            exifTakenOn(garbled);
        }
        const QString heic = QFINDTESTDATA("data/phone/photo.heic");
        QFile file(heic);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray phone = file.readAll();
        for (int i = 0; i < 300; ++i) {
            QByteArray garbled = phone.first(std::min<qsizetype>(phone.size(), 4096));
            for (int j = 0; j < 8; ++j)
                garbled[random.bounded(static_cast<int>(garbled.size()))] =
                    static_cast<char>(random.bounded(256));
            photoTakenOn(write(dir, QStringLiteral("garbled.heic"), garbled));
        }
    }
};

QTEST_GUILESS_MAIN(TestExif)
#include "tst_exif.moc"
