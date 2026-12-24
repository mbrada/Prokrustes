// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QMarginsF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <Qt>

#include <array>
#include <optional>

namespace pk::core {

// How light and how colourful the picture is: brightness, contrast, gamma and saturation,
// applied to its pixels when it is loaded, before any conversion to CMYK. The default
// changes nothing.
struct ImageTones
{
    int brightness = 0; // -kMaxToneChange (darker) to kMaxToneChange (lighter)
    int contrast = 0;   // -kMaxToneChange (flatter) to kMaxToneChange (stronger)
    double gamma = 1.0; // kMinGamma to kMaxGamma: above 1 lightens the middle tones
    int saturation = 0; // -kMaxToneChange (grey) to kMaxToneChange (twice as colourful)

    bool isNeutral() const { return *this == ImageTones{}; }
    // Whether the levels of each channel change (toneLevel()); the saturation mixes them.
    bool changesLevels() const { return brightness != 0 || contrast != 0 || gamma != 1.0; }
    bool operator==(const ImageTones &) const = default;
};

inline constexpr int kMaxToneChange = 100;
inline constexpr double kMinGamma = 0.2;
inline constexpr double kMaxGamma = 5.0;

// The level (0 black to 1 white) that `level` of one colour channel becomes: first the
// brightness moves it towards black or white, then the contrast spreads the levels from
// the middle grey or draws them in, then the gamma bends the middle tones.
double toneLevel(double level, const ImageTones &tones);

// Red, green and blue as rows of what each of them becomes, mixed from all three: the
// saturation draws a colour towards its grey (Rec. 709 weights) or pushes it away from it,
// each row adding up to 1, so that greys stay. -kMaxToneChange makes every colour its grey,
// 0 changes nothing and kMaxToneChange doubles the distance from the grey. It applies after
// toneLevel(); what falls outside 0 to 1 is clipped.
using ColourMix = std::array<std::array<double, 3>, 3>;
ColourMix saturationMix(int saturation);

// Straightening turns a picture by at most this many degrees either way; turns of 90
// degrees do the rest.
inline constexpr double kMaxStraighten = 45.0;

// Which ways a picture is mirrored; both together turn it upside down.
struct Mirror
{
    bool horizontal = false; // left and right swap places
    bool vertical = false;   // top and bottom swap places

    bool isNone() const { return *this == Mirror{}; }
    // Whether the picture shows its mirror image, so that clockwise in the picture as stored
    // is anticlockwise as shown.
    bool reverses() const { return horizontal != vertical; }
    bool operator==(const Mirror &) const = default;
};

// The names job files and the command line use: "horizontal", "vertical" and "both"; empty
// for none.
QString mirrorKey(const Mirror &mirror);
std::optional<Mirror> mirrorFromKey(QStringView key);
QStringList mirrorKeys();

// Changes to a source image that never touch the file. They apply after the EXIF
// orientation: first the straightening, then the mirroring, then the turns, then the crop.
struct ImageAdjust
{
    int quarterTurns = 0;            // clockwise, 0 to 3
    QRectF crop{0.0, 0.0, 1.0, 1.0}; // kept part of the turned image, in 0..1
    // Clockwise degrees, -kMaxStraighten to kMaxStraighten, that straighten the picture:
    // turned about its centre and cut to the largest rectangle of its shape inside, so
    // that no corner is left empty. A mirrored picture shows it turned the other way.
    double straighten = 0.0;
    ImageTones tones{};
    Mirror mirror{};

    bool operator==(const ImageAdjust &) const = default;
};

// Any number of clockwise quarter turns as 0 to 3; negative counts turn anticlockwise.
int normalizedTurns(int turns);

// A size after quarter turns: width and height swap on odd counts.
QSizeF turnedSize(QSizeF size, int quarterTurns);

// The share of its width and height an image of the shape of `size` keeps when
// straightened by `degrees`: the largest rectangle of that shape inside it turned, made a
// hair smaller so that smoothing never reaches past the picture's edge. 1 without a turn.
double straightenScale(QSizeF size, double degrees);

// The size of the image after straightening by `degrees`, in the unit of `size`.
QSizeF straightenedSize(QSizeF size, double degrees);

// The size of the image after the adjustment, in the unit of `size` (usually pixels).
QSizeF adjustedSize(QSizeF size, const ImageAdjust &adjust);

// The part of the straightened image (the stored image without straightening), before it is
// mirrored, that `share` (in 0..1 of the adjusted image) shows.
QRectF storedShare(const QRectF &share, const ImageAdjust &adjust);

// The whole rotation of the adjustment in clockwise degrees as shown, more than -180 and at
// most 180: its quarter turns and its straightening, which a mirrored picture shows turned
// the other way. The picture mirrored first and then turned by it looks the same.
double rotationDegrees(const ImageAdjust &adjust);

// The adjustment turned to `degrees` clockwise in all: the nearest quarter turns and the
// rest as straightening. The crop turns with the quarter turns, as with turned().
ImageAdjust rotatedTo(const ImageAdjust &adjust, double degrees);

// The adjustment with the image turned `turns` more quarters clockwise. The crop turns
// with it, so the same part of the picture stays selected.
ImageAdjust turned(const ImageAdjust &adjust, int turns);

// The adjustment with the image as it shows, turned and straightened, mirrored: left and
// right swap for Qt::Horizontal, top and bottom for Qt::Vertical. The crop goes with it, so
// the same part of the picture stays selected. Twice the same way changes nothing.
ImageAdjust mirrored(const ImageAdjust &adjust, Qt::Orientation direction);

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

} // namespace pk::core
