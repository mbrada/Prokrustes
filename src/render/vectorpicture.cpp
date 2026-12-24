// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/vectorpicture.h"

#include "core/adjust.h"

#include <QFile>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>

#include <zlib.h>

#include <optional>

namespace pk::render {
namespace {

// Compressed SVG drawings (.svgz) are gzip files.
bool isGzip(const QByteArray &data)
{
    return data.size() > 2 && static_cast<unsigned char>(data[0]) == 0x1f
           && static_cast<unsigned char>(data[1]) == 0x8b;
}

// The contents of gzip `data`, at most `limit` bytes; nullopt when it is damaged or larger.
// `data` is smaller than 4 GB.
std::optional<QByteArray> gunzip(const QByteArray &data, qsizetype limit)
{
    z_stream stream{};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK)
        return std::nullopt;
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = static_cast<uInt>(data.size());
    QByteArray result;
    constexpr uInt kChunk = 65536;
    QByteArray buffer(kChunk, Qt::Uninitialized);
    int status = Z_OK;
    while (status == Z_OK) {
        stream.next_out = reinterpret_cast<Bytef *>(buffer.data());
        stream.avail_out = kChunk;
        status = inflate(&stream, Z_NO_FLUSH);
        if (status != Z_OK && status != Z_STREAM_END)
            break;
        result.append(buffer.constData(), static_cast<qsizetype>(kChunk - stream.avail_out));
        if (result.size() > limit)
            status = Z_MEM_ERROR;
    }
    inflateEnd(&stream);
    if (status != Z_STREAM_END)
        return std::nullopt;
    return result;
}

} // namespace

QTransform pictureTransform(const core::Placement &placement, QSizeF size)
{
    // As drawPlacement() in sheet_renderer.cpp draws a raster picture: the share of the
    // straightened picture into a frame turned back by the placement's quarter turns,
    // mirrored about its middle, which then turns into place about the middle of the drawn
    // rectangle.
    const QSizeF whole = core::straightenedSize(size, placement.straighten);
    const QRectF &share = placement.source;
    const QRectF part(share.x() * whole.width(), share.y() * whole.height(),
                      share.width() * whole.width(), share.height() * whole.height());
    const QRectF target = placement.drawn();
    const int turns = core::normalizedTurns(placement.quarterTurns);
    const QSizeF frame = core::turnedSize(target.size(), turns);
    if (part.isEmpty())
        return QTransform(0.0, 0.0, 0.0, 0.0, target.center().x(), target.center().y());
    QTransform transform;
    transform.translate(target.center().x(), target.center().y());
    transform.rotate(90.0 * turns);
    transform.scale(placement.mirror.horizontal ? -1.0 : 1.0,
                    placement.mirror.vertical ? -1.0 : 1.0);
    transform.translate(-frame.width() / 2.0, -frame.height() / 2.0);
    transform.scale(frame.width() / part.width(), frame.height() / part.height());
    transform.translate(-part.x(), -part.y());
    if (placement.straighten != 0.0) {
        // The picture as stored to the straightened one: turned about its centre.
        QTransform turn;
        turn.translate(whole.width() / 2.0, whole.height() / 2.0);
        turn.rotate(placement.straighten);
        turn.translate(-size.width() / 2.0, -size.height() / 2.0);
        transform = turn * transform;
    }
    return transform;
}

int normalizedPageRotation(long long rotate)
{
    const long long turns = (rotate / 90 % 4 + 4) % 4;
    return static_cast<int>(turns) * 90;
}

QTransform pdfPageTransform(const QRectF &shown, int rotate, QSizeF size)
{
    const double width = shown.width();
    const double height = shown.height();
    // Upright first: x from the left edge, y down from the upper edge.
    const QTransform upright(1.0, 0.0, 0.0, -1.0, -shown.left(), shown.bottom());
    // Then turned clockwise, the corner that comes to the top left at the origin.
    QTransform turn;
    QSizeF turned(width, height);
    switch (normalizedPageRotation(rotate)) {
    case 90:
        turn = QTransform(0.0, 1.0, -1.0, 0.0, height, 0.0);
        turned.transpose();
        break;
    case 180:
        turn = QTransform(-1.0, 0.0, 0.0, -1.0, width, height);
        break;
    case 270:
        turn = QTransform(0.0, -1.0, 1.0, 0.0, 0.0, width);
        turned.transpose();
        break;
    default:
        break;
    }
    if (turned.isEmpty())
        return upright * turn;
    return upright * turn
           * QTransform::fromScale(size.width() / turned.width(), size.height() / turned.height());
}

bool svgTextNeedsPixels(const QByteArray &svg)
{
    // Byte for byte, which keeps the markup of UTF-8 as it is.
    const QString text = QString::fromLatin1(svg);
    static const QRegularExpression buffered(
        QStringLiteral(R"(<(?:[\w.-]+:)?(?:filter|mask|pattern)[\s/>])"));
    if (text.contains(buffered))
        return true;
    // An attribute or a CSS property, not fill-opacity and the like.
    static const QRegularExpression opacity(QStringLiteral(
        R"((?<![\w-])opacity\s*(?:=\s*["']?|:\s*)([-+]?(?:[0-9]*\.)?[0-9]+(?:[eE][-+]?[0-9]+)?)(%?))"));
    for (const QRegularExpressionMatch &match : opacity.globalMatch(text)) {
        double value = match.captured(1).toDouble();
        if (!match.captured(2).isEmpty())
            value /= 100.0;
        if (value < 1.0)
            return true;
    }
    return false;
}

bool svgNeedsPixels(const QString &path)
{
    // Larger drawings are not worth reading through: they print rendered.
    constexpr qsizetype kMaxText = qsizetype(256) * 1024 * 1024;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > kMaxText)
        return true;
    const QByteArray data = file.readAll();
    if (!isGzip(data))
        return svgTextNeedsPixels(data);
    const std::optional<QByteArray> text = gunzip(data, kMaxText);
    return !text || svgTextNeedsPixels(*text);
}

bool drawSvgPicture(QPainter &painter, const core::Placement &placement,
                    const VectorPicture &picture, const QColor &paper)
{
    QSvgRenderer svg(picture.file);
    if (!svg.isValid() || picture.size.isEmpty())
        return false;
    const QRectF drawn = placement.drawn();
    painter.save();
    painter.setClipRect(drawn, Qt::IntersectClip);
    // A rendered drawing lies on white paper; so does this one, over anything beneath.
    painter.fillRect(drawn, paper);
    painter.setTransform(pictureTransform(placement, picture.size), true);
    svg.render(&painter, QRectF(QPointF(0.0, 0.0), picture.size));
    painter.restore();
    return true;
}

} // namespace pk::render
