// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/booklet.h"
#include "core/contact.h"
#include "core/grid.h"
#include "core/layout.h"
#include "core/photo.h"
#include "core/poster.h"
#include "core/resolution.h"
#include "core/sheet.h"
#include "core/text.h"
#include "core/units.h"

#include <QJsonObject>
#include <QMarginsF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <Qt>

#include <optional>
#include <vector>

namespace pk::core {

enum class LayoutMode { Poster, Photo, Grid, Contact, Booklet };

// "poster", "photo", "grid", "contact", "booklet": the commands of the command line, the keys
// of the window's settings and of preset files.
QString modeKey(LayoutMode mode);
std::optional<LayoutMode> modeFromKey(QStringView key);
QStringList modeKeys();

// True for the modes that lay out all images together (grid, contact sheet, booklet);
// posters and photos lay out each image on its own sheets.
bool usesAllImages(LayoutMode mode);

// True for the modes whose pictures are prints in their own right, so that a soft one
// deserves a warning; false for contact sheets, whose small pictures are an overview.
bool checksResolution(LayoutMode mode);

// How colours outside a press's gamut are brought into it, when converting to CMYK.
enum class RenderingIntent { Perceptual, RelativeColorimetric, Saturation, AbsoluteColorimetric };

// "perceptual", "relative", "saturation" and "absolute": for preset files and the command
// line.
QString intentKey(RenderingIntent intent);
std::optional<RenderingIntent> intentFromKey(QStringView key);
QStringList intentKeys();
// The name to show, translated.
QString intentName(RenderingIntent intent);

// "none", "last" and "pairs", and "long-edge" and "short-edge": for preset files and the
// command line.
QString backImagesKey(BackImages images);
std::optional<BackImages> backImagesFromKey(QStringView key);
QStringList backImagesKeys(); // without "none"
QString duplexFlipKey(DuplexFlip flip);
std::optional<DuplexFlip> duplexFlipFromKey(QStringView key);
QStringList duplexFlipKeys();

// "saddle" and "signatures": a booklet's binding, for preset files and the command line.
QString bindingKey(Binding binding);
std::optional<Binding> bindingFromKey(QStringView key);
QStringList bindingKeys();

// "name", "date", "name-date" and "text" (and "none"), "white", "black" and
// "black-on-white", and "top-left", "top", …, "bottom-right": for preset files and the
// command line. The lists name what may be written, without "none".
QString captionContentKey(CaptionContent content);
std::optional<CaptionContent> captionContentFromKey(QStringView key);
QStringList captionContentKeys();
QString textInkKey(TextInk ink);
std::optional<TextInk> textInkFromKey(QStringView key);
QStringList textInkKeys();
QString alignmentKey(Qt::Alignment alignment);
std::optional<Qt::Alignment> alignmentFromKey(QStringView key);
QStringList alignmentKeys();

// "auto", "portrait" and "landscape": for preset files and the command line.
QString orientationKey(OrientationMode orientation);
std::optional<OrientationMode> orientationFromKey(QStringView key);
QStringList orientationKeys();

// Watermarks are white or black: "white" and "black", for preset files and the command
// line. watermarkInk() is the ink a watermark of `ink` prints in, black for black on white.
QString watermarkInkKey(TextInk ink);
std::optional<TextInk> watermarkInkFromKey(QStringView key);
QStringList watermarkInkKeys();
TextInk watermarkInk(TextInk ink);

// The copies of a grid: a whole number from 1 to kMaxCopies, or "fill" for kFillSheet, in
// any case. nullopt for anything else.
std::optional<int> copiesFromText(QStringView text);

// The ranges of the settings, the same in the window, on the command line and in preset
// files, which are refused beyond them. Lengths in points.
inline constexpr double kMinPaperSide = mmToPt(10.0);
inline constexpr double kMaxPaperSide = mmToPt(10000.0);
inline constexpr double kMaxMargin = mmToPt(100.0);
inline constexpr double kMaxBleed = mmToPt(20.0);
inline constexpr double kMinPosterLength = mmToPt(10.0); // PosterSettings::length
inline constexpr double kMaxPosterLength = mmToPt(100000.0);
inline constexpr int kMaxPosterSheetsAcross = 50; // or down; 0 stands for any number
inline constexpr double kMaxOverlap = mmToPt(200.0);
inline constexpr double kMinPhotoSide = mmToPt(1.0); // PhotoSettings::exactSize
inline constexpr double kMaxPhotoSide = mmToPt(10000.0);
inline constexpr int kMaxGridCells = 50;    // columns or rows of a grid
inline constexpr int kMaxContactCells = 30; // columns or rows of a contact sheet
inline constexpr double kMinCellSide = mmToPt(5.0); // CellSettings::cellSize
inline constexpr double kMaxCellSide = mmToPt(2000.0);
inline constexpr double kMaxGridGap = mmToPt(100.0);
inline constexpr double kMaxContactGap = mmToPt(50.0);
inline constexpr int kMaxCopies = 999;
inline constexpr double kMaxBackOffset = mmToPt(20.0); // right or down, and left or up
inline constexpr int kMaxSheetsPerSignature = 16;      // 64 pages; at least 1
inline constexpr double kMaxPaperThickness = mmToPt(1.0); // thicker than any card

// Whether `value` lies from `minimum` to `maximum`, a little beyond them included, which
// conversions between units leave.
bool withinLimits(double value, double minimum, double maximum);

// The colours of PDFs: RGB for home and office printers, or CMYK as PDF/X-4 for a press
// (docs/adr/0003-colour-management.md). Printing on a printer stays RGB.
struct ColourSettings
{
    bool cmyk = false;
    QString profile; // CMYK: a built-in profile's key ("fogra39") or a profile file; empty
                     // for the default
    RenderingIntent intent = RenderingIntent::RelativeColorimetric;
    bool blackPointCompensation = true;

    bool operator==(const ColourSettings &) const = default;
};

enum class PosterSizing {
    Width,  // PosterSettings::length is the width; the height follows the image
    Height, // PosterSettings::length is the height; the width follows the image
    Sheets, // as large as fits on PosterSettings::columns × rows sheets
};

struct PosterSettings
{
    PosterSizing sizing = PosterSizing::Width;
    double length = mmToPt(841.0); // for Width and Height
    int columns = 3;               // for Sheets: sheets across at most, 0 for any number
    int rows = 3;                  // sheets down at most, 0 for any number; not both 0
    double overlap = mmToPt(10.0);
    bool assemblySheet = false; // a last sheet showing how the sheets go together
};

struct PhotoSettings
{
    PhotoSizing sizing = PhotoSizing::FitPage;
    QSizeF exactSize{mmToPt(100.0), mmToPt(150.0)}; // for PhotoSizing::Exact
    Qt::Alignment alignment = Qt::AlignCenter;
};

// The cells of a grid or a contact sheet.
struct CellSettings
{
    GridCells cells = GridCells::Count;
    int columns = 2; // for GridCells::Count
    int rows = 2;
    QSizeF cellSize{mmToPt(90.0), mmToPt(130.0)}; // for GridCells::Size, width × height
    double columnGap = 0.0; // paper between columns
    double rowGap = 0.0;    // and between rows; label sheets often have none there
};

struct GridSettings
{
    CellSettings cells;
    CellSizing sizing = CellSizing::Fill;
    bool autoRotate = true;
    // Cells of a given size lying both ways on a sheet when that fits more
    // (GridSpec::mixedOrientation).
    bool mixedOrientation = false;
    // Cells for each image: 1, more to repeat it (business cards, labels), or kFillSheet
    // for a sheet of each.
    int copies = 1;
    BackSettings backs; // for printing both sides
};

// A booklet of every image as its pages in order (core/booklet.h).
struct BookletSettings
{
    Binding binding = Binding::SaddleStitch;
    int sheetsPerSignature = kDefaultSheetsPerSignature; // for Binding::Signatures
    double paperThickness = 0.0; // for creep; 0 for none
};

struct ContactSettings
{
    CellSettings cells{GridCells::Count, 4, 5, {mmToPt(90.0), mmToPt(130.0)}, mmToPt(5.0),
                       mmToPt(5.0)};
    bool captions = true;
    QString title; // empty: the name of the folder the photos are in
};

// A layout mode and its settings without the images: what the window shows, what a batch
// applies to every image and what a named preset keeps. Lengths in points; the defaults
// are those of a fresh window.
struct LayoutPreset
{
    QString name; // for people; empty for settings without a name
    LayoutMode mode = LayoutMode::Poster;
    QSizeF paperSize{mmToPt(210.0), mmToPt(297.0)}; // either orientation
    QMarginsF margins{mmToPt(10.0), mmToPt(10.0), mmToPt(10.0), mmToPt(10.0)};
    OrientationMode orientation = OrientationMode::Auto;
    double bleed = 0.0;
    MarkOptions marks;
    int printDpi = kDefaultPrintDpi; // kMinPrintDpi to kMaxPrintDpi
    // Images that print below it, or below printDpi when that is lower, are named as soft
    // (softResolutionLimit()); kMinPrintDpi to kMaxPrintDpi.
    int minimumDpi = kDefaultMinimumDpi;
    ColourSettings colour; // of PDFs
    // Captions and a watermark on the pictures of photos, grids and contact sheets, which
    // have their own captions, so they get the watermark alone.
    TextSettings text;
    // Every mode's settings, so a change of mode keeps them; files keep the mode's own.
    PosterSettings poster;
    PhotoSettings photo;
    GridSettings grid;
    ContactSettings contact;
    BookletSettings booklet;
};

// The newest preset format; presetFromJson() reads it and every older one.
inline constexpr int kPresetVersion = 1;

// The preset as JSON for a file: {"format": "prokrustes-preset", "version": 1, "mode":
// "poster", "paper": "A4", "margin": "10 mm", ..., "dpi": 300, "poster": {...}}. Lengths
// are text with a unit, paper of a known size is its key, and only the settings of
// `preset.mode` appear. Versions that predate "dpi" ignore it and print at 300 dpi, and
// those that predate "minDpi", the minimum resolution, ignore that.
// CMYK output adds "colour": {"output": "cmyk", "profile": "fogra39", "intent":
// "relative", "blackPointCompensation": true}; RGB, the default, leaves it out, so
// versions that predate it read the preset as they always did.
// Cells have "gap", between columns and rows, and "rowGap" when the rows differ; a grid
// has "copies" (a number, or "fill" for a sheet of each) when that is not 1, and
// "mixedOrientation": true when its cells may lie both ways on a sheet; versions that
// predate it lay them one way. A grid printed on both sides has "backs": {"images":
// "last" or "pairs", "flip": "long-edge" or "short-edge", and "right" and "down", the
// offset of the backs, when not 0}; versions that predate it print the fronts alone.
// Text on the pictures adds "caption": {"content": "name", "date", "name-date" or "text",
// "text" for the last, "align": "bottom-right", "size": 9 (points), "colour": "white",
// "black" or "black-on-white"} and "watermark": {"text": "PROOF", "colour": "white" or
// "black", "opacity": 30 (percent)}, each only when it is on; versions that predate them
// print the pictures without.
// A booklet has "binding": "saddle" or "signatures", "sheetsPerSignature" for signatures,
// and "paperThickness" (a length) when its creep is not 0; versions that predate booklets
// refuse the mode.
QJsonObject presetToJson(const LayoutPreset &preset);

// A preset from JSON as presetToJson() writes it. Missing values keep their defaults, so
// a file written by hand can be short; lengths may also be plain numbers in millimetres
// or use any unit parseLength() reads. nullopt, with `error` set, when the JSON is no
// preset, comes from a newer version or holds a value of the wrong kind.
std::optional<LayoutPreset> presetFromJson(const QJsonObject &json, QString *error = nullptr);

// The planners fed from a preset, the same for the window, the command line and batches.
// `aspectRatio` is the shape (width / height) of the picture after any ImageAdjust; for
// grids and contact sheets the typical shape of the photos.
PosterPlan planPoster(const LayoutPreset &preset, double aspectRatio);
PhotoPlan planPhoto(const LayoutPreset &preset, double aspectRatio);
GridPlan planGrid(const LayoutPreset &preset, double aspectRatio);
ContactPlan planContactSheet(const LayoutPreset &preset, double aspectRatio);
// A booklet of `pageCount` pages, the first of them of `aspectRatio`.
BookletPlan planBooklet(const LayoutPreset &preset, int pageCount, double aspectRatio);

// How the paper turns over between the two sides of the sheets of `preset`, as the layout's
// Layout::duplex will say, for setting up a printer before laying out: a grid's backs' edge,
// a booklet's (bookletFlip()) for pages whose first has `aspectRatio`; nullopt for one side.
std::optional<DuplexFlip> presetDuplex(const LayoutPreset &preset, double aspectRatio);

// The layout of a preset: every image for a grid, a contact sheet or a booklet, the first
// one for a poster or a photo (Placement::image is then 0). A contact sheet shows the
// captions the images carry and the preset's title, or `folderTitle` when it has none. Photos
// and grids get the preset's text (addPictureText()), contact sheets and booklets its
// watermark alone (modeText()).
Layout presetLayout(const LayoutPreset &preset, const std::vector<GridImage> &images,
                    const QString &folderTitle = {});

// Whether a mode prints captions on its pictures (photos and grids) and a watermark
// (contact sheets too, which have captions of their own under the pictures, and booklets,
// whose pages are a document's and get no captions); posters, whose sheets each hold a part
// of one picture, print neither.
bool printsCaptions(LayoutMode mode);
bool printsWatermark(LayoutMode mode);
// `text` without what `mode` does not print.
TextSettings modeText(LayoutMode mode, const TextSettings &text);
// Whether the captions `mode` prints show the day a photo was taken, which then has to be
// read from its file (GridImage::taken).
bool showsDateTaken(LayoutMode mode, const TextSettings &text);
// The images on the fronts of `layout` whose captions show the day they were taken but
// whose files do not say (GridImage::taken), so that the captions leave the date out: their
// indices in `images`, which are those of the placements, in order.
std::vector<int> undatedImages(const Layout &layout, const std::vector<GridImage> &images,
                               LayoutMode mode, const TextSettings &text);

// Which of the mark settings every mode shares a mode uses. Posters have neither
// registration marks nor cut lines: their guides line the sheets up and the overlap is cut
// by eye. Contact sheets, an overview, are not cut: no bleed and no marks. Booklets have no
// cut lines: they are trimmed folded and stitched, through every sheet at once.
struct MarkSupport
{
    bool bleed = true;
    bool cropMarks = true;
    bool registrationMarks = true;
    bool cutLines = true;
};
MarkSupport markSupport(LayoutMode mode);

// Marks of `marks` that a layout of `mode` asked for but its margins left no room for: on a
// sheet with a piece to cut out (Sheet::trimBox) fewer crop marks than its corners have, on
// a grid's sheet none at all (a grid's marks go where its cells leave room inside the
// margins), and fewer registration marks than a sheet has sides.
struct MissingMarks
{
    bool cropMarks = false;
    bool registrationMarks = false;
};
MissingMarks missingMarks(const Layout &layout, const MarkOptions &marks, LayoutMode mode);
// What missingMarks() found, in sentences to show, translated; empty when nothing is missing.
QStringList missingMarksNotes(const MissingMarks &missing, LayoutMode mode);

} // namespace pk::core
