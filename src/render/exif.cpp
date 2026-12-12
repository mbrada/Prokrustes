// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/exif.h"

#include <QByteArrayView>
#include <QFile>
#include <QString>

#include <algorithm>
#include <functional>
#include <optional>

namespace pk::render {
namespace {

// No metadata block is read past this size; JPEG's hold 64 KiB at most.
constexpr qint64 kMaxBlock = 4 * 1024 * 1024;
// Nor more than this many segments, chunks, boxes or directory entries looked through.
constexpr int kMaxSteps = 10000;

constexpr QByteArrayView kExifHeader("Exif\0\0", 6);

// Hands out `length` bytes from `offset`, fewer at the end of the data, none past it.
using ReadAt = std::function<QByteArray(qint64 offset, qint64 length)>;

// Reads numbers one after another from `data`; reading past its end gives 0 and makes
// the cursor fail.
class Cursor
{
public:
    explicit Cursor(QByteArrayView data, bool littleEndian = false)
        : m_data(data)
        , m_little(littleEndian)
    {
    }
    // It reads the data where it is: a temporary would be gone before the reading.
    explicit Cursor(QByteArray &&, bool = false) = delete;

    quint64 number(int bytes)
    {
        if (bytes < 0 || bytes > 8 || m_at + bytes > m_data.size()) {
            m_ok = false;
            m_at = m_data.size();
            return 0;
        }
        quint64 value = 0;
        for (int i = 0; i < bytes; ++i) {
            const auto byte = static_cast<quint64>(static_cast<uchar>(m_data[m_at + i]));
            value |= m_little ? byte << (8 * i) : byte << (8 * (bytes - 1 - i));
        }
        m_at += bytes;
        return value;
    }

    QByteArrayView bytes(qsizetype count)
    {
        if (count < 0 || m_at + count > m_data.size()) {
            m_ok = false;
            m_at = m_data.size();
            return {};
        }
        const QByteArrayView taken = m_data.sliced(m_at, count);
        m_at += count;
        return taken;
    }

    void skip(qsizetype count) { bytes(count); }
    bool ok() const { return m_ok; }
    qsizetype at() const { return m_at; }
    bool atEnd() const { return m_at >= m_data.size(); }

private:
    QByteArrayView m_data;
    bool m_little;
    qsizetype m_at = 0;
    bool m_ok = true;
};

// "2026:12:12 17:36:29", the way EXIF writes dates; some programs use dashes.
QDate exifDate(QByteArrayView text)
{
    if (text.size() < 10)
        return {};
    QString day = QString::fromLatin1(text.first(10));
    day.replace(u'-', u':');
    return QDate::fromString(day, QStringLiteral("yyyy:MM:dd"));
}

// The tags of EXIF data that say when the photo was taken.
constexpr quint16 kDateTimeTag = 0x0132;         // last changed, in the first directory
constexpr quint16 kExifDirectoryTag = 0x8769;    // where the EXIF directory starts
constexpr quint16 kDateTimeOriginalTag = 0x9003; // in the EXIF directory
constexpr quint16 kDateTimeDigitizedTag = 0x9004;
constexpr quint16 kAsciiType = 2;

QDate tiffTakenOn(const ReadAt &read)
{
    const QByteArray header = read(0, 8);
    if (header.size() < 8)
        return {};
    bool little = false;
    if (header.startsWith("II"))
        little = true;
    else if (!header.startsWith("MM"))
        return {};
    Cursor cursor(header, little);
    cursor.skip(2);
    if (cursor.number(2) != 42)
        return {};
    const qint64 first = static_cast<qint64>(cursor.number(4));

    // The dates and the start of the EXIF directory in the directory at `offset`.
    struct Found
    {
        QDate changed, original, digitized;
        qint64 exifDirectory = 0;
    } found;
    const auto readDirectory = [&](qint64 offset) {
        const QByteArray countBytes = read(offset, 2);
        Cursor count(countBytes, little);
        const auto entries = std::min<qint64>(static_cast<qint64>(count.number(2)), kMaxSteps);
        const QByteArray table = read(offset + 2, entries * 12);
        Cursor entry(table, little);
        for (qint64 i = 0; i < entries && entry.ok(); ++i) {
            const auto tag = static_cast<quint16>(entry.number(2));
            const auto type = static_cast<quint16>(entry.number(2));
            const auto length = static_cast<qint64>(entry.number(4));
            const QByteArrayView value = entry.bytes(4);
            if (!entry.ok())
                break;
            if (tag == kExifDirectoryTag) {
                found.exifDirectory = static_cast<qint64>(Cursor(value, little).number(4));
                continue;
            }
            if (type != kAsciiType || length < 10 || length > 64)
                continue;
            const QDate date =
                exifDate(read(static_cast<qint64>(Cursor(value, little).number(4)), length));
            if (tag == kDateTimeTag)
                found.changed = date;
            else if (tag == kDateTimeOriginalTag)
                found.original = date;
            else if (tag == kDateTimeDigitizedTag)
                found.digitized = date;
        }
    };
    readDirectory(first);
    if (found.exifDirectory > 0)
        readDirectory(found.exifDirectory);
    for (const QDate &date : {found.original, found.digitized, found.changed}) {
        if (date.isValid())
            return date;
    }
    return {};
}

ReadAt readerOf(const QByteArray &data)
{
    return [&data](qint64 offset, qint64 length) {
        if (offset < 0 || length < 0 || offset >= data.size())
            return QByteArray();
        return data.mid(offset, length);
    };
}

// EXIF data with or without the "Exif\0\0" in front, as PNG and WebP files hold it.
QDate blockTakenOn(QByteArray block)
{
    if (block.startsWith(kExifHeader))
        block.remove(0, kExifHeader.size());
    return exifTakenOn(block);
}

// EXIF data after the four bytes that say where in it the TIFF structure starts, as HEIF
// and JPEG XL files hold it.
QDate itemTakenOn(const QByteArray &item)
{
    Cursor cursor(item);
    const auto start = static_cast<qint64>(cursor.number(4));
    if (!cursor.ok() || start > item.size() - 4)
        return {};
    return exifTakenOn(item.mid(4 + start));
}

QDate jpegTakenOn(const ReadAt &read)
{
    qint64 at = 2;
    for (int step = 0; step < kMaxSteps; ++step) {
        const QByteArray marker = read(at, 4);
        if (marker.size() < 2 || static_cast<uchar>(marker[0]) != 0xFF)
            return {};
        const auto code = static_cast<uchar>(marker[1]);
        if (code == 0xFF) { // fill
            at += 1;
            continue;
        }
        if (code == 0x01 || (code >= 0xD0 && code <= 0xD8)) { // markers on their own
            at += 2;
            continue;
        }
        if (code == 0xDA || code == 0xD9) // the picture starts, or the file ends
            return {};
        Cursor cursor(marker);
        cursor.skip(2);
        const auto length = static_cast<qint64>(cursor.number(2));
        if (!cursor.ok() || length < 2)
            return {};
        if (code == 0xE1) {
            const QByteArray segment = read(at + 4, length - 2);
            if (segment.startsWith(kExifHeader))
                return exifTakenOn(segment.sliced(kExifHeader.size()));
        }
        at += 2 + length;
    }
    return {};
}

QDate pngTakenOn(const ReadAt &read)
{
    qint64 at = 8;
    for (int step = 0; step < kMaxSteps; ++step) {
        const QByteArray header = read(at, 8);
        Cursor chunk(header);
        const auto length = static_cast<qint64>(chunk.number(4));
        const QByteArrayView type = chunk.bytes(4);
        if (!chunk.ok() || type == "IEND")
            return {};
        if (type == "eXIf")
            return length <= kMaxBlock ? blockTakenOn(read(at + 8, length)) : QDate();
        at += 12 + length;
    }
    return {};
}

QDate webpTakenOn(const ReadAt &read)
{
    qint64 at = 12;
    for (int step = 0; step < kMaxSteps; ++step) {
        const QByteArray header = read(at, 8);
        Cursor chunk(header, true);
        const QByteArrayView type = chunk.bytes(4);
        const auto length = static_cast<qint64>(chunk.number(4));
        if (!chunk.ok())
            return {};
        if (type == "EXIF")
            return length <= kMaxBlock ? blockTakenOn(read(at + 8, length)) : QDate();
        at += 8 + length + (length & 1);
    }
    return {};
}

// A box of an ISO base media file (HEIF, AVIF, JPEG XL): where its contents start and
// how long they are, and its type.
struct Box
{
    QByteArray type;
    qint64 start = 0;
    qint64 length = 0;
};

// The boxes one after another from `at` to `end`, read with `read`.
template <typename Visit>
void forEachBox(const ReadAt &read, qint64 at, qint64 end, const Visit &visit)
{
    for (int step = 0; step < kMaxSteps && at + 8 <= end; ++step) {
        const QByteArray header = read(at, 16);
        Cursor cursor(header);
        qint64 size = static_cast<qint64>(cursor.number(4));
        const QByteArray type = cursor.bytes(4).toByteArray();
        if (size == 1)
            size = static_cast<qint64>(cursor.number(8));
        else if (size == 0)
            size = end - at;
        if (!cursor.ok() || size < cursor.at() || size > end - at)
            return;
        if (visit(Box{type, at + cursor.at(), size - cursor.at()}))
            return;
        at += size;
    }
}

// The EXIF item of a HEIF file's meta box: its contents, inside the box, are the item
// information (iinf) and the item locations (iloc), which point into the file.
QDate heifTakenOn(const ReadAt &file, const QByteArray &meta)
{
    const ReadAt read = readerOf(meta);
    std::optional<quint64> exifItem;
    QByteArray locations;
    forEachBox(read, 4, meta.size(), [&](const Box &box) { // after the version and flags
        if (box.type == "iinf") {
            const QByteArray info = meta.mid(box.start, box.length);
            Cursor cursor(info);
            const auto version = cursor.number(1);
            cursor.skip(3);
            cursor.skip(version == 0 ? 2 : 4); // the entry count
            const ReadAt entries = readerOf(info);
            forEachBox(entries, cursor.at(), info.size(), [&](const Box &entry) {
                if (entry.type != "infe")
                    return false;
                Cursor item(QByteArrayView(info).sliced(entry.start, entry.length));
                const auto entryVersion = item.number(1);
                item.skip(3);
                if (entryVersion < 2)
                    return false;
                const quint64 id = item.number(entryVersion == 2 ? 2 : 4);
                item.skip(2); // the protection index
                if (item.ok() && item.bytes(4) == "Exif") {
                    exifItem = id;
                    return true;
                }
                return false;
            });
        } else if (box.type == "iloc") {
            locations = meta.mid(box.start, box.length);
        }
        return false;
    });
    if (!exifItem || locations.isEmpty())
        return {};

    Cursor cursor(locations);
    const auto version = cursor.number(1);
    cursor.skip(3);
    const auto sizes = cursor.number(1);
    const int offsetSize = static_cast<int>(sizes >> 4);
    const int lengthSize = static_cast<int>(sizes & 0xF);
    const auto moreSizes = cursor.number(1);
    const int baseOffsetSize = static_cast<int>(moreSizes >> 4);
    const int indexSize = version == 1 || version == 2 ? static_cast<int>(moreSizes & 0xF) : 0;
    const auto items = cursor.number(version < 2 ? 2 : 4);
    for (quint64 i = 0; i < std::min<quint64>(items, kMaxSteps) && cursor.ok(); ++i) {
        const quint64 id = cursor.number(version < 2 ? 2 : 4);
        quint64 method = 0;
        if (version == 1 || version == 2)
            method = cursor.number(2) & 0xF;
        cursor.skip(2); // the data reference
        const quint64 base = cursor.number(baseOffsetSize);
        const quint64 extents = cursor.number(2);
        QByteArray item;
        for (quint64 e = 0; e < std::min<quint64>(extents, kMaxSteps) && cursor.ok(); ++e) {
            cursor.skip(indexSize);
            const quint64 offset = cursor.number(offsetSize);
            const quint64 length = cursor.number(lengthSize);
            if (id == *exifItem && method == 0 && length <= kMaxBlock
                && item.size() + static_cast<qint64>(length) <= kMaxBlock) {
                item += file(static_cast<qint64>(base + offset), static_cast<qint64>(length));
            }
        }
        if (id == *exifItem)
            return cursor.ok() && method == 0 ? itemTakenOn(item) : QDate();
    }
    return {};
}

QDate isoBoxesTakenOn(const ReadAt &read, qint64 fileSize)
{
    QDate taken;
    forEachBox(read, 0, fileSize, [&](const Box &box) {
        if (box.length > kMaxBlock)
            return false;
        if (box.type == "Exif") // JPEG XL
            taken = itemTakenOn(read(box.start, box.length));
        else if (box.type == "meta") // HEIF, AVIF
            taken = heifTakenOn(read, read(box.start, box.length));
        return taken.isValid();
    });
    return taken;
}

} // namespace

QDate exifTakenOn(const QByteArray &tiff)
{
    return tiffTakenOn(readerOf(tiff));
}

QDate photoTakenOn(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const ReadAt read = [&file](qint64 offset, qint64 length) {
        if (offset < 0 || length < 0 || !file.seek(offset))
            return QByteArray();
        return file.read(std::min(length, kMaxBlock));
    };
    const QByteArray start = read(0, 16);
    if (start.startsWith("\xFF\xD8\xFF"))
        return jpegTakenOn(read);
    if (start.startsWith("II*") || start.startsWith(QByteArrayView("MM\0*", 4)))
        return tiffTakenOn(read);
    if (start.startsWith("\x89PNG\r\n\x1A\n"))
        return pngTakenOn(read);
    if (start.startsWith("RIFF") && start.mid(8, 4) == "WEBP")
        return webpTakenOn(read);
    if (start.mid(4, 4) == "ftyp" || start.mid(4, 4) == "JXL ")
        return isoBoxesTakenOn(read, file.size());
    return {};
}

} // namespace pk::render
