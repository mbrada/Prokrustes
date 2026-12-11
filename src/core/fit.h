// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QRectF>
#include <QSizeF>
#include <Qt>

namespace bb::core {

// A rectangle of `size` placed in `box` by `alignment`: left, right or centred across,
// top, bottom or centred down. It may stick out of a smaller box.
QRectF alignedRect(QSizeF size, const QRectF &box, Qt::Alignment alignment = Qt::AlignCenter);

// Whether a picture with the aspect ratio (width / height) and a frame of `size` lie
// differently: one wider than tall, the other taller than wide. A square matches both.
bool orientationsDiffer(double aspectRatio, QSizeF size);

// The largest rectangle with the aspect ratio (width / height) that fits in `box`.
QRectF fitRect(double aspectRatio, const QRectF &box, Qt::Alignment alignment = Qt::AlignCenter);

// The centred part of an image with `imageAspect` that has `frameAspect`: what shows
// when the image fills a frame of that shape. In 0..1 of the image.
QRectF fillShare(double imageAspect, double frameAspect);

} // namespace bb::core
