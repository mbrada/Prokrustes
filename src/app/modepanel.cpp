// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/modepanel.h"

#include "core/ink.h"
#include "core/resolution.h"

#include <QComboBox>
#include <QStringList>
#include <QVariant>

#include <cmath>

namespace pk::app {
namespace {

// A summary names at most this many soft images, or images with too much ink.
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
    preset.fields = fields;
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
    return core::presetLayout(preset(input), layoutImages(input), input.folder, input.data);
}

void ModePanel::adopt(const LayoutResult &)
{
}

void ModePanel::adoptInput(const LayoutInput &)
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
    return core::markSupport(mode());
}

QString ModePanel::captionDatesNote(const LayoutInput &input, const core::Layout &layout) const
{
    const std::vector<int> undated =
        core::undatedImages(layout, layoutImages(input), mode(), input.text);
    if (undated.empty())
        return {};
    if (undated.size() == 1)
        return tr("\n1 photo has no date taken in its file, so its caption leaves the date out.");
    return tr("\n%1 photos have no date taken in their files, so their captions leave the date "
              "out.")
        .arg(undated.size());
}

QString ModePanel::marksSummary(const LayoutInput &input, const core::Layout &layout) const
{
    QString text;
    for (const QString &note :
         core::missingMarksNotes(core::missingMarks(layout, input.marks, mode()), mode())) {
        text += u'\n' + note;
    }
    return text;
}

QString ModePanel::fieldsSummary(const LayoutInput &input, const core::Layout &layout) const
{
    QString text;
    if (!input.dataError.isEmpty())
        text += tr("\nThe data file cannot be read: %1").arg(input.dataError);
    if (!input.missingColumns.isEmpty()) {
        QStringList names;
        for (const QString &column : input.missingColumns)
            names << tr("“%1”").arg(column);
        text += input.missingColumns.size() == 1
                    ? tr("\nThe data file has no column %1, which the fields name.")
                          .arg(names.constFirst())
                    : tr("\nThe data file has no columns %1, which the fields name.")
                          .arg(names.join(QStringLiteral(", ")));
    }
    if (input.missingPictures == 1)
        text += tr("\n1 picture the data file names cannot be read; its row shows the image "
                   "instead.");
    else if (input.missingPictures > 1)
        text += tr("\n%1 pictures the data file names cannot be read; their rows show the "
                   "image instead.")
                    .arg(input.missingPictures);
    for (const QString &family : input.missingFonts) {
        text += tr("\nThe font “%1” is not on this computer: its fields print in a default "
                   "font.")
                    .arg(family);
    }
    if (core::usesNumber(input.fields) && layout.isValid()) {
        int pieces = 0;
        for (const core::Sheet &sheet : layout.sheets)
            pieces += sheet.back ? 0 : static_cast<int>(sheet.placements.size());
        const core::Numbering &numbering = input.fields.numbering;
        if (pieces == 1)
            text += tr("\nNumbered %1.").arg(core::pieceNumber(numbering, input.data.firstPiece));
        else if (pieces > 1)
            text += tr("\nNumbered %1 to %2.")
                        .arg(core::pieceNumber(numbering, input.data.firstPiece),
                             core::pieceNumber(numbering, input.data.firstPiece + pieces - 1));
    }
    return text;
}

QString imageSummary(const LayoutInput &input, double dpi)
{
    if (input.imageVector && input.imageKeepsVectors)
        return ModePanel::tr("Vector drawing, sharp at any size");
    QString text;
    if (input.imageVector) {
        // Rendered for the print resolution, or below it where a poster is too large.
        text = ModePanel::tr("Vector drawing, printed at %1 dpi")
                   .arg(dpi > 0.0 ? dpi : double(input.printDpi), 0, 'f', 0);
    } else {
        const QSizeF pixels = input.adjustedPixels();
        // Printing loads a larger image only as large as the print resolution needs.
        const bool reduced = std::lround(dpi) > input.printDpi;
        text = (reduced ? ModePanel::tr("Image %1 × %2 px, %3 dpi, printed at %4 dpi")
                        : ModePanel::tr("Image %1 × %2 px, %3 dpi"))
                   .arg(std::lround(pixels.width()))
                   .arg(std::lround(pixels.height()))
                   .arg(dpi, 0, 'f', 0);
        if (reduced)
            text = text.arg(input.printDpi);
    }
    if (core::isSoft(dpi, input.softLimit()))
        text += ModePanel::tr("\nLow resolution, below %1 dpi: the print will look soft.")
                    .arg(input.softLimit());
    return text;
}

std::vector<double> listResolutions(const LayoutInput &input, const core::Layout &layout,
                                    bool allImages)
{
    std::vector<double> resolutions(input.images.size(), 0.0);
    if (allImages) {
        resolutions = core::imageResolutions(layout, gridImages(input), input.printDpi);
    } else if (input.current >= 0 && static_cast<size_t>(input.current) < resolutions.size()) {
        resolutions[static_cast<size_t>(input.current)] = currentImageDpi(input, layout);
    }
    return resolutions;
}

double currentImageDpi(const LayoutInput &input, const core::Layout &layout)
{
    return core::imageResolutions(layout, {currentGridImage(input)}, input.printDpi).front();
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

QString inkNote(const QStringList &names, const std::vector<double> &coverages, int limit,
                bool reduced)
{
    const std::vector<int> over = core::overInkLimit(coverages, limit);
    if (over.empty())
        return {};
    QStringList named;
    for (int index : over) {
        if (named.size() == kNamedSoftImages)
            break;
        named << ModePanel::tr("%1 (%2 %)")
                     .arg(names.value(index))
                     .arg(std::lround(coverages[static_cast<size_t>(index)]));
    }
    QString list = named.join(QStringLiteral(", "));
    const auto count = static_cast<int>(over.size());
    if (count > kNamedSoftImages)
        list = ModePanel::tr("%1, … (%2 in all)").arg(list).arg(count);
    if (reduced)
        return ModePanel::tr("\nInk reduced to the limit of %1 %: %2").arg(limit).arg(list);
    return ModePanel::tr("\nMore ink than the limit of %1 %, which may smear or set off in "
                         "print: %2")
        .arg(limit)
        .arg(list);
}

QString vectorInkNote(const QStringList &names)
{
    if (names.isEmpty())
        return {};
    QString list = names.mid(0, kNamedSoftImages).join(QStringLiteral(", "));
    if (names.size() > kNamedSoftImages)
        list = ModePanel::tr("%1, … (%2 in all)").arg(list).arg(names.size());
    return ModePanel::tr("\nInk not checked in these, which stay vectors: %1").arg(list);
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
        images.push_back({QSizeF(image.pixels), image.adjust, QString(), image.name, image.taken,
                          image.vector, image.keepsVectors});
    }
    return images;
}

core::GridImage currentGridImage(const LayoutInput &input)
{
    core::GridImage image{QSizeF(input.imagePixels), input.adjust, {}, {}, {},
                          input.imageVector, input.imageKeepsVectors};
    if (input.current >= 0 && input.current < static_cast<int>(input.images.size())) {
        const InputImage &current = input.images[static_cast<size_t>(input.current)];
        image.name = current.name;
        image.taken = current.taken;
    }
    return image;
}

double typicalAspectRatio(const LayoutInput &input)
{
    return core::typicalAspectRatio(gridImages(input));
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
