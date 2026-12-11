// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/modepanel.h"

#include <QComboBox>
#include <QVariant>

#include <cmath>

namespace bb::app {
namespace {

constexpr double kLowResolutionDpi = 100.0;

} // namespace

QSizeF LayoutInput::adjustedPixels() const
{
    return core::adjustedSize(QSizeF(imagePixels), adjust);
}

double LayoutInput::aspectRatio() const
{
    const QSizeF pixels = adjustedPixels();
    return pixels.height() > 0.0 ? pixels.width() / pixels.height() : 0.0;
}

core::LayoutPreset LayoutInput::sheetPreset() const
{
    core::LayoutPreset preset;
    preset.paperSize = paperSize;
    preset.margins = margins;
    preset.orientation = orientation;
    preset.bleed = bleed;
    preset.marks = marks;
    preset.printDpi = printDpi;
    preset.colour = colour;
    return preset;
}

core::LayoutPreset ModePanel::preset(const LayoutInput &input) const
{
    core::LayoutPreset preset = input.sheetPreset();
    writePreset(preset);
    return preset;
}

void ModePanel::adopt(const LayoutResult &)
{
}

double ModePanel::frameAspect(const LayoutInput &) const
{
    return 0.0;
}

bool ModePanel::usesAllImages() const
{
    return false;
}

MarkSupport ModePanel::markSupport() const
{
    return {};
}

QString imageSummary(const LayoutInput &input, double dpi)
{
    const QSizeF pixels = input.adjustedPixels();
    // Printing loads a larger image only as large as the print resolution needs.
    const bool reduced = std::lround(dpi) > input.printDpi;
    const QString text = (reduced ? ModePanel::tr("Image %1 × %2 px, %3 dpi, printed at %4 dpi")
                                  : ModePanel::tr("Image %1 × %2 px, %3 dpi"))
                             .arg(std::lround(pixels.width()))
                             .arg(std::lround(pixels.height()))
                             .arg(dpi, 0, 'f', 0);
    return (reduced ? text.arg(input.printDpi) : text) + lowResolutionNote(dpi);
}

QString lowResolutionNote(double dpi)
{
    return dpi < kLowResolutionDpi ? ModePanel::tr("\nLow resolution: the print will look soft.")
                                   : QString();
}

QString unreadImagesNote(const LayoutInput &input)
{
    int loading = 0;
    int unreadable = 0;
    for (const InputImage &image : input.images) {
        if (image.loading)
            ++loading;
        else if (image.pixels.isEmpty())
            ++unreadable;
    }
    QString text;
    if (loading > 0)
        text += ModePanel::tr("\nStill reading %1 of the images.").arg(loading);
    if (unreadable == 1)
        text += ModePanel::tr("\n1 file cannot be read; its place stays empty.");
    else if (unreadable > 1)
        text += ModePanel::tr("\n%1 files cannot be read; their places stay empty.")
                    .arg(unreadable);
    return text;
}

std::vector<core::GridImage> gridImages(const LayoutInput &input)
{
    std::vector<core::GridImage> images;
    images.reserve(input.images.size());
    for (const InputImage &image : input.images)
        images.push_back({QSizeF(image.pixels), image.adjust, QString()});
    return images;
}

double typicalAspectRatio(const LayoutInput &input)
{
    return core::typicalAspectRatio(gridImages(input));
}

QString marksSummary(const LayoutInput &input, const core::Layout &layout)
{
    constexpr size_t kAllCropMarks = 8;
    constexpr size_t kAllRegistrationMarks = 4;
    bool cropMissing = false;
    bool registrationMissing = false;
    for (const core::Sheet &sheet : layout.sheets) {
        cropMissing |= input.marks.cropMarks && sheet.cropMarks.size() < kAllCropMarks;
        registrationMissing |= input.marks.registrationMarks
                               && sheet.registrationMarks.size() < kAllRegistrationMarks;
    }
    QString text;
    if (cropMissing)
        text += ModePanel::tr("\nSome crop marks are left out: the margins are too narrow.");
    if (registrationMissing)
        text += ModePanel::tr("\nSome registration marks are left out: the margins are too "
                              "narrow.");
    return text;
}

bool sameSize(QSizeF a, QSizeF b)
{
    constexpr double kTolerance = 0.01;
    return std::abs(a.width() - b.width()) < kTolerance
           && std::abs(a.height() - b.height()) < kTolerance;
}

void restoreComboData(QComboBox *box, const QVariant &data)
{
    if (!data.isValid())
        return;
    // Settings files give numbers back as text, so compare as text.
    const QString wanted = data.toString();
    for (int i = 0; i < box->count(); ++i) {
        if (box->itemData(i).toString() == wanted) {
            box->setCurrentIndex(i);
            return;
        }
    }
}

} // namespace bb::app
