// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "core/fields.h"
#include "core/grid.h"
#include "core/paper.h"
#include "core/layout.h"
#include "core/preset.h"
#include "core/sheet.h"
#include "core/text.h"
#include "core/units.h"

#include <QDate>
#include <QMarginsF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QWidget>

#include <optional>
#include <vector>

class QComboBox;
class QVariant;

namespace pk::app {

// An image of the list as layouts see it.
struct InputImage
{
    QSize pixels; // as stored, after the EXIF orientation; invalid until read or if unreadable
    core::ImageAdjust adjust;
    QString name; // the file's name, for captions
    bool loading = false;
    bool vector = false; // a drawing
    // A drawing that the PDF keeps as vectors (render::keepsVectors()), sharp at any size;
    // other drawings are rendered at the print resolution.
    bool keepsVectors = false;
    QDate taken; // the day the photo was taken, from its EXIF data; invalid if unknown
};

// What every mode lays out from: the sheet settings all modes share, and the images.
struct LayoutInput
{
    QSizeF paperSize;
    QMarginsF margins;
    double bleed = 0.0;
    core::OrientationMode orientation = core::OrientationMode::Auto;
    QSize imagePixels; // the current image, as stored, after the EXIF orientation
    bool imageVector = false; // the current image is a drawing
    bool imageKeepsVectors = false; // and the PDF keeps it as vectors (InputImage::keepsVectors)
    core::ImageAdjust adjust; // of the current image
    std::vector<InputImage> images; // every image of the list, in order
    int current = -1;               // the current image's index in `images`
    QString folder; // the name of the folder the first image is in
    core::MarkOptions marks;
    core::TextSettings text; // on the pictures, as far as the mode prints it (core::modeText())
    // Text fields on the pieces, as far as the mode prints them (core::modeFields()), and the
    // rows of the data file for a mode that makes pieces of them.
    core::FieldSettings fields;
    core::PieceData data;
    QString dataError;          // why the data file cannot be read; empty when it can
    QStringList missingColumns; // columns the fields name that the data file lacks
    int missingPictures = 0;    // pictures the data file names that cannot be read
    QStringList missingFonts;   // fonts of the fields this computer does not have
    int printDpi = core::kDefaultPrintDpi; // images are reduced to this when printed
    int minimumDpi = core::kDefaultMinimumDpi; // images below it are named as soft
    core::ColourSettings colour;             // of PDFs
    core::LengthUnit unit = core::LengthUnit::Millimeter; // for the summary

    QSizeF adjustedPixels() const;
    double aspectRatio() const;
    // The resolution below which an image prints soft: core::softResolutionLimit().
    int softLimit() const;
    // The sheet settings as a preset, for a panel to add its own.
    core::LayoutPreset sheetPreset() const;
};

// Which of the mark settings all modes share a mode can use.
using MarkSupport = core::MarkSupport;

// A setting of a panel by its name in the settings, and the text of its label.
struct SettingName
{
    QString key;
    QString name;
};

struct LayoutResult
{
    core::Layout layout;
    QString summary;  // plain text shown below the settings
    QSizeF printSize; // the printed picture: the whole poster, the photo frame
    std::vector<int> backImages; // images of the list that print on backs, by index
    bool fromRows = false; // one piece for each row of the data file
};

// The settings of one layout mode (poster, photo, …) on its tab of the window.
class ModePanel : public QWidget
{
    Q_OBJECT

public:
    using QWidget::QWidget;

    virtual core::LayoutMode mode() const = 0;
    // Stable, for settings and file names: the mode's key, "poster" (core::modeKey()).
    QString key() const;
    virtual QString title() const = 0; // tab text
    virtual QString autoOrientationText() const = 0;

    // The layout and summary for the input. No side effects, so printing can plan
    // again for the paper in the printer.
    virtual LayoutResult compute(const LayoutInput &input) const = 0;

    // Sets the panel's mode and its settings in `preset`; the shared ones stay.
    virtual void writePreset(core::LayoutPreset &preset) const = 0;

    // Shows the preset's settings for the panel's mode; the window shows the shared ones.
    // Settings the panel cannot show are left out.
    virtual void readPreset(const core::LayoutPreset &preset) = 0;

    // The input's sheet settings with the panel's own: what the panel plans from.
    core::LayoutPreset preset(const LayoutInput &input) const;

    // The images the panel lays out: every image of the list, or the current one alone
    // (usesAllImages()).
    std::vector<core::GridImage> layoutImages(const LayoutInput &input) const;

    // The layout of the input: core::presetLayout() of the panel's preset and images, as
    // the command line and batches lay out the same settings.
    core::Layout layout(const LayoutInput &input) const;

    // The window now shows `result`; keep the controls in step with it.
    virtual void adopt(const LayoutResult &result);

    // The window's settings are now those of `input`, with or without images to lay out;
    // keep controls that show something of them in step, such as the label sheet a grid
    // lays out.
    virtual void adoptInput(const LayoutInput &input);

    // The shape (width / height) the layout cuts the picture to, for the crop editor;
    // 0 when the whole picture prints whatever its shape.
    virtual double frameAspect(const LayoutInput &input) const;

    // True when the layout places every image of the list, Placement::image being its
    // index there; false when it prints the current image alone, as image 0
    // (core::usesAllImages()).
    bool usesAllImages() const;

    // core::markSupport() of the panel's mode.
    MarkSupport markSupport() const;

    // A line naming the photos of `layout` whose captions ask for the day they were taken
    // but whose files do not say (core::undatedImages()); empty when none does.
    QString captionDatesNote(const LayoutInput &input, const core::Layout &layout) const;

    // A note when the margins left out marks that were asked for (core::missingMarks());
    // empty otherwise.
    QString marksSummary(const LayoutInput &input, const core::Layout &layout) const;

    // Lines about the fields and the data file of `layout`: the numbers its pieces get, a
    // data file that cannot be read, columns it lacks, pictures it names that cannot be
    // read and fonts this computer lacks; empty when there is nothing to say.
    QString fieldsSummary(const LayoutInput &input, const core::Layout &layout) const;

    // The panel's settings by name, as the window keeps them between runs.
    virtual QVariantMap settings() const = 0;
    // Shows the settings; values that are missing or no longer valid leave their control
    // as it is.
    virtual void setSettings(const QVariantMap &settings) = 0;
    // settings() with what belongs to one job alone and is not kept between runs, such as
    // a title: what the undo history keeps.
    virtual QVariantMap jobSettings() const;
    virtual void setJobSettings(const QVariantMap &settings);
    // The panel's settings in the order of its controls, each with its label's text: the
    // undo history names a change after the first setting it changed. A setting that can
    // follow the others comes after them.
    virtual std::vector<SettingName> settingNames() const = 0;

signals:
    void changed();
};

// Equal to a hundredth of a point, which unit conversions leave.
bool sameSize(QSizeF a, QSizeF b);

// "Image 1600 × 1200 px, 150 dpi", with "printed at 300 dpi" when that is more than the
// print resolution, and a warning when it prints soft. For a drawing, that it is one, and
// that it is sharp at any size where the PDF keeps it as vectors, otherwise the resolution
// it is rendered at.
QString imageSummary(const LayoutInput &input, double dpi);

// The resolution each image of the list prints at in `layout`, by its index in
// input.images: every image for a layout of them all (`allImages`), otherwise only the
// current one, which such a layout calls image 0. 0 for an image the layout leaves out,
// and for drawings the PDF keeps as vectors, which never print soft.
std::vector<double> listResolutions(const LayoutInput &input, const core::Layout &layout,
                                    bool allImages);

// The lowest resolution the current image prints at in a layout of it alone; 0 when the
// layout leaves it out or it is a drawing the PDF keeps as vectors.
double currentImageDpi(const LayoutInput &input, const core::Layout &layout);

// A line naming the images of a layout of them all that print soft, below the input's
// soft limit; empty when none does.
QString softImagesNote(const LayoutInput &input, const core::Layout &layout);

// A line naming the pictures whose ink, coverages[i] for names[i] (core::imageCoverages()),
// is over `limit`, as brought within it when `reduced`; empty when none is.
QString inkNote(const QStringList &names, const std::vector<double> &coverages, int limit,
                bool reduced);

// A line naming the pictures of `names` that a CMYK PDF keeps as vectors
// (render::keepsVectors()), whose ink cannot be measured; empty when there are none.
QString vectorInkNote(const QStringList &names);

// Lines about images of the list that are still being read or cannot be read.
QString unreadImagesNote(const LayoutInput &input);

// The images of the input for a grid; without a size until read.
std::vector<core::GridImage> gridImages(const LayoutInput &input);

// The current image for a layout of it alone, which calls it image 0.
core::GridImage currentGridImage(const LayoutInput &input);


// The shape of the first image that has one, for choosing an orientation.
double typicalAspectRatio(const LayoutInput &input);


// The name of a position on a sheet or a photo to show, translated: "Top left", "Centre".
QString alignmentName(Qt::Alignment alignment);

// The text of a label, menu entry or button without its mnemonic, colon or ellipsis:
// "Rotate &Left" gives "Rotate Left", "Overlap:" gives "Overlap".
QString labelText(const QString &label);

// Selects the combo box entry whose data reads as `data`, as settings give it back;
// unknown values leave the box as it is.
void restoreComboData(QComboBox *box, const QVariant &data);

// The key of the size in `keys` (as parsePaperSize() reads them) that equals `size`, turned
// too when `eitherWay`; empty when there is none.
template <typename Sizes>
QString sizeKey(const Sizes &keys, QSizeF size, bool eitherWay)
{
    for (const auto &entry : keys) {
        const std::optional<QSizeF> candidate = core::parsePaperSize(QString::fromLatin1(entry.key));
        if (candidate && (sameSize(*candidate, size)
                          || (eitherWay && sameSize(candidate->transposed(), size)))) {
            return QString::fromLatin1(entry.key);
        }
    }
    return {};
}

} // namespace pk::app
