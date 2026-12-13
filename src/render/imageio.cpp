// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/imageio.h"

#include "render/drawing.h"
#include "render/exif.h"
#include "render/imageregion.h"
#include "render/pdf_boxes.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImageIOHandler>
#include <QImageReader>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <functional>

namespace pk::render {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::render)
};

constexpr int kAllocationLimitMiB = 4096;

// The natural size of a drawing in whole units, at least 1 × 1.
QSize roundedSize(QSizeF size)
{
    return QSize(std::max(1, qRound(size.width())), std::max(1, qRound(size.height())));
}

// Renders the drawing `path` names at the size `renderSize` gives for its natural size.
Drawing loadDrawingSource(const QString &path,
                          const std::function<QSize(QSizeF natural)> &renderSize = {})
{
    const SourceFile source = splitSource(path);
    return loadDrawing(source.file, source.page, renderSize);
}

// Sets `error` from a drawing that failed, and gives its image.
QImage drawingImage(const Drawing &drawing, QString *error)
{
    if (!drawing.error.isEmpty() && error)
        *error = drawing.error;
    return drawing.error.isEmpty() ? drawing.image : QImage();
}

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


// The picture at `path` as shown (with its EXIF orientation), its size in `whole`, read at
// the size `sizeFor` gives for that, no larger than the picture: decoded at that size, and
// only as much of it at once as that needs, where the format allows (readImageRegion()).
QImage readScaled(const QString &path, const std::function<QSize(QSize)> &sizeFor, QSize &whole,
                  QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setAllocationLimit(kAllocationLimitMiB);
    const QSize stored = reader.size();
    if (!stored.isValid()) {
        // A format without the size in its header is decoded whole first.
        QImage image = reader.read();
        if (image.isNull()) {
            if (error)
                *error = reader.errorString();
            return {};
        }
        whole = image.size();
        const QSize size = sizeFor(whole).boundedTo(whole);
        if (size != whole)
            image = image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        return image;
    }
    const bool quarterTurn = reader.transformation() & QImageIOHandler::TransformationRotate90;
    whole = quarterTurn ? stored.transposed() : stored;
    return readImageRegion(path, QRect(QPoint(), whole), sizeFor(whole), error);
}

} // namespace

SourceFile splitSource(const QString &path)
{
    static const QRegularExpression page(QStringLiteral("^(.+\\.pdf)#page=([1-9][0-9]{0,5})$"),
                                         QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = page.match(path);
    if (!match.hasMatch())
        return {path, 0};
    return {match.captured(1), match.captured(2).toInt()};
}

QString pageSource(const QString &file, int page)
{
    return page < 1 ? file : QStringLiteral("%1#page=%2").arg(file).arg(page);
}

QString sourceName(const QString &path)
{
    const SourceFile source = splitSource(path);
    const QString name = QFileInfo(source.file).fileName();
    return source.page > 0 ? Tr::tr("%1, page %2").arg(name).arg(source.page) : name;
}

QString sourceBaseName(const QString &path)
{
    const SourceFile source = splitSource(path);
    const QString name = QFileInfo(source.file).completeBaseName();
    return source.page > 0 ? QStringLiteral("%1-%2").arg(name).arg(source.page) : name;
}

bool isVectorSource(const QString &path)
{
    return isDrawingFile(splitSource(path).file);
}

std::optional<QRectF> sourceTrim(const QString &path)
{
    const SourceFile source = splitSource(path);
    if (!canReadPdf() || QFileInfo(source.file).suffix().toLower() != u"pdf")
        return std::nullopt;
    return pdfTrimShare(source.file, std::max(source.page, 1));
}

QStringList expandSources(const QStringList &paths)
{
    QStringList sources;
    for (const QString &path : paths) {
        const SourceFile source = splitSource(path);
        if (source.page > 0 || !canReadPdf() || QFileInfo(path).suffix().toLower() != u"pdf") {
            sources << path;
            continue;
        }
        const int pages = loadDrawing(path, 1).pages;
        if (pages < 2) {
            sources << path;
            continue;
        }
        for (int page = 1; page <= pages; ++page)
            sources << pageSource(path, page);
    }
    return sources;
}

QImage loadImage(const QString &path, QString *error)
{
    if (isVectorSource(path)) {
        return drawingImage(
            loadDrawingSource(path, [](QSizeF natural) { return drawingRenderSize(natural, {}); }),
            error);
    }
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
    if (isVectorSource(path)) {
        const Drawing drawing = loadDrawingSource(path);
        if (!drawing.isValid()) {
            if (error)
                *error = drawing.error;
            return {};
        }
        return roundedSize(drawing.size);
    }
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
    if (isVectorSource(path)) {
        return drawingImage(loadDrawingSource(path,
                                              [minimum](QSizeF natural) {
                                                  return drawingRenderSize(natural, minimum);
                                              }),
                            error);
    }
    QSize whole;
    return readScaled(
        path,
        [minimum](QSize size) {
            if (minimum.isEmpty())
                return size;
            const double scale =
                std::max(minimum.width() / size.width(), minimum.height() / size.height());
            if (scale >= 1.0)
                return size;
            return QSize(static_cast<int>(std::ceil(size.width() * scale)),
                         static_cast<int>(std::ceil(size.height() * scale)));
        },
        whole, error);
}

ImagePreview loadImagePreview(const QString &path, int maxSide)
{
    ImagePreview preview;
    if (isVectorSource(path)) {
        // Small drawings are enlarged too: the preview shows them as sharp as they print.
        const Drawing drawing = loadDrawingSource(path, [maxSide](QSizeF natural) {
            const QSizeF fitted = natural.scaled(maxSide, maxSide, Qt::KeepAspectRatio);
            return QSize(std::max(1, qRound(fitted.width())),
                         std::max(1, qRound(fitted.height())));
        });
        preview.vector = true;
        if (splitSource(path).file.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
            preview.pages = drawing.pages;
        if (!drawing.isValid()) {
            preview.error = drawing.error;
            return preview;
        }
        preview.pixelSize = roundedSize(drawing.size);
        preview.thumbnail = drawing.image;
        preview.trim = sourceTrim(path).value_or(QRectF());
        preview.vectors = drawingVectors(path, drawing.size);
        return preview;
    }
    const QImage image = readScaled(
        path,
        [maxSide](QSize size) {
            if (std::max(size.width(), size.height()) <= maxSide)
                return size;
            return size.scaled(maxSide, maxSide, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
        },
        preview.pixelSize, &preview.error);
    if (image.isNull()) {
        preview.pixelSize = QSize();
        return preview;
    }
    preview.thumbnail = makePreviewImage(image, maxSide);
    preview.taken = photoTakenOn(path);
    return preview;
}

QStringList imageFilePatterns()
{
    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        patterns << QStringLiteral("*.") + QString::fromLatin1(format).toLower();
    for (const QString &suffix : drawingSuffixes())
        patterns << QStringLiteral("*.") + suffix;
    patterns.removeDuplicates();
    return patterns;
}

QStringList imageFilesIn(const QString &folder)
{
    const QDir dir(folder);
    QStringList names = dir.entryList(imageFilePatterns(), QDir::Files | QDir::Readable);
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

} // namespace pk::render
