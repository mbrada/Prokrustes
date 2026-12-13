// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/booklet.h"
#include "core/contact.h"
#include "core/fields.h"
#include "core/grid.h"
#include "core/ink.h"
#include "core/layout.h"
#include "core/photo.h"
#include "core/poster.h"
#include "core/resolution.h"
#include "core/sheet.h"
#include "core/text.h"
#include "core/units.h"

#include <QJsonObject>
#include <QMarginsF>
#include <QPointF>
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
// "left" and "right": the edge a booklet is bound at, for preset files and the command line.
QString bindingEdgeKey(BindingEdge edge);
std::optional<BindingEdge> bindingEdgeFromKey(QStringView key);
QStringList bindingEdgeKeys();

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

// "shrink", "wrap" and "clip", what becomes of a field's text too large for its box: for
// preset files and the command line.
QString textFitKey(TextFit fit);
std::optional<TextFit> textFitFromKey(QStringView key);
QStringList textFitKeys();

// A field's colour as "#rrggbb", and back from that; nullopt for anything else.
QString colourKey(quint32 rgb);
std::optional<quint32> colourFromKey(QStringView key);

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
inline constexpr double kMaxCellOffset = kMaxPaperSide; // CellSettings::firstCell, from 0
inline constexpr double kMaxContactGap = mmToPt(50.0);
inline constexpr int kMaxCopies = 999;
inline constexpr double kMaxBackOffset = mmToPt(20.0); // right or down, and left or up
inline constexpr int kMaxSheetsPerSignature = 16;      // 64 pages folded once; at least 1
inline constexpr double kMaxPaperThickness = mmToPt(1.0); // thicker than any card
inline constexpr double kMinBookletPageSide = mmToPt(10.0); // BookletSettings::pageSize
inline constexpr double kMaxBookletPageSide = kMaxPaperSide;
inline constexpr int kMaxFields = 50; // text fields on a piece
inline constexpr double kMinFieldSize = 2.0;   // points, TextField::size
inline constexpr double kMaxFieldSize = 500.0;
inline constexpr double kMinFieldSide = mmToPt(1.0); // TextField::box
inline constexpr double kMaxFieldSide = kMaxPaperSide;
inline constexpr int kMaxNumberStart = 99999999; // Numbering::start, from 0
inline constexpr int kMaxNumberStep = 10000;     // Numbering::step, from 1
inline constexpr int kMaxNumberDigits = 9;       // Numbering::digits, from 0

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
    // CMYK: the most ink the press takes, in percent (core/ink.h), kMinInkLimit to
    // kMaxInkLimit; 0 for the profile's own (render::inkLimit()). Pictures that go into the
    // PDF unchanged with more are named, or with `reduceInk` brought within it.
    int inkLimit = 0;
    bool reduceInk = false;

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
    int columns = 2; // for GridCells::Count and Placed
    int rows = 2;
    QSizeF cellSize{mmToPt(90.0), mmToPt(130.0)}; // for GridCells::Size and Placed
    double columnGap = 0.0; // paper between columns
    double rowGap = 0.0;    // and between rows; label sheets often have none there
    // For GridCells::Placed, which grids alone have: the top-left corner of the top-left
    // cell, from the sheet's top-left corner (GridSpec::firstCell).
    QPointF firstCell{mmToPt(10.0), mmToPt(10.0)};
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
    BindingEdge edge = BindingEdge::Left;
    int folds = 1; // kMinFolds to kMaxFolds
    QSizeF pageSize; // the trimmed page, either way round; empty for as large as fits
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
    // Text fields on every piece of photos and grids, their numbering and the column of
    // the data naming each piece's picture (core/fields.h).
    FieldSettings fields;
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
// versions that predate it read the preset as they always did. An ink limit of one's own
// adds "inkLimit": 300 (percent) to it and reducing the ink over it "reduceInk": true;
// versions that predate them print the pictures as they are.
// Cells have "gap", between columns and rows, and "rowGap" when the rows differ. A grid's
// cells may be "placed", as on a sheet of labels: "columns", "rows", "cell" and "firstCell":
// {"left": "7.21 mm", "top": "15.15 mm"}; versions that predate it refuse them. A grid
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
// refuse the mode. "bindingEdge": "right" binds it at the right, "folds": 2 or 3 folds its
// sheets more than once and "pageSize": "A6" or "100 x 140 mm" gives its pages a size of their
// own, each only when set; versions that predate them print a booklet folded once, bound at
// the left with pages as large as fit (job files that use them need format version 4).
// Text fields add "fields": [{"text": "No. {n}", "x": "5 mm", "y": "5 mm", "width":
// "50 mm", "height": "10 mm", "font": "DejaVu Sans", "size": 12 (points), "bold": false,
// "italic": false, "colour": "#000000", "align": "left", "fit": "shrink", "wrap" or
// "clip"}, ...], the font only when one is chosen; "numbering": {"start": 1, "step": 1,
// "digits": 3} when it is not the default; and "pictureColumn": "Photo" when a column of
// the data names each piece's picture. Versions that predate them print the pieces
// without.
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
// Photos and grids get the preset's fields too (addFields()), numbered as the copies of a
// grid make its pieces, or for a photo from data.firstPiece. With a table in `data`,
// each row of it is one piece instead: a cell of a grid, which then has no copies, or a
// sheet of photo. A row's picture is its own from `data` (Placement::image is then
// images.size() plus its index in PieceData::pictures), or else the first image; in a
// grid whose backs are the last image, the last image is every row's back, and backs in
// pairs go with no table. A table without rows gives a layout with an error.
Layout presetLayout(const LayoutPreset &preset, const std::vector<GridImage> &images,
                    const QString &folderTitle = {}, const PieceData &data = {});

// Whether a mode prints captions on its pictures (photos and grids) and a watermark
// (contact sheets too, which have captions of their own under the pictures, and booklets,
// whose pages are a document's and get no captions); posters, whose sheets each hold a part
// of one picture, print neither.
bool printsCaptions(LayoutMode mode);
bool printsWatermark(LayoutMode mode);
// `text` without what `mode` does not print.
TextSettings modeText(LayoutMode mode, const TextSettings &text);
// Whether a mode prints text fields and lays out pieces from data: photos and grids.
bool printsFields(LayoutMode mode);
// `fields` without the fields when `mode` does not print them.
FieldSettings modeFields(LayoutMode mode, const FieldSettings &fields);
// Whether a layout of `mode` lays out one piece for each row of `data`'s table.
bool laysOutRows(LayoutMode mode, const PieceData &data);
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
