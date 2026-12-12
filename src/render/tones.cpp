// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/tones.h"

#include <QSysInfo>

#include <array>
#include <cmath>
#include <cstdint>

namespace pk::render {
namespace {

using Levels = std::array<std::uint8_t, 256>;

// What each 8-bit level becomes; `ink` for channels that count ink, where 0 is white.
Levels levels(const core::ImageTones &tones, bool ink)
{
    Levels table{};
    for (int i = 0; i < 256; ++i) {
        const double light = (ink ? 255 - i : i) / 255.0;
        const int level = static_cast<int>(std::lround(core::toneLevel(light, tones) * 255.0));
        table[static_cast<size_t>(i)] = static_cast<std::uint8_t>(ink ? 255 - level : level);
    }
    return table;
}

// Every byte of the image's pixels through the table, except the one at `skip` in each
// pixel of `bytesPerPixel` bytes (the alpha); -1 maps them all.
void mapBytes(QImage &image, const Levels &table, int bytesPerPixel, int skip)
{
    const int width = image.width() * bytesPerPixel;
    for (int y = 0; y < image.height(); ++y) {
        std::uint8_t *row = image.scanLine(y);
        for (int x = 0; x < width; ++x) {
            if (skip < 0 || x % bytesPerPixel != skip)
                row[x] = table[row[x]];
        }
    }
}

} // namespace

QImage withTones(const QImage &image, const core::ImageTones &tones)
{
    if (image.isNull() || tones.isNeutral())
        return image;
    if (image.format() == QImage::Format_CMYK8888) {
        QImage result = image.copy();
        mapBytes(result, levels(tones, true), 4, -1);
        return result;
    }
    if (image.format() == QImage::Format_Grayscale8) {
        QImage result = image.copy();
        mapBytes(result, levels(tones, false), 1, -1);
        return result;
    }
    // Not premultiplied, so that half-transparent pixels change like the others.
    QImage result = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32
                                                                   : QImage::Format_RGB32);
    // 0xAARRGGBB in a 32-bit word: the alpha is the last byte on big-endian machines.
    const int alpha = QSysInfo::ByteOrder == QSysInfo::LittleEndian ? 3 : 0;
    mapBytes(result, levels(tones, false), 4, alpha);
    return result;
}

} // namespace pk::render
