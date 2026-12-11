// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QMarginsF>
#include <QRectF>
#include <QSizeF>
#include <QStringView>

#include <optional>

namespace bb::core {

// Changes to a source image that never touch the file. They apply after the EXIF
// orientation: first the turns, then the crop.
struct ImageAdjust
{
    int quarterTurns = 0;            // clockwise, 0 to 3
    QRectF crop{0.0, 0.0, 1.0, 1.0}; // kept part of the turned image, in 0..1

    bool operator==(const ImageAdjust &) const = default;
};

// Any number of clockwise quarter turns as 0 to 3; negative counts turn anticlockwise.
int normalizedTurns(int turns);

// A size after quarter turns: width and height swap on odd counts.
QSizeF turnedSize(QSizeF size, int quarterTurns);

// The size of the image after the adjustment, in the unit of `size` (usually pixels).
QSizeF adjustedSize(QSizeF size, const ImageAdjust &adjust);

// The part of the stored image that `share` (in 0..1 of the adjusted image) shows.
QRectF storedShare(const QRectF &share, const ImageAdjust &adjust);

// The adjustment with the image turned `turns` more quarters clockwise. The crop turns
// with it, so the same part of the picture stays selected.
ImageAdjust turned(const ImageAdjust &adjust, int turns);

// The whole turned image in the coordinates of shares of the adjusted image: a crop
// leaves picture outside 0..1 that a bleed can still use.
QRectF uncroppedArea(const ImageAdjust &adjust);

// The part of the adjusted image to draw into a trim of `trimSize` grown by `bleed`,
// when `share` fills the trim. It takes picture from beyond the share, past a crop
// too, as far as `available` reaches; where that runs out, the picture is enlarged
// just enough to cover the bleed and moved as little as it has to.
QRectF bleedShare(const QRectF &share, QSizeF trimSize, const QMarginsF &bleed,
                  const QRectF &available);

// Edges of a crop that a drag moves; combine them for corners.
enum CropEdge { CropLeft = 1, CropTop = 2, CropRight = 4, CropBottom = 8 };

// The crop after dragging `edges` to `point`, everything in the coordinates of
// `bounds`, the whole image. With a positive `aspectRatio` (width / height in those
// coordinates) the crop keeps that shape: a corner grows from the opposite corner, an
// edge from the middle of the other direction. The crop stays inside `bounds` and at
// least `minimum` wide and tall.
QRectF dragCropEdges(const QRectF &crop, int edges, QPointF point, const QRectF &bounds,
                     double aspectRatio, double minimum);

// The crop moved by `offset` as far as it stays inside `bounds`.
QRectF moveCrop(const QRectF &crop, QPointF offset, const QRectF &bounds);

// A crop given as "x,y,width,height" in percent of the image, such as "10,0,80,100".
// Returns it in 0..1, or nullopt when it is malformed or leaves the image.
std::optional<QRectF> parseCropPercent(QStringView text);

} // namespace bb::core
