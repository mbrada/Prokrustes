// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/adjust.h"

#include <QRegularExpression>
#include <QString>

namespace bb::core {
namespace {

// Tolerance for percentages that add up to 100 with rounding.
constexpr double kEpsilon = 1e-9;

// Where a rectangle in 0..1 of an image goes when the image turns one quarter clockwise:
// the left edge becomes the top edge.
QRectF turnClockwise(const QRectF &r)
{
    return {1.0 - r.y() - r.height(), r.x(), r.height(), r.width()};
}

} // namespace

int normalizedTurns(int turns)
{
    return ((turns % 4) + 4) % 4;
}

QSizeF turnedSize(QSizeF size, int quarterTurns)
{
    return normalizedTurns(quarterTurns) % 2 ? size.transposed() : size;
}

QSizeF adjustedSize(QSizeF size, const ImageAdjust &adjust)
{
    const QSizeF turned = turnedSize(size, adjust.quarterTurns);
    return {turned.width() * adjust.crop.width(), turned.height() * adjust.crop.height()};
}

QRectF storedShare(const QRectF &share, const ImageAdjust &adjust)
{
    const QRectF &crop = adjust.crop;
    QRectF r(crop.x() + share.x() * crop.width(), crop.y() + share.y() * crop.height(),
             share.width() * crop.width(), share.height() * crop.height());
    // Undoing n clockwise turns is 4 - n more of them.
    for (int i = normalizedTurns(-adjust.quarterTurns); i > 0; --i)
        r = turnClockwise(r);
    return r;
}

ImageAdjust turned(const ImageAdjust &adjust, int turns)
{
    ImageAdjust result = adjust;
    result.quarterTurns = normalizedTurns(adjust.quarterTurns + turns);
    for (int i = normalizedTurns(turns); i > 0; --i)
        result.crop = turnClockwise(result.crop);
    return result;
}

std::optional<QRectF> parseCropPercent(QStringView text)
{
    static const QRegularExpression pattern = [] {
        const QString number = QStringLiteral(R"(\s*(\d+(?:\.\d+)?)\s*)");
        return QRegularExpression(u'^' + number + u',' + number + u',' + number + u',' + number
                                  + u'$');
    }();
    const QRegularExpressionMatch match = pattern.match(text.toString());
    if (!match.hasMatch())
        return std::nullopt;

    double values[4];
    for (int i = 0; i < 4; ++i)
        values[i] = match.captured(i + 1).toDouble() / 100.0;
    const QRectF crop(values[0], values[1], values[2], values[3]);
    if (crop.width() <= 0.0 || crop.height() <= 0.0 || crop.right() > 1.0 + kEpsilon
        || crop.bottom() > 1.0 + kEpsilon)
        return std::nullopt;
    return crop;
}

} // namespace bb::core
