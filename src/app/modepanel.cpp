// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/modepanel.h"

#include "core/resolution.h"

#include <QComboBox>
#include <QStringList>
#include <QVariant>

#include <cmath>
#include <set>

namespace pk::app {
namespace {

// A summary names at most this many soft images.
constexpr int kNamedSoftImages = 3;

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

int LayoutInput::softLimit() const
{
    return core::softResolutionLimit(minimumDpi, printDpi);
}

core::LayoutPreset LayoutInput::sheetPreset() const
{
    core::LayoutPreset preset;
    preset.paperSize = paperSize;
    preset.margins = margins;
    preset.orientation = orientation;
    preset.bleed = bleed;
    preset.marks = marks;
    preset.text = text;
    preset.printDpi = printDpi;
    preset.minimumDpi = minimumDpi;
    preset.colour = colour;
    return preset;
}

core::LayoutPreset ModePanel::preset(const LayoutInput &input) const
{
    core::LayoutPreset preset = input.sheetPreset();
    writePreset(preset);
    return preset;
}

std::vector<core::GridImage> ModePanel::layoutImages(const LayoutInput &input) const
{
    if (usesAllImages())
        return gridImages(input);
    return {currentGridImage(input)};
}

core::Layout ModePanel::layout(const LayoutInput &input) const
{
    return core::presetLayout(preset(input), layoutImages(input), input.folder);
}

void ModePanel::adopt(const LayoutResult &)
{
}

QVariantMap ModePanel::jobSettings() const
{
    return settings();
}

void ModePanel::setJobSettings(const QVariantMap &settings)
{
    setSettings(settings);
}

double ModePanel::frameAspect(const LayoutInput &) const
{
    return 0.0;
}

QString ModePanel::key() const
{
    return core::modeKey(mode());
}

bool ModePanel::usesAllImages() const
{
    return core::usesAllImages(mode());
}

MarkSupport ModePanel::markSupport() const
{
    return {};
}

QString imageSummary(const LayoutInput &input, double dpi)
{
    if (input.imageVector)
        return ModePanel::tr("Vector drawing, printed at %1 dpi").arg(input.printDpi);
    const QSizeF pixels = input.adjustedPixels();
    // Printing loads a larger image only as large as the print resolution needs.
    const bool reduced = std::lround(dpi) > input.printDpi;
    const QString text = (reduced ? ModePanel::tr("Image %1 × %2 px, %3 dpi, printed at %4 dpi")
                                  : ModePanel::tr("Image %1 × %2 px, %3 dpi"))
                             .arg(std::lround(pixels.width()))
                             .arg(std::lround(pixels.height()))
                             .arg(dpi, 0, 'f', 0);
    QString note;
    if (core::isSoft(dpi, input.softLimit()))
        note = ModePanel::tr("\nLow resolution, below %1 dpi: the print will look soft.")
                   .arg(input.softLimit());
    return (reduced ? text.arg(input.printDpi) : text) + note;
}

std::vector<double> listResolutions(const LayoutInput &input, const core::Layout &layout,
                                    bool allImages)
{
    std::vector<double> resolutions(input.images.size(), 0.0);
    if (allImages) {
        resolutions = core::imageResolutions(layout, gridImages(input));
    } else if (input.current >= 0 && static_cast<size_t>(input.current) < resolutions.size()) {
        resolutions[static_cast<size_t>(input.current)] = currentImageDpi(input, layout);
    }
    return resolutions;
}

double currentImageDpi(const LayoutInput &input, const core::Layout &layout)
{
    return core::imageResolutions(layout, {currentGridImage(input)}).front();
}

QString softImagesNote(const LayoutInput &input, const core::Layout &layout)
{
    const std::vector<int> soft =
        core::softImages(listResolutions(input, layout, true), input.softLimit());
    if (soft.empty())
        return {};
    QStringList names;
    for (int index : soft) {
        if (names.size() == kNamedSoftImages)
            break;
        names << input.images[static_cast<size_t>(index)].name;
    }
    QString list = names.join(QStringLiteral(", "));
    if (soft.size() > static_cast<size_t>(kNamedSoftImages))
        list = ModePanel::tr("%1, … (%2 in all)").arg(list).arg(soft.size());
    return ModePanel::tr("\nLow resolution, below %1 dpi, so these will look soft: %2")
        .arg(input.softLimit())
        .arg(list);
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
    for (const InputImage &image : input.images) {
        images.push_back(
            {QSizeF(image.pixels), image.adjust, QString(), image.name, image.taken, image.vector});
    }
    return images;
}

core::GridImage currentGridImage(const LayoutInput &input)
{
    core::GridImage image{QSizeF(input.imagePixels), input.adjust, {}, {}, {}, input.imageVector};
    if (input.current >= 0 && input.current < static_cast<int>(input.images.size())) {
        const InputImage &current = input.images[static_cast<size_t>(input.current)];
        image.name = current.name;
        image.taken = current.taken;
    }
    return image;
}

QString captionDatesNote(const LayoutInput &input, const core::Layout &layout, bool allImages)
{
    const core::CaptionContent content = input.text.caption.content;
    if (content != core::CaptionContent::DateTaken && content != core::CaptionContent::NameAndDate)
        return {};
    std::set<int> undated;
    for (const core::Sheet &sheet : layout.sheets) {
        if (sheet.back)
            continue;
        for (const core::Placement &placement : sheet.placements) {
            const int index = allImages ? placement.image : input.current;
            if (index >= 0 && index < static_cast<int>(input.images.size())
                && !input.images[static_cast<size_t>(index)].taken.isValid()) {
                undated.insert(index);
            }
        }
    }
    if (undated.empty())
        return {};
    if (undated.size() == 1)
        return ModePanel::tr("\n1 photo has no date taken in its file, so its caption leaves "
                             "the date out.");
    return ModePanel::tr("\n%1 photos have no date taken in their files, so their captions "
                         "leave the date out.")
        .arg(undated.size());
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

QString alignmentName(Qt::Alignment alignment)
{
    const Qt::Alignment vertical = alignment & Qt::AlignVertical_Mask;
    const Qt::Alignment horizontal = alignment & Qt::AlignHorizontal_Mask;
    if (vertical == Qt::AlignTop) {
        return horizontal == Qt::AlignLeft    ? ModePanel::tr("Top left")
               : horizontal == Qt::AlignRight ? ModePanel::tr("Top right")
                                              : ModePanel::tr("Top centre");
    }
    if (vertical == Qt::AlignBottom) {
        return horizontal == Qt::AlignLeft    ? ModePanel::tr("Bottom left")
               : horizontal == Qt::AlignRight ? ModePanel::tr("Bottom right")
                                              : ModePanel::tr("Bottom centre");
    }
    return horizontal == Qt::AlignLeft    ? ModePanel::tr("Middle left")
           : horizontal == Qt::AlignRight ? ModePanel::tr("Middle right")
                                          : ModePanel::tr("Centre");
}

QString labelText(const QString &label)
{
    QString text;
    text.reserve(label.size());
    for (qsizetype i = 0; i < label.size(); ++i) {
        if (label[i] == u'&' && i + 1 < label.size())
            ++i; // "&&" stands for "&"
        text += label[i];
    }
    text = text.trimmed();
    for (const QString &end : {QStringLiteral("…"), QStringLiteral("..."), QStringLiteral(":")}) {
        if (text.endsWith(end))
            text = text.chopped(end.size()).trimmed();
    }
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

} // namespace pk::app
