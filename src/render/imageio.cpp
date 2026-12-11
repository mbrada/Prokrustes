// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/imageio.h"

#include <QDir>
#include <QImageIOHandler>
#include <QImageReader>

#include <algorithm>
#include <cmath>

namespace bb::render {
namespace {

constexpr int kAllocationLimitMiB = 4096;

bool isAsciiDigit(QChar c)
{
    return c >= u'0' && c <= u'9';
}

// The digits of `text` from `start` on, without leading zeros (one zero stays).
QStringView numberAt(QStringView text, qsizetype start, qsizetype *end)
{
    qsizetype stop = start;
    while (stop < text.size() && isAsciiDigit(text[stop]))
        ++stop;
    *end = stop;
    while (start < stop - 1 && text[start] == u'0')
        ++start;
    return text.sliced(start, stop - start);
}

} // namespace

QImage loadImage(const QString &path, QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setAllocationLimit(kAllocationLimitMiB);
    QImage image = reader.read();
    if (image.isNull() && error)
        *error = reader.errorString();
    return image;
}

QSize readImageSize(const QString &path, QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setAllocationLimit(kAllocationLimitMiB);
    const QSize stored = reader.size();
    if (stored.isValid()) {
        const bool quarterTurn = reader.transformation() & QImageIOHandler::TransformationRotate90;
        return quarterTurn ? stored.transposed() : stored;
    }
    // Formats without a size in their header have to be decoded.
    const QImage image = reader.read();
    if (image.isNull()) {
        if (error)
            *error = reader.errorString();
        return {};
    }
    return image.size();
}

QImage loadImageForPrint(const QString &path, QSizeF minimum, QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setAllocationLimit(kAllocationLimitMiB);

    // Like the header's size, the scaled size is before the EXIF rotation.
    const QSize stored = reader.size();
    if (stored.isValid() && !minimum.isEmpty()) {
        const bool quarterTurn = reader.transformation() & QImageIOHandler::TransformationRotate90;
        const QSizeF wanted = quarterTurn ? minimum.transposed() : minimum;
        const double scale = std::max(wanted.width() / stored.width(),
                                      wanted.height() / stored.height());
        if (scale < 1.0) {
            reader.setScaledSize(QSize(static_cast<int>(std::ceil(stored.width() * scale)),
                                       static_cast<int>(std::ceil(stored.height() * scale))));
        }
    }
    QImage image = reader.read();
    if (image.isNull() && error)
        *error = reader.errorString();
    return image;
}

ImagePreview loadImagePreview(const QString &path, int maxSide)
{
    ImagePreview preview;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setAllocationLimit(kAllocationLimitMiB);

    // The size from the header is before the EXIF rotation, and so is the scaled size;
    // the reader rotates after scaling.
    const QSize stored = reader.size();
    if (stored.isValid() && std::max(stored.width(), stored.height()) > maxSide)
        reader.setScaledSize(stored.scaled(maxSide, maxSide, Qt::KeepAspectRatio));

    QImage image = reader.read();
    if (image.isNull()) {
        preview.error = reader.errorString();
        return preview;
    }
    if (stored.isValid()) {
        const bool quarterTurn = reader.transformation() & QImageIOHandler::TransformationRotate90;
        preview.pixelSize = quarterTurn ? stored.transposed() : stored;
    } else {
        preview.pixelSize = image.size();
    }
    preview.thumbnail = makePreviewImage(image, maxSide);
    return preview;
}

QStringList imageFilesIn(const QString &folder)
{
    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        patterns << QStringLiteral("*.") + QString::fromLatin1(format);
    const QDir dir(folder);
    QStringList names = dir.entryList(patterns, QDir::Files | QDir::Readable);
    std::sort(names.begin(), names.end(),
              [](const QString &a, const QString &b) { return naturalLess(a, b); });
    for (QString &name : names)
        name = dir.filePath(name);
    return names;
}

bool naturalLess(QStringView a, QStringView b)
{
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < a.size() && j < b.size()) {
        if (isAsciiDigit(a[i]) && isAsciiDigit(b[j])) {
            const QStringView numberA = numberAt(a, i, &i);
            const QStringView numberB = numberAt(b, j, &j);
            if (numberA.size() != numberB.size())
                return numberA.size() < numberB.size();
            if (const int order = numberA.compare(numberB))
                return order < 0;
            continue;
        }
        const QChar charA = a[i].toCaseFolded();
        const QChar charB = b[j].toCaseFolded();
        if (charA != charB)
            return charA < charB;
        ++i;
        ++j;
    }
    if (i < a.size() || j < b.size())
        return j < b.size();
    return a.compare(b) < 0;
}

QImage makePreviewImage(const QImage &image, int maxSide)
{
    if (image.isNull() || std::max(image.width(), image.height()) <= maxSide)
        return image;
    return image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

} // namespace bb::render
