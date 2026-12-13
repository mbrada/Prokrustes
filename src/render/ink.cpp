// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/ink.h"

#include "render/imageio.h"
#include "render/tones.h"

#include <QImageReader>

#include <vector>

namespace pk::render {

QImage loadInkSample(const QString &path)
{
    if (isVectorSource(path))
        return {};
    // Only CMYK pictures are read; a header that does not say is read to find out.
    const QImage::Format format = QImageReader(path).imageFormat();
    if (format != QImage::Format_Invalid && format != QImage::Format_CMYK8888)
        return {};
    const QImage sample = loadImagePreview(path, kInkSampleSide).thumbnail;
    return sample.format() == QImage::Format_CMYK8888 ? sample : QImage();
}

core::InkMap inkMap(const QImage &cmyk)
{
    if (cmyk.format() != QImage::Format_CMYK8888 || cmyk.isNull())
        return {};
    std::vector<float> cells;
    cells.reserve(size_t(cmyk.width()) * size_t(cmyk.height()));
    constexpr float kPercentPerByte = 100.0f / 255.0f;
    for (int y = 0; y < cmyk.height(); ++y) {
        const uchar *pixel = cmyk.constScanLine(y);
        for (int x = 0; x < cmyk.width(); ++x, pixel += 4)
            cells.push_back(float(pixel[0] + pixel[1] + pixel[2] + pixel[3]) * kPercentPerByte);
    }
    return core::InkMap(cmyk.width(), cmyk.height(), std::move(cells));
}

core::InkMap inkMap(const QImage &sample, const core::ImageTones &tones,
                    const OutputProfile &profile)
{
    if (!passesUnchanged(sample, profile))
        return {};
    return inkMap(withTones(sample, tones));
}

} // namespace pk::render
