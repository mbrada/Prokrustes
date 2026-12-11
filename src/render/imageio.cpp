// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/imageio.h"

#include <QImageIOHandler>
#include <QImageReader>

#include <algorithm>

namespace bb::render {
namespace {

constexpr int kAllocationLimitMiB = 4096;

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

QImage makePreviewImage(const QImage &image, int maxSide)
{
    if (image.isNull() || std::max(image.width(), image.height()) <= maxSide)
        return image;
    return image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

} // namespace bb::render
