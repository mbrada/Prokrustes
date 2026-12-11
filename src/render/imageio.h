// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>
#include <QString>

namespace bb::render {

// Loads an image with its EXIF orientation applied. Posters need big sources,
// so Qt's default 256 MiB allocation limit is raised.
QImage loadImage(const QString &path, QString *error = nullptr);

// Downscaled copy for the screen. Rendering maps any image onto the poster size,
// so a preview copy gives the same layout without resampling the original on
// every repaint.
QImage makePreviewImage(const QImage &image, int maxSide = 2048);

} // namespace bb::render
