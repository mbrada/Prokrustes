// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/tones.h"

#include <QRgb>

#include <algorithm>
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

// The saturation of three 8-bit channels, mixed in floats for speed.
class Saturation
{
public:
    explicit Saturation(int saturation)
    {
        const core::ColourMix mix = core::saturationMix(saturation);
        for (size_t row = 0; row < 3; ++row) {
            for (size_t column = 0; column < 3; ++column)
                m_mix[row][column] = static_cast<float>(mix[row][column]);
        }
    }

    // The channels mixed. Each row adds up to 1, so the mix serves inks as well as light:
    // the ink a channel leaves out is mixed the same way.
    void apply(int &a, int &b, int &c) const
    {
        const float x = static_cast<float>(a);
        const float y = static_cast<float>(b);
        const float z = static_cast<float>(c);
        a = level(m_mix[0][0] * x + m_mix[0][1] * y + m_mix[0][2] * z);
        b = level(m_mix[1][0] * x + m_mix[1][1] * y + m_mix[1][2] * z);
        c = level(m_mix[2][0] * x + m_mix[2][1] * y + m_mix[2][2] * z);
    }

private:
    static int level(float value)
    {
        return static_cast<int>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
    }

    std::array<std::array<float, 3>, 3> m_mix{};
};

} // namespace

QImage withTones(const QImage &image, const core::ImageTones &tones)
{
    if (image.isNull() || tones.isNeutral())
        return image;
    const bool saturate = tones.saturation != 0;
    const Saturation saturation(tones.saturation);

    if (image.format() == QImage::Format_Grayscale8) {
        // A grey picture has no colour to saturate.
        if (!tones.changesLevels())
            return image;
        QImage result = image.copy();
        const Levels table = levels(tones, false);
        for (int y = 0; y < result.height(); ++y) {
            std::uint8_t *row = result.scanLine(y);
            for (int x = 0; x < result.width(); ++x)
                row[x] = table[row[x]];
        }
        return result;
    }

    if (image.format() == QImage::Format_CMYK8888) {
        // Cyan, magenta, yellow and black, a byte each; the black stays out of the saturation.
        QImage result = image.copy();
        const Levels table = levels(tones, true);
        for (int y = 0; y < result.height(); ++y) {
            std::uint8_t *pixel = result.scanLine(y);
            for (int x = 0; x < result.width(); ++x, pixel += 4) {
                int c = table[pixel[0]];
                int m = table[pixel[1]];
                int ye = table[pixel[2]];
                if (saturate)
                    saturation.apply(c, m, ye);
                pixel[0] = static_cast<std::uint8_t>(c);
                pixel[1] = static_cast<std::uint8_t>(m);
                pixel[2] = static_cast<std::uint8_t>(ye);
                pixel[3] = table[pixel[3]];
            }
        }
        return result;
    }

    // Not premultiplied, so that half-transparent pixels change like the others.
    QImage result = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32
                                                                   : QImage::Format_RGB32);
    const Levels table = levels(tones, false);
    for (int y = 0; y < result.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < result.width(); ++x) {
            const QRgb pixel = row[x];
            int r = table[static_cast<size_t>(qRed(pixel))];
            int g = table[static_cast<size_t>(qGreen(pixel))];
            int b = table[static_cast<size_t>(qBlue(pixel))];
            if (saturate)
                saturation.apply(r, g, b);
            row[x] = qRgba(r, g, b, qAlpha(pixel));
        }
    }
    return result;
}

} // namespace pk::render
