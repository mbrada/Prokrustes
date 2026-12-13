// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/grid.h"
#include "core/layout.h"

#include <QDate>
#include <QString>
#include <Qt>

#include <vector>

namespace pk::core {

// What the caption on each photo says.
enum class CaptionContent {
    None,
    FileName,    // "IMG_0042.jpg"
    DateTaken,   // the day the photo was taken; a photo without one gets no caption
    NameAndDate, // "IMG_0042.jpg, 12/12/2026", or the name alone without a date
    Text,        // CaptionSettings::text, the same on every photo
};

// Caption and watermark sizes, in points.
inline constexpr double kDefaultCaptionSize = 9.0;
inline constexpr double kMinCaptionSize = 4.0;
inline constexpr double kMaxCaptionSize = 72.0;

// A line of text on every photo, such as its name, the day it was taken or a copyright.
struct CaptionSettings
{
    CaptionContent content = CaptionContent::None;
    QString text; // for CaptionContent::Text
    // Where on the photo as it stands upright: at its top or bottom, and on its left, in
    // the middle or on its right.
    Qt::Alignment alignment = Qt::AlignBottom | Qt::AlignRight;
    double fontSize = kDefaultCaptionSize; // kMinCaptionSize to kMaxCaptionSize
    TextInk ink = TextInk::White;

    bool isOn() const;
    bool operator==(const CaptionSettings &) const = default;
};

// Watermark opacity, in percent.
inline constexpr int kDefaultWatermarkOpacity = 30;
inline constexpr int kMinWatermarkOpacity = 5;
inline constexpr int kMaxWatermarkOpacity = 100;

// Large text across every photo, corner to corner, so that a proof cannot pass for the
// print.
struct WatermarkSettings
{
    QString text; // none when blank
    TextInk ink = TextInk::White; // TextInk::BlackOnPaper prints as black
    int opacity = kDefaultWatermarkOpacity; // percent, kMinWatermarkOpacity to 100

    bool isOn() const;
    bool operator==(const WatermarkSettings &) const = default;
};

// Text printed over the photos.
struct TextSettings
{
    CaptionSettings caption;
    WatermarkSettings watermark;

    bool isOn() const { return caption.isOn() || watermark.isOn(); }
    bool operator==(const TextSettings &) const = default;
};

// The point `p` of a picture standing upright, its top-left corner at the origin, on the
// sheet, where the picture lies in `trim` turned `turns` quarters clockwise.
QPointF uprightToSheet(QPointF p, const QRectF &trim, int turns);

// The day as captions print it: the default locale's short date with the year in full.
QString captionDate(const QDate &date);

// What the caption of a photo named `name`, taken on `taken` (invalid when unknown), says;
// empty when it has nothing to say.
QString captionText(const CaptionSettings &caption, const QString &name, const QDate &taken);

// How far a caption keeps from the edges of its photo, so that cutting leaves it whole.
double captionInset(double fontSize);

// Adds the caption and the watermark of `text` to every picture of the layout, upright
// on it as it lies in its trim: a picture turned to fit its cell (Placement::quarterTurns
// beyond the turns of its image's adjustment) gets them turned with it. A caption lies
// along the top or bottom edge of the picture, inside it by captionInset(); the watermark
// runs from the bottom-left corner to the top-right one, a fifth of the picture's shorter
// side high, and as large as the picture holds. Backs get the watermark but no caption,
// as they show the other side of a photo. Placement::image is an index into `images`;
// placements of an image that is not there get no caption.
void addPictureText(Layout &layout, const std::vector<GridImage> &images,
                    const TextSettings &text);

} // namespace pk::core
