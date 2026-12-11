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
    QString text = ModePanel::tr("Image %1 × %2 px, %3 dpi")
                       .arg(std::lround(pixels.width()))
                       .arg(std::lround(pixels.height()))
                       .arg(dpi, 0, 'f', 0);
    if (dpi < kLowResolutionDpi)
        text += ModePanel::tr("\nLow resolution: the print will look soft.");
    return text;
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
