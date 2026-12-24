// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/adjust.h"

#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pk::core {
namespace {

// Tolerance for percentages that add up to 100 with rounding.
constexpr double kEpsilon = 1e-9;

// How much smaller than the largest rectangle inside a turned picture the straightened
// one is: smoothing reads a pixel or so around each point, and the corners of the largest
// rectangle touch the picture's edges.
constexpr double kStraightenMargin = 0.005;

// Where a rectangle in 0..1 of an image goes when the image turns one quarter clockwise:
// the left edge becomes the top edge.
QRectF turnClockwise(const QRectF &r)
{
    return {1.0 - r.y() - r.height(), r.x(), r.height(), r.width()};
}

// Where a rectangle in 0..1 of an image goes when the image is mirrored.
QRectF mirrorShare(const QRectF &r, const Mirror &mirror)
{
    return {mirror.horizontal ? 1.0 - r.x() - r.width() : r.x(),
            mirror.vertical ? 1.0 - r.y() - r.height() : r.y(), r.width(), r.height()};
}

} // namespace

double toneLevel(double level, const ImageTones &tones)
{
    double v = std::clamp(level, 0.0, 1.0);
    const double brightness =
        std::clamp(tones.brightness, -kMaxToneChange, kMaxToneChange) / double(kMaxToneChange);
    v = brightness < 0.0 ? v * (1.0 + brightness) : v + (1.0 - v) * brightness;
    // Contrast is the slope through the middle grey: 0 (all grey) at -1, 1 at 0, upright
    // (only black and white) at 1. tan(pi / 4) is a hair below 1, so none skips the step.
    if (tones.contrast != 0) {
        const double contrast =
            std::clamp(tones.contrast, -kMaxToneChange, kMaxToneChange) / double(kMaxToneChange);
        const double slope = std::tan((contrast + 1.0) * std::numbers::pi / 4.0);
        v = std::clamp((v - 0.5) * slope + 0.5, 0.0, 1.0);
    }
    return std::pow(v, 1.0 / std::clamp(tones.gamma, kMinGamma, kMaxGamma));
}

ColourMix saturationMix(int saturation)
{
    // How much of red, green and blue a grey of the same lightness takes (Rec. 709).
    constexpr std::array<double, 3> kGrey{0.2126, 0.7152, 0.0722};
    const double factor =
        1.0 + std::clamp(saturation, -kMaxToneChange, kMaxToneChange) / double(kMaxToneChange);
    // grey + (colour - grey) * factor, written as one mix of the three channels.
    ColourMix mix{};
    for (size_t row = 0; row < 3; ++row) {
        for (size_t column = 0; column < 3; ++column)
            mix[row][column] = (1.0 - factor) * kGrey[column] + (row == column ? factor : 0.0);
    }
    return mix;
}

QString mirrorKey(const Mirror &mirror)
{
    if (mirror.horizontal)
        return mirror.vertical ? QStringLiteral("both") : QStringLiteral("horizontal");
    return mirror.vertical ? QStringLiteral("vertical") : QString();
}

std::optional<Mirror> mirrorFromKey(QStringView key)
{
    for (const Mirror mirror : {Mirror{true, false}, Mirror{false, true}, Mirror{true, true}}) {
        if (key == mirrorKey(mirror))
            return mirror;
    }
    return std::nullopt;
}

QStringList mirrorKeys()
{
    return {mirrorKey({true, false}), mirrorKey({false, true}), mirrorKey({true, true})};
}

int normalizedTurns(int turns)
{
    return ((turns % 4) + 4) % 4;
}

QSizeF turnedSize(QSizeF size, int quarterTurns)
{
    return normalizedTurns(quarterTurns) % 2 ? size.transposed() : size;
}

double straightenScale(QSizeF size, double degrees)
{
    if (degrees == 0.0 || size.isEmpty())
        return 1.0;
    const double angle = std::abs(degrees) * std::numbers::pi / 180.0;
    const double c = std::abs(std::cos(angle));
    const double s = std::abs(std::sin(angle));
    const double w = size.width();
    const double h = size.height();
    // A centred rectangle k * w by k * h, turned, has to stay within w by h.
    const double k = std::min(w / (w * c + h * s), h / (w * s + h * c));
    return k * (1.0 - kStraightenMargin);
}

QSizeF straightenedSize(QSizeF size, double degrees)
{
    return size * straightenScale(size, degrees);
}

QSizeF adjustedSize(QSizeF size, const ImageAdjust &adjust)
{
    const QSizeF turned =
        turnedSize(straightenedSize(size, adjust.straighten), adjust.quarterTurns);
    return {turned.width() * adjust.crop.width(), turned.height() * adjust.crop.height()};
}

double rotationDegrees(const ImageAdjust &adjust)
{
    double degrees = 90.0 * normalizedTurns(adjust.quarterTurns)
                     + (adjust.mirror.reverses() ? -adjust.straighten : adjust.straighten);
    while (degrees > 180.0)
        degrees -= 360.0;
    while (degrees <= -180.0)
        degrees += 360.0;
    return degrees;
}

ImageAdjust rotatedTo(const ImageAdjust &adjust, double degrees)
{
    const int turns = static_cast<int>(std::lround(degrees / 90.0));
    ImageAdjust result = turned(adjust, turns - adjust.quarterTurns);
    // Straightening comes before the mirroring, which shows it turned the other way.
    const double rest = (degrees - 90.0 * turns) * (adjust.mirror.reverses() ? -1.0 : 1.0);
    result.straighten = std::abs(rest) < kEpsilon ? 0.0 : rest;
    return result;
}

QRectF storedShare(const QRectF &share, const ImageAdjust &adjust)
{
    const QRectF &crop = adjust.crop;
    QRectF r(crop.x() + share.x() * crop.width(), crop.y() + share.y() * crop.height(),
             share.width() * crop.width(), share.height() * crop.height());
    // Undoing n clockwise turns is 4 - n more of them.
    for (int i = normalizedTurns(-adjust.quarterTurns); i > 0; --i)
        r = turnClockwise(r);
    return mirrorShare(r, adjust.mirror);
}

ImageAdjust turned(const ImageAdjust &adjust, int turns)
{
    ImageAdjust result = adjust;
    result.quarterTurns = normalizedTurns(adjust.quarterTurns + turns);
    for (int i = normalizedTurns(turns); i > 0; --i)
        result.crop = turnClockwise(result.crop);
    return result;
}

ImageAdjust mirrored(const ImageAdjust &adjust, Qt::Orientation direction)
{
    ImageAdjust result = adjust;
    // The mirroring comes before the turns: on its side, the picture's own top and bottom
    // lie at the left and right.
    const bool onSide = normalizedTurns(adjust.quarterTurns) % 2 != 0;
    bool &flag = (direction == Qt::Horizontal) != onSide ? result.mirror.horizontal
                                                         : result.mirror.vertical;
    flag = !flag;
    result.crop = mirrorShare(
        adjust.crop, {direction == Qt::Horizontal, direction == Qt::Vertical});
    return result;
}

QRectF uncroppedArea(const ImageAdjust &adjust)
{
    const QRectF &crop = adjust.crop;
    return {-crop.x() / crop.width(), -crop.y() / crop.height(), 1.0 / crop.width(),
            1.0 / crop.height()};
}

QRectF bleedShare(const QRectF &share, QSizeF trimSize, const QMarginsF &bleed,
                  const QRectF &available)
{
    if (bleed.isNull())
        return share;
    // Share units per point; the same picture scale on both axes.
    const double sx = share.width() / trimSize.width();
    const double sy = share.height() / trimSize.height();
    const QRectF wanted = share.adjusted(-bleed.left() * sx, -bleed.top() * sy,
                                         bleed.right() * sx, bleed.bottom() * sy);
    const QRectF slack = available.adjusted(-kEpsilon, -kEpsilon, kEpsilon, kEpsilon);
    if (slack.contains(wanted))
        return wanted;

    // Enlarge the picture: fewer share units per point, the same on both axes.
    const double f = std::min({1.0, available.width() / wanted.width(),
                               available.height() / wanted.height()});
    QRectF r(0.0, 0.0, wanted.width() * f, wanted.height() * f);
    // The trim's middle shows the same picture as before; the bleed sits around it.
    const QPointF shift((bleed.right() - bleed.left()) / 2.0 * sx * f,
                        (bleed.bottom() - bleed.top()) / 2.0 * sy * f);
    r.moveCenter(share.center() + shift);
    r.moveLeft(std::clamp(r.left(), available.left(),
                          std::max(available.left(), available.right() - r.width())));
    r.moveTop(std::clamp(r.top(), available.top(),
                         std::max(available.top(), available.bottom() - r.height())));
    return r;
}

QRectF dragCropEdges(const QRectF &crop, int edges, QPointF point, const QRectF &bounds,
                     double aspectRatio, double minimum)
{
    const bool left = edges & CropLeft;
    const bool right = edges & CropRight;
    const bool top = edges & CropTop;
    const bool bottom = edges & CropBottom;
    QRectF r = crop;

    if (aspectRatio <= 0.0) {
        if (left)
            r.setLeft(std::clamp(point.x(), bounds.left(), r.right() - minimum));
        if (right)
            r.setRight(std::clamp(point.x(), r.left() + minimum, bounds.right()));
        if (top)
            r.setTop(std::clamp(point.y(), bounds.top(), r.bottom() - minimum));
        if (bottom)
            r.setBottom(std::clamp(point.y(), r.top() + minimum, bounds.bottom()));
        return r;
    }

    // The smallest size that keeps both sides at least `minimum`.
    const double minWidth = std::max(minimum, minimum * aspectRatio);
    const double minHeight = minWidth / aspectRatio;

    if ((left || right) && (top || bottom)) {
        // A corner: the opposite corner stays, and the size follows the pointer in the
        // direction it moved further.
        const QPointF anchor(left ? r.right() : r.left(), top ? r.bottom() : r.top());
        const double roomX = left ? anchor.x() - bounds.left() : bounds.right() - anchor.x();
        const double roomY = top ? anchor.y() - bounds.top() : bounds.bottom() - anchor.y();
        // Distances towards the dragged corner; past the anchor they turn negative.
        const double dx = left ? anchor.x() - point.x() : point.x() - anchor.x();
        const double dy = top ? anchor.y() - point.y() : point.y() - anchor.y();
        double width = std::max(dx, dy * aspectRatio);
        width = std::max(std::min({width, roomX, roomY * aspectRatio}), minWidth);
        const double height = width / aspectRatio;
        return {left ? anchor.x() - width : anchor.x(), top ? anchor.y() - height : anchor.y(),
                width, height};
    }

    // One edge follows the pointer; the other direction grows from its middle.
    const QPointF centre = r.center();
    if (left || right) {
        const double wanted = left ? r.right() - point.x() : point.x() - r.left();
        const double room = left ? r.right() - bounds.left() : bounds.right() - r.left();
        const double most = std::max(minWidth, std::min(room, bounds.height() * aspectRatio));
        const double width = std::clamp(wanted, minWidth, most);
        const double height = width / aspectRatio;
        const double y = std::clamp(centre.y() - height / 2.0, bounds.top(),
                                    std::max(bounds.top(), bounds.bottom() - height));
        return {left ? crop.right() - width : crop.left(), y, width, height};
    }
    if (top || bottom) {
        const double wanted = top ? r.bottom() - point.y() : point.y() - r.top();
        const double room = top ? r.bottom() - bounds.top() : bounds.bottom() - r.top();
        const double most = std::max(minHeight, std::min(room, bounds.width() / aspectRatio));
        const double height = std::clamp(wanted, minHeight, most);
        const double width = height * aspectRatio;
        const double x = std::clamp(centre.x() - width / 2.0, bounds.left(),
                                    std::max(bounds.left(), bounds.right() - width));
        return {x, top ? crop.bottom() - height : crop.top(), width, height};
    }
    return r;
}

QRectF moveCrop(const QRectF &crop, QPointF offset, const QRectF &bounds)
{
    QRectF r = crop.translated(offset);
    r.moveLeft(std::clamp(r.left(), bounds.left(),
                          std::max(bounds.left(), bounds.right() - r.width())));
    r.moveTop(std::clamp(r.top(), bounds.top(),
                         std::max(bounds.top(), bounds.bottom() - r.height())));
    return r;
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

} // namespace pk::core
