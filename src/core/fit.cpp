// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/fit.h"

namespace cs::core {

bool orientationsDiffer(double aspectRatio, QSizeF size)
{
    if (aspectRatio == 1.0 || size.width() == size.height())
        return false;
    return (aspectRatio > 1.0) != (size.width() > size.height());
}

QRectF alignedRect(QSizeF size, const QRectF &box, Qt::Alignment alignment)
{
    double x = box.left() + (box.width() - size.width()) / 2.0;
    if (alignment & Qt::AlignLeft)
        x = box.left();
    else if (alignment & Qt::AlignRight)
        x = box.right() - size.width();

    double y = box.top() + (box.height() - size.height()) / 2.0;
    if (alignment & Qt::AlignTop)
        y = box.top();
    else if (alignment & Qt::AlignBottom)
        y = box.bottom() - size.height();

    return {QPointF(x, y), size};
}

QRectF fitRect(double aspectRatio, const QRectF &box, Qt::Alignment alignment)
{
    QSizeF size(box.width(), box.width() / aspectRatio);
    if (size.height() > box.height())
        size = QSizeF(box.height() * aspectRatio, box.height());
    return alignedRect(size, box, alignment);
}

QRectF fillShare(double imageAspect, double frameAspect)
{
    if (imageAspect > frameAspect) {
        // Wider than the frame: keep the full height, cut the sides.
        const double width = frameAspect / imageAspect;
        return {(1.0 - width) / 2.0, 0.0, width, 1.0};
    }
    const double height = imageAspect / frameAspect;
    return {0.0, (1.0 - height) / 2.0, 1.0, height};
}

} // namespace cs::core
