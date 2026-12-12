// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/text.h"

#include "core/adjust.h"
#include "core/units.h"

#include <QLatin1StringView>
#include <QLocale>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

namespace pk::core {
namespace {

// Lines of a caption lie this many times their size apart.
constexpr double kLineHeight = 1.25;
// A watermark is this share of its picture's shorter side high, and stays inside this
// share of the picture both ways.
constexpr double kWatermarkHeight = 0.2;
constexpr double kWatermarkRoom = 0.9;

// The point `p` of a picture standing upright, its top-left corner at the origin, on the
// sheet, where the picture lies in `trim` turned `turns` quarters clockwise.
QPointF onSheet(QPointF p, const QRectF &trim, int turns)
{
    switch (turns) {
    case 1:
        return {trim.right() - p.y(), trim.top() + p.x()};
    case 2:
        return {trim.right() - p.x(), trim.bottom() - p.y()};
    case 3:
        return {trim.left() + p.y(), trim.bottom() - p.x()};
    default:
        return trim.topLeft() + p;
    }
}

std::optional<PictureText> captionOn(const CaptionSettings &settings, const QString &text,
                                     const QRectF &trim, int turns)
{
    const QSizeF upright = turnedSize(trim.size(), turns);
    const double inset = captionInset(settings.fontSize);
    const auto lines = text.count(u'\n') + 1;
    const QSizeF box(upright.width() - 2.0 * inset,
                     static_cast<double>(lines) * settings.fontSize * kLineHeight);
    if (box.width() <= 0.0 || box.height() + 2.0 * inset > upright.height())
        return std::nullopt;
    double y = upright.height() / 2.0;
    if (settings.alignment & Qt::AlignTop)
        y = inset + box.height() / 2.0;
    else if (settings.alignment & Qt::AlignBottom)
        y = upright.height() - inset - box.height() / 2.0;
    Qt::Alignment horizontal = settings.alignment & Qt::AlignHorizontal_Mask;
    if (!horizontal)
        horizontal = Qt::AlignHCenter;

    PictureText caption;
    caption.text = text;
    caption.centre = onSheet(QPointF(upright.width() / 2.0, y), trim, turns);
    caption.size = box;
    caption.angle = 90.0 * turns;
    caption.alignment = horizontal | Qt::AlignVCenter;
    caption.fontSize = settings.fontSize;
    caption.ink = settings.ink;
    caption.clip = trim;
    return caption;
}

std::optional<PictureText> watermarkOn(const WatermarkSettings &settings, const QRectF &trim,
                                       int turns)
{
    const QSizeF upright = turnedSize(trim.size(), turns);
    const double width = upright.width();
    const double height = upright.height();
    if (width <= 0.0 || height <= 0.0)
        return std::nullopt;
    // A box of `boxWidth` × `boxHeight` turned by `diagonal` takes boxWidth·cos + boxHeight·sin
    // across and boxWidth·sin + boxHeight·cos down.
    const double diagonal = std::atan2(height, width);
    const double cos = std::cos(diagonal);
    const double sin = std::sin(diagonal);
    const double boxHeight = std::min(width, height) * kWatermarkHeight;
    const double boxWidth = std::min((kWatermarkRoom * width - boxHeight * sin) / cos,
                                     (kWatermarkRoom * height - boxHeight * cos) / sin);
    if (boxWidth <= 0.0)
        return std::nullopt;

    PictureText watermark;
    watermark.text = settings.text.trimmed();
    watermark.centre = trim.center();
    watermark.size = QSizeF(boxWidth, boxHeight);
    // Rising from the bottom-left corner of the upright picture: anticlockwise.
    watermark.angle = 90.0 * turns - diagonal * 180.0 / std::numbers::pi;
    watermark.alignment = Qt::AlignCenter;
    watermark.ink = settings.ink == TextInk::White ? TextInk::White : TextInk::Black;
    watermark.opacity = std::clamp(settings.opacity, kMinWatermarkOpacity, kMaxWatermarkOpacity)
                        / 100.0;
    watermark.bold = true;
    watermark.clip = trim;
    return watermark;
}

} // namespace

bool CaptionSettings::isOn() const
{
    if (content == CaptionContent::Text)
        return !text.trimmed().isEmpty();
    return content != CaptionContent::None;
}

bool WatermarkSettings::isOn() const
{
    return !text.trimmed().isEmpty();
}

QString captionDate(const QDate &date)
{
    if (!date.isValid())
        return {};
    const QLocale locale;
    QString format = locale.dateFormat(QLocale::ShortFormat);
    // A year of two digits could be any century's.
    if (!format.contains(QLatin1StringView("yyyy")))
        format.replace(QLatin1StringView("yy"), QLatin1StringView("yyyy"));
    return locale.toString(date, format);
}

QString captionText(const CaptionSettings &caption, const QString &name, const QDate &taken)
{
    switch (caption.content) {
    case CaptionContent::None:
        return {};
    case CaptionContent::FileName:
        return name;
    case CaptionContent::DateTaken:
        return captionDate(taken);
    case CaptionContent::NameAndDate: {
        const QString date = captionDate(taken);
        if (date.isEmpty() || name.isEmpty())
            return name + date;
        return name + QStringLiteral(", ") + date;
    }
    case CaptionContent::Text:
        return caption.text.trimmed();
    }
    return {};
}

double captionInset(double fontSize)
{
    return std::max(mmToPt(2.5), fontSize * 0.6);
}

void addPictureText(Layout &layout, const std::vector<GridImage> &images,
                    const TextSettings &text)
{
    if (!text.isOn())
        return;
    for (Sheet &sheet : layout.sheets) {
        for (const Placement &placement : sheet.placements) {
            const GridImage *image =
                placement.image >= 0 && placement.image < static_cast<int>(images.size())
                    ? &images[static_cast<size_t>(placement.image)]
                    : nullptr;
            const int turns = normalizedTurns(placement.quarterTurns
                                              - (image ? image->adjust.quarterTurns : 0));
            if (text.watermark.isOn()) {
                if (auto watermark = watermarkOn(text.watermark, placement.trim, turns))
                    sheet.texts.push_back(*watermark);
            }
            if (!text.caption.isOn() || sheet.back || !image)
                continue;
            const QString words = captionText(text.caption, image->name, image->taken);
            if (words.isEmpty())
                continue;
            if (auto caption = captionOn(text.caption, words, placement.trim, turns))
                sheet.texts.push_back(*caption);
        }
    }
}

} // namespace pk::core
