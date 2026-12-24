// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "batch/batch.h"
#include "batch/data.h"
#include "batch/jobfile.h"
#include "batch/presetstore.h"
#include "core/adjust.h"
#include "core/contact.h"
#include "core/grid.h"
#include "core/labels.h"
#include "core/paper.h"
#include "core/photo.h"
#include "core/poster.h"
#include "core/preset.h"
#include "core/printing.h"
#include "core/resolution.h"
#include "core/sheetrange.h"
#include "core/text.h"
#include "core/units.h"
#include "render/colour.h"
#include "render/imageio.h"
#include "render/ink.h"
#include "render/printimages.h"
#include "render/sheet_renderer.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

using namespace pk;

namespace {

QTextStream &out()
{
    static QTextStream stream(stdout);
    return stream;
}

int fail(const QString &message)
{
    QTextStream(stderr) << "prokrustes-cli: " << message << Qt::endl;
    return 1;
}

void warn(const QString &message)
{
    QTextStream(stderr) << "prokrustes-cli: warning: " << message << Qt::endl;
}

QString native(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

// "1 photo", "3 photos".
QString counted(int count, const char *one, const char *many)
{
    return QStringLiteral("%1 %2").arg(count).arg(QLatin1StringView(count == 1 ? one : many));
}

// A length in millimetres as a person reads it: "90", "138.5".
QString mm(double pt)
{
    return QString::number(std::round(core::ptToMm(pt) * 10.0) / 10.0);
}

// "white, black or black-on-white".
QString alternatives(const QStringList &keys)
{
    if (keys.size() < 2)
        return keys.join(QString());
    return keys.first(keys.size() - 1).join(QStringLiteral(", ")) + QStringLiteral(" or ")
           + keys.constLast();
}

QString optionName(const QCommandLineOption &option)
{
    return QStringLiteral("--") + option.names().constLast();
}

QCommandLineOption makeOption(const QString &name, const QString &description,
                              const QString &valueName = QString(),
                              const QString &defaultValue = QString())
{
    return QCommandLineOption(name, description, valueName, defaultValue);
}

// Every option of every command, so each command can check what it was given.
struct Options
{
    // Common
    QCommandLineOption output{
        {QStringLiteral("o"), QStringLiteral("output")},
        QStringLiteral("Output PDF (default: <image name>-<command>.pdf in the current folder, "
                       "for grid, contact and booklet of several images <folder name>-"
                       "<command>.pdf, or for the pages of one PDF its name). "
                       "batch: a folder for a PDF per image, or a .pdf for all sheets in one "
                       "(default: the current folder)."),
        QStringLiteral("file")};
    QCommandLineOption paper = makeOption(
        QStringLiteral("paper"),
        QStringLiteral("Sheet format: A0–A6, Letter, Legal, Tabloid, a photo size such as "
                       "10x15cm or 4x6in, or any WIDTHxHEIGHT (default A4)."),
        QStringLiteral("format"), QStringLiteral("A4"));
    QCommandLineOption margin = makeOption(
        QStringLiteral("margin"),
        QStringLiteral("Sheet margin kept free for marks and the printer (default 10mm)."),
        QStringLiteral("length"), QStringLiteral("10mm"));
    QCommandLineOption orientation = makeOption(
        QStringLiteral("orientation"),
        QStringLiteral("portrait, landscape or auto (default): for posters the fewest "
                       "sheets, or with --columns/--rows the largest poster; for photos the "
                       "largest print; for booklets the largest pages."),
        QStringLiteral("mode"), QStringLiteral("auto"));
    QCommandLineOption rotate = makeOption(
        QStringLiteral("rotate"),
        QStringLiteral("Turn the image clockwise first, e.g. 90, -90 or 1.5: by quarter turns, "
                       "and up to 45 degrees either way beyond them, which straightens it "
                       "and cuts it to the largest rectangle of its shape."),
        QStringLiteral("degrees"));
    QCommandLineOption mirror = makeOption(
        QStringLiteral("mirror"),
        QStringLiteral("Mirror the image before --rotate: horizontal swaps left and right, "
                       "vertical top and bottom, both does both."),
        QStringLiteral("way"));
    QCommandLineOption crop = makeOption(
        QStringLiteral("crop"),
        QStringLiteral("Use only part of the (mirrored and turned) image: x,y,width,height in "
                       "percent, e.g. 10,0,80,100."),
        QStringLiteral("x,y,w,h"));
    QCommandLineOption brightness = makeOption(
        QStringLiteral("brightness"),
        QStringLiteral("Make the pictures lighter or darker: -100 to 100 (default 0)."),
        QStringLiteral("change"), QStringLiteral("0"));
    QCommandLineOption contrast = makeOption(
        QStringLiteral("contrast"),
        QStringLiteral("Give the pictures stronger or flatter contrast: -100 to 100 "
                       "(default 0)."),
        QStringLiteral("change"), QStringLiteral("0"));
    QCommandLineOption gamma = makeOption(
        QStringLiteral("gamma"),
        QStringLiteral("Lighten (above 1) or darken (below 1) the middle tones: 0.2 to 5 "
                       "(default 1)."),
        QStringLiteral("value"), QStringLiteral("1"));
    QCommandLineOption saturation = makeOption(
        QStringLiteral("saturation"),
        QStringLiteral("Make the colours stronger or fade them towards grey: -100 (black and "
                       "white) to 100 (twice as strong, default 0)."),
        QStringLiteral("change"), QStringLiteral("0"));
    QCommandLineOption noMarks = makeOption(
        QStringLiteral("no-marks"),
        QStringLiteral("Leave out crop marks, guides and labels, and the fold marks of "
                       "booklets."));
    QCommandLineOption bleed = makeOption(
        QStringLiteral("bleed"),
        QStringLiteral("Picture past the cut on every side (posters: outer edges; booklets: "
                       "all but the fold), e.g. 3mm (default 0)."),
        QStringLiteral("length"), QStringLiteral("0"));
    QCommandLineOption registrationMarks = makeOption(
        QStringLiteral("registration-marks"),
        QStringLiteral("photo, grid, booklet: add registration marks for a printing press."));
    QCommandLineOption cutLines = makeOption(
        QStringLiteral("cut-lines"),
        QStringLiteral("photo, grid: draw thin lines where to cut, for scissors or a "
                       "trimmer."));
    QCommandLineOption dpi = makeOption(
        QStringLiteral("dpi"),
        QStringLiteral("Print resolution, 50 to 2400: a larger image is reduced to it, a "
                       "smaller one is used as it is (default 300). batch: replaces the "
                       "preset's."),
        QStringLiteral("dpi"), QStringLiteral("300"));
    QCommandLineOption minDpi = makeOption(
        QStringLiteral("min-dpi"),
        QStringLiteral("poster, photo, grid, booklet, batch: warn about images that print "
                       "below this "
                       "resolution, 50 to 2400, as they will look soft (default 150; the print "
                       "resolution when that is lower). batch: replaces the preset's."),
        QStringLiteral("dpi"), QStringLiteral("150"));
    QCommandLineOption cmyk = makeOption(
        QStringLiteral("cmyk"),
        QStringLiteral("Write a CMYK PDF/X-4 for a press instead of an RGB PDF: pictures "
                       "converted to the profile, marks in registration colour. batch: "
                       "replaces the preset's colour."));
    QCommandLineOption profile = makeOption(
        QStringLiteral("profile"),
        QStringLiteral("CMYK printer profile, implies --cmyk: fogra39 (coated paper, default), "
                       "fogra47 (uncoated paper) or an .icc file, such as a print shop's."),
        QStringLiteral("profile"));
    QCommandLineOption intent = makeOption(
        QStringLiteral("intent"),
        QStringLiteral("CMYK: how colours the press cannot print are brought into range: "
                       "perceptual, relative (default), saturation or absolute."),
        QStringLiteral("intent"));
    QCommandLineOption noBlackPoint = makeOption(
        QStringLiteral("no-bpc"), QStringLiteral("CMYK: without black point compensation."));
    QCommandLineOption inkLimit = makeOption(
        QStringLiteral("ink-limit"),
        QStringLiteral("CMYK: the most ink the press takes, cyan, magenta, yellow and black "
                       "added up, 100 to 400 % (default: the profile's own, 330 for fogra39, "
                       "300 for fogra47). Pictures that go into the PDF as CMYK unchanged "
                       "with more get a warning. batch: replaces the preset's."),
        QStringLiteral("percent"));
    QCommandLineOption reduceInk = makeOption(
        QStringLiteral("reduce-ink"),
        QStringLiteral("CMYK: bring pictures over the ink limit within it through the "
                       "profile, keeping their black; the others keep their inks."));
    // poster
    QCommandLineOption width = makeOption(
        QStringLiteral("width"),
        QStringLiteral("poster: width; the height follows the image aspect ratio."),
        QStringLiteral("length"));
    QCommandLineOption height = makeOption(
        QStringLiteral("height"), QStringLiteral("poster: height, instead of --width."),
        QStringLiteral("length"));
    QCommandLineOption columns = makeOption(
        QStringLiteral("columns"),
        QStringLiteral("poster: largest poster that fits this many sheets across. "
                       "grid, contact: cells across the sheet (default 2, contact 4)."),
        QStringLiteral("count"));
    QCommandLineOption rows = makeOption(
        QStringLiteral("rows"),
        QStringLiteral("poster: largest poster that fits this many sheets down. "
                       "grid, contact: cells down the sheet (default 2, contact 5)."),
        QStringLiteral("count"));
    QCommandLineOption overlap = makeOption(
        QStringLiteral("overlap"),
        QStringLiteral("poster: overlap of neighbouring sheets (default 10mm)."),
        QStringLiteral("length"), QStringLiteral("10mm"));
    QCommandLineOption assemblySheet = makeOption(
        QStringLiteral("assembly-sheet"),
        QStringLiteral("poster: add a last sheet with the whole poster small and the name of "
                       "every sheet on it, to show how they go together."));
    // photo
    QCommandLineOption size = makeOption(
        QStringLiteral("size"),
        QStringLiteral("photo: print at this size, e.g. 100x150mm; it turns to match the "
                       "image, which is cut to its shape. Default: as large as fits."),
        QStringLiteral("WxH"));
    QCommandLineOption fill = makeOption(
        QStringLiteral("fill"),
        QStringLiteral("photo: fill the sheet inside the margins, cutting the image to fit."));
    QCommandLineOption align = makeOption(
        QStringLiteral("align"),
        QStringLiteral("photo: where the photo goes on the sheet: %1 (default centre).")
            .arg(alternatives(core::alignmentKeys())),
        QStringLiteral("position"), QStringLiteral("centre"));
    // grid and contact
    QCommandLineOption cell = makeOption(
        QStringLiteral("cell"),
        QStringLiteral("grid, contact: cells of this size, as many as fit, e.g. 9x13cm, "
                       "instead of --columns and --rows."),
        QStringLiteral("WxH"));
    QCommandLineOption gap = makeOption(
        QStringLiteral("gap"),
        QStringLiteral("grid, contact: paper between cells. 0 (grid default) means one cut "
                       "between photos; with a bleed, a gap needs at least twice the bleed "
                       "(contact default 5mm)."),
        QStringLiteral("length"));
    QCommandLineOption rowGap = makeOption(
        QStringLiteral("row-gap"),
        QStringLiteral("grid, contact: paper between rows when it differs from --gap, as on "
                       "many label sheets."),
        QStringLiteral("length"));
    QCommandLineOption copies = makeOption(
        QStringLiteral("copies"),
        QStringLiteral("grid: cells for each image, e.g. 10 for business cards, or fill for "
                       "a sheet of each (default 1)."),
        QStringLiteral("number"));
    QCommandLineOption fit = makeOption(
        QStringLiteral("fit"),
        QStringLiteral("grid: show each whole photo in its cell instead of filling the "
                       "cell."));
    QCommandLineOption noRotate = makeOption(
        QStringLiteral("no-rotate"),
        QStringLiteral("grid: keep photos and cells as they are instead of turning them to "
                       "fit."));
    QCommandLineOption labels = makeOption(
        QStringLiteral("labels"),
        QStringLiteral("grid: lay the cells out where a sheet of labels has its labels, a "
                       "built-in sheet by any of its codes, such as L7160, 5160 or Herma "
                       "4677, or by its key (see the labels command). It sets the paper, the "
                       "margin, the cells and the gaps, with no bleed and no marks unless "
                       "--margin, --bleed, --registration-marks or --cut-lines ask for them."),
        QStringLiteral("code"));
    QCommandLineOption mixed = makeOption(
        QStringLiteral("mixed"),
        QStringLiteral("grid: lay some --cell cells the other way, in a second grid beside the "
                       "first, when that fits more on a sheet; a cut across the sheet parts "
                       "the two."));
    QCommandLineOption backs = makeOption(
        QStringLiteral("backs"),
        QStringLiteral("grid: print backs on the other side of the paper: last, the last "
                       "image behind every other, or pairs, each image behind the one before "
                       "it (front, back, front, back)."),
        QStringLiteral("images"));
    QCommandLineOption flip = makeOption(
        QStringLiteral("flip"),
        QStringLiteral("grid: the edge the printer turns the paper over on for the backs, "
                       "long-edge (default) or short-edge."),
        QStringLiteral("edge"));
    QCommandLineOption backOffset = makeOption(
        QStringLiteral("back-offset"),
        QStringLiteral("grid: move the backs right and down, as seen on the back, for a "
                       "printer that prints the second side off, e.g. 0.5mm,-1mm."),
        QStringLiteral("x,y"));
    // booklet
    QCommandLineOption binding = makeOption(
        QStringLiteral("binding"),
        QStringLiteral("booklet: saddle (default), every sheet nested in the next and "
                       "stitched in the fold, or signatures, sections of a few sheets folded "
                       "one by one and stacked, for sewing or glueing."),
        QStringLiteral("binding"));
    QCommandLineOption sheetsPerSignature = makeOption(
        QStringLiteral("sheets-per-signature"),
        QStringLiteral("booklet: sheets in each signature, 1 to %1 (default %2, %3 pages folded "
                       "once), nested; the last signature has only the sheets its pages need.")
            .arg(core::kMaxSheetsPerSignature)
            .arg(core::kDefaultSheetsPerSignature)
            .arg(4 * core::kDefaultSheetsPerSignature),
        QStringLiteral("count"));
    QCommandLineOption paperThickness = makeOption(
        QStringLiteral("paper-thickness"),
        QStringLiteral("booklet: the paper's thickness for creep, up to 1mm, e.g. 0.1mm: the "
                       "pages of each sheet move toward the fold by it for every sheet outside "
                       "them, so that every page keeps its outer margin once the face is "
                       "trimmed (default 0, none)."),
        QStringLiteral("length"));
    QCommandLineOption bindingEdge = makeOption(
        QStringLiteral("binding-edge"),
        QStringLiteral("booklet: the edge it is bound at: left (default), for books read left "
                       "to right, or right, for books read right to left (Hebrew, Arabic, "
                       "manga): the page order and sides mirrored."),
        QStringLiteral("edge"));
    QCommandLineOption folds = makeOption(
        QStringLiteral("folds"),
        QStringLiteral("booklet: how often each sheet is folded in half, each fold across the "
                       "one before: 1 (default), two pages to each side; 2, a quarto, four; "
                       "3, an octavo, eight, the top row upside down. Folded sheets are cut "
                       "open at the head (and fore-edge) when they are trimmed."),
        QStringLiteral("count"));
    QCommandLineOption pageSize = makeOption(
        QStringLiteral("page-size"),
        QStringLiteral("booklet: the trimmed page, e.g. A6 or 100x140mm, turned to the pages' "
                       "shape, against the spine of the folded sheet (default: as large as the "
                       "folded sheet holds inside the margins)."),
        QStringLiteral("size"));
    QCommandLineOption title = makeOption(
        QStringLiteral("title"),
        QStringLiteral("contact: text in the header (default: the folder's name)."),
        QStringLiteral("text"));
    QCommandLineOption noCaptions = makeOption(
        QStringLiteral("no-captions"),
        QStringLiteral("contact: leave out the file name and size under each photo."));
    // text on the pictures
    QCommandLineOption caption = makeOption(
        QStringLiteral("caption"),
        QStringLiteral("photo, grid: a line on every photo: name (the file's), date (the day "
                       "it was taken, from its EXIF data) or name-date."),
        QStringLiteral("content"));
    QCommandLineOption captionText = makeOption(
        QStringLiteral("caption-text"),
        QStringLiteral("photo, grid: your own text on every photo instead, such as a "
                       "copyright."),
        QStringLiteral("text"));
    QCommandLineOption captionAt = makeOption(
        QStringLiteral("caption-at"),
        QStringLiteral("photo, grid: where the caption goes on the photo standing upright: %1 "
                       "(default bottom-right).")
            .arg(alternatives(core::alignmentKeys())),
        QStringLiteral("position"));
    QCommandLineOption captionSize = makeOption(
        QStringLiteral("caption-size"),
        QStringLiteral("photo, grid: the caption's size in points, 4 to 72 (default 9)."),
        QStringLiteral("points"));
    QCommandLineOption captionColour = makeOption(
        QStringLiteral("caption-colour"),
        QStringLiteral("photo, grid: %1 (default white).").arg(alternatives(core::textInkKeys())),
        QStringLiteral("colour"));
    QCommandLineOption watermark = makeOption(
        QStringLiteral("watermark"),
        QStringLiteral("photo, grid, contact, booklet: large text across every photo, corner "
                       "to corner, such as PROOF."),
        QStringLiteral("text"));
    QCommandLineOption watermarkColour = makeOption(
        QStringLiteral("watermark-colour"),
        QStringLiteral("photo, grid, contact, booklet: %1 (default white).")
            .arg(alternatives(core::watermarkInkKeys())),
        QStringLiteral("colour"));
    QCommandLineOption watermarkOpacity = makeOption(
        QStringLiteral("watermark-opacity"),
        QStringLiteral("photo, grid, contact, booklet: how much the watermark covers the "
                       "photo, 5 to 100 percent (default 30)."),
        QStringLiteral("percent"));
    // batch
    QCommandLineOption preset = makeOption(
        QStringLiteral("preset"),
        QStringLiteral("batch: a preset by its name or key (see the presets command), or a "
                       "preset file."),
        QStringLiteral("name"));
    QCommandLineOption job = makeOption(
        QStringLiteral("job"),
        QStringLiteral("batch: the images, their crops and the preset of a job file saved in "
                       "the window (.pkjob); --preset replaces its preset."),
        QStringLiteral("file"));
    QCommandLineOption sheets = makeOption(
        QStringLiteral("sheets"),
        QStringLiteral("poster, photo, grid, contact, booklet: write only these sheets, e.g. "
                       "1-3,5 or a poster sheet's name such as B3 (default: all)."),
        QStringLiteral("list"));
    QCommandLineOption names = makeOption(
        QStringLiteral("names"),
        QStringLiteral("batch: file names of the PDFs, where {name}, {folder}, {mode}, {preset} "
                       "and {n} stand for the image's name, its folder, the mode, the preset "
                       "and the image's number (default {name}-{mode}.pdf)."),
        QStringLiteral("template"));
    // variable data
    QCommandLineOption data = makeOption(
        QStringLiteral("data"),
        QStringLiteral("grid, photo, batch: a CSV file whose rows are the pieces, a cell or a "
                       "sheet each, in place of --copies; fields show its columns (default "
                       "for batch: the job's)."),
        QStringLiteral("file"));
    QCommandLineOption fields = makeOption(
        QStringLiteral("fields"),
        QStringLiteral("grid, photo: the text fields, numbering and picture column of a preset "
                       "saved in the window: its name, key or file."),
        QStringLiteral("preset"));

    QList<QCommandLineOption> all() const
    {
        return {output, paper,  margin, orientation, mirror, rotate, crop, brightness, contrast,
                gamma,  saturation, noMarks, bleed, dpi,
                minDpi, sheets, cmyk,   profile, intent, noBlackPoint, inkLimit, reduceInk,
                width,  height, columns, rows, overlap, assemblySheet, size, fill, align,
                registrationMarks, cutLines, cell, gap, rowGap, copies, fit, noRotate, labels,
                mixed,
                backs, flip, backOffset, binding, sheetsPerSignature, paperThickness,
                bindingEdge, folds, pageSize, title,
                noCaptions, caption, captionText, captionAt,
                captionSize, captionColour, watermark, watermarkColour, watermarkOpacity,
                preset, job, names, data, fields};
    }

    // Options that belong to some commands only; the rest apply to all.
    QList<std::pair<QCommandLineOption, QStringList>> restricted() const
    {
        const QString poster = core::modeKey(core::LayoutMode::Poster);
        const QString photo = core::modeKey(core::LayoutMode::Photo);
        const QString grid = core::modeKey(core::LayoutMode::Grid);
        const QString contact = core::modeKey(core::LayoutMode::Contact);
        const QString booklet = core::modeKey(core::LayoutMode::Booklet);
        const QString batch = QStringLiteral("batch");
        return {
            {width, {poster}},
            {height, {poster}},
            {overlap, {poster}},
            {assemblySheet, {poster}},
            {columns, {poster, grid, contact}},
            {rows, {poster, grid, contact}},
            {size, {photo}},
            {fill, {photo}},
            {align, {photo}},
            {bleed, {poster, photo, grid, booklet}},
            {minDpi, {poster, photo, grid, booklet, batch}},
            {sheets, {poster, photo, grid, contact, booklet}},
            {noMarks, {poster, photo, grid, booklet}},
            {registrationMarks, {photo, grid, booklet}},
            {cutLines, {photo, grid}},
            {cell, {grid, contact}},
            {gap, {grid, contact}},
            {rowGap, {grid, contact}},
            {copies, {grid}},
            {fit, {grid}},
            {noRotate, {grid}},
            {labels, {grid}},
            {mixed, {grid}},
            {backs, {grid}},
            {flip, {grid}},
            {backOffset, {grid}},
            {binding, {booklet}},
            {sheetsPerSignature, {booklet}},
            {paperThickness, {booklet}},
            {bindingEdge, {booklet}},
            {folds, {booklet}},
            {pageSize, {booklet}},
            {title, {contact}},
            {noCaptions, {contact}},
            {caption, {photo, grid}},
            {captionText, {photo, grid}},
            {captionAt, {photo, grid}},
            {captionSize, {photo, grid}},
            {captionColour, {photo, grid}},
            {watermark, {photo, grid, contact, booklet}},
            {watermarkColour, {photo, grid, contact, booklet}},
            {watermarkOpacity, {photo, grid, contact, booklet}},
            {preset, {batch}},
            {job, {batch}},
            {names, {batch}},
            {data, {photo, grid, batch}},
            {fields, {photo, grid}},
        };
    }
};

// Reads a length option from `minimum` to `maximum` (core/preset.h); reports the error and
// returns nullopt for anything else.
std::optional<double> lengthValue(const QCommandLineParser &parser,
                                  const QCommandLineOption &option, double minimum,
                                  double maximum)
{
    const QString text = parser.value(option);
    const std::optional<double> value = core::parseLength(text);
    if (!value) {
        fail(QStringLiteral("invalid length for %1: %2").arg(optionName(option), text));
        return std::nullopt;
    }
    if (!core::withinLimits(*value, minimum, maximum)) {
        fail(QStringLiteral("%1 takes a length from %2 to %3 mm: %4")
                 .arg(optionName(option), mm(minimum), mm(maximum), text));
        return std::nullopt;
    }
    return value;
}

// Checks that the sides of `size`, given as `text` for `name`, lie from `minimum` to
// `maximum`; false after reporting an error.
bool sidesWithin(const QString &name, const QString &text, QSizeF size, double minimum,
                 double maximum)
{
    if (core::withinLimits(size.width(), minimum, maximum)
        && core::withinLimits(size.height(), minimum, maximum)) {
        return true;
    }
    fail(QStringLiteral("%1 takes sides from %2 to %3 mm: %4")
             .arg(name, mm(minimum), mm(maximum), text));
    return false;
}

// Reads a count of sheets or cells: 0 when the option is not given, otherwise 1 to
// `maximum`.
std::optional<int> countValue(const QCommandLineParser &parser, const QCommandLineOption &option,
                              int maximum)
{
    if (!parser.isSet(option))
        return 0;
    bool ok = false;
    const int value = parser.value(option).toInt(&ok);
    if (!ok || value < 1 || value > maximum) {
        fail(QStringLiteral("%1 needs a whole number from 1 to %2: %3")
                 .arg(optionName(option))
                 .arg(maximum)
                 .arg(parser.value(option)));
        return std::nullopt;
    }
    return value;
}

// Reads --dpi or --min-dpi; reports the error and returns nullopt if it is not a print
// resolution.
std::optional<int> dpiValue(const QCommandLineParser &parser, const QCommandLineOption &option)
{
    bool ok = false;
    const int value = parser.value(option).toInt(&ok);
    if (!ok || value < core::kMinPrintDpi || value > core::kMaxPrintDpi) {
        fail(QStringLiteral("%1 needs a whole number from %2 to %3: %4")
                 .arg(optionName(option), QString::number(core::kMinPrintDpi),
                      QString::number(core::kMaxPrintDpi), parser.value(option)));
        return std::nullopt;
    }
    return value;
}

// Applies --cmyk, --profile, --intent, --no-bpc, --ink-limit and --reduce-ink to `colour`;
// false after reporting an error.
bool readColour(const QCommandLineParser &parser, const Options &options,
                core::ColourSettings &colour)
{
    if (parser.isSet(options.cmyk) || parser.isSet(options.profile))
        colour.cmyk = true;
    if (parser.isSet(options.profile)) {
        // Checked now, so a wrong name fails before any work.
        QString error;
        if (!render::findOutputProfile(parser.value(options.profile), &error)) {
            fail(error);
            return false;
        }
        colour.profile = parser.value(options.profile);
    }
    if (parser.isSet(options.intent)) {
        const std::optional<core::RenderingIntent> intent =
            core::intentFromKey(parser.value(options.intent));
        if (!intent) {
            fail(QStringLiteral("%1 takes %2: %3")
                     .arg(optionName(options.intent),
                          core::intentKeys().join(QStringLiteral(", ")),
                          parser.value(options.intent)));
            return false;
        }
        colour.intent = *intent;
    }
    if (parser.isSet(options.noBlackPoint))
        colour.blackPointCompensation = false;
    if (parser.isSet(options.inkLimit)) {
        // "300" or "300%".
        QString text = parser.value(options.inkLimit).trimmed();
        if (text.endsWith(u'%'))
            text = text.chopped(1).trimmed();
        bool ok = false;
        const int limit = text.toInt(&ok);
        if (!ok || limit < core::kMinInkLimit || limit > core::kMaxInkLimit) {
            fail(QStringLiteral("%1 needs a whole number from %2 to %3: %4")
                     .arg(optionName(options.inkLimit), QString::number(core::kMinInkLimit),
                          QString::number(core::kMaxInkLimit), parser.value(options.inkLimit)));
            return false;
        }
        colour.inkLimit = limit;
    }
    if (parser.isSet(options.reduceInk))
        colour.reduceInk = true;
    for (const QCommandLineOption *option :
         {&options.intent, &options.noBlackPoint, &options.inkLimit, &options.reduceInk}) {
        if (!colour.cmyk && parser.isSet(*option)) {
            fail(QStringLiteral("%1 applies to CMYK PDFs: add --cmyk").arg(optionName(*option)));
            return false;
        }
    }
    return true;
}

// The format's key, or its size for custom paper: "A4", "100 × 150 mm".
// Reads the caption and watermark options; false after reporting an error, such as an
// option that shapes a caption or a watermark without one.
bool readText(const QCommandLineParser &parser, const Options &options, core::TextSettings &text)
{
    core::CaptionSettings &caption = text.caption;
    if (parser.isSet(options.caption) && parser.isSet(options.captionText)) {
        fail(QStringLiteral("give only one of --caption and --caption-text"));
        return false;
    }
    if (parser.isSet(options.caption)) {
        const std::optional<core::CaptionContent> content =
            core::captionContentFromKey(parser.value(options.caption));
        if (!content || *content == core::CaptionContent::None
            || *content == core::CaptionContent::Text) {
            QStringList keys = core::captionContentKeys();
            keys.removeAll(core::captionContentKey(core::CaptionContent::Text));
            fail(QStringLiteral("--caption takes %1 (or use --caption-text for your own): %2")
                     .arg(alternatives(keys), parser.value(options.caption)));
            return false;
        }
        caption.content = *content;
    }
    if (parser.isSet(options.captionText)) {
        caption.content = core::CaptionContent::Text;
        caption.text = parser.value(options.captionText).trimmed();
        if (caption.text.isEmpty()) {
            fail(QStringLiteral("--caption-text needs some text"));
            return false;
        }
    }
    for (const QCommandLineOption *option :
         {&options.captionAt, &options.captionSize, &options.captionColour}) {
        if (!caption.isOn() && parser.isSet(*option)) {
            fail(QStringLiteral("%1 applies to captions: add --caption or --caption-text")
                     .arg(optionName(*option)));
            return false;
        }
    }
    if (parser.isSet(options.captionAt)) {
        const QString position = parser.value(options.captionAt);
        const std::optional<Qt::Alignment> alignment = core::alignmentFromKey(position);
        if (!alignment) {
            fail(QStringLiteral("--caption-at takes %1: %2")
                     .arg(alternatives(core::alignmentKeys()), position));
            return false;
        }
        caption.alignment = *alignment;
    }
    if (parser.isSet(options.captionSize)) {
        bool ok = false;
        const double size = parser.value(options.captionSize).toDouble(&ok);
        if (!ok || !(size >= core::kMinCaptionSize && size <= core::kMaxCaptionSize)) {
            fail(QStringLiteral("--caption-size takes points from %1 to %2: %3")
                     .arg(core::kMinCaptionSize)
                     .arg(core::kMaxCaptionSize)
                     .arg(parser.value(options.captionSize)));
            return false;
        }
        caption.fontSize = size;
    }
    if (parser.isSet(options.captionColour)) {
        const std::optional<core::TextInk> ink =
            core::textInkFromKey(parser.value(options.captionColour));
        if (!ink) {
            fail(QStringLiteral("--caption-colour takes %1: %2")
                     .arg(alternatives(core::textInkKeys()), parser.value(options.captionColour)));
            return false;
        }
        caption.ink = *ink;
    }

    core::WatermarkSettings &watermark = text.watermark;
    if (parser.isSet(options.watermark)) {
        watermark.text = parser.value(options.watermark).trimmed();
        if (watermark.text.isEmpty()) {
            fail(QStringLiteral("--watermark needs some text"));
            return false;
        }
    }
    for (const QCommandLineOption *option : {&options.watermarkColour, &options.watermarkOpacity}) {
        if (!watermark.isOn() && parser.isSet(*option)) {
            fail(QStringLiteral("%1 applies to a watermark: add --watermark")
                     .arg(optionName(*option)));
            return false;
        }
    }
    if (parser.isSet(options.watermarkColour)) {
        const std::optional<core::TextInk> ink =
            core::watermarkInkFromKey(parser.value(options.watermarkColour));
        if (!ink) {
            fail(QStringLiteral("--watermark-colour takes %1: %2")
                     .arg(alternatives(core::watermarkInkKeys()),
                          parser.value(options.watermarkColour)));
            return false;
        }
        watermark.ink = *ink;
    }
    if (parser.isSet(options.watermarkOpacity)) {
        QString given = parser.value(options.watermarkOpacity).trimmed();
        if (given.endsWith(u'%'))
            given.chop(1);
        bool ok = false;
        const int opacity = given.trimmed().toInt(&ok);
        if (!ok || opacity < core::kMinWatermarkOpacity || opacity > core::kMaxWatermarkOpacity) {
            fail(QStringLiteral("--watermark-opacity takes a percentage from %1 to %2: %3")
                     .arg(core::kMinWatermarkOpacity)
                     .arg(core::kMaxWatermarkOpacity)
                     .arg(parser.value(options.watermarkOpacity)));
            return false;
        }
        watermark.opacity = opacity;
    }
    return true;
}

// Warns about photos on fronts whose captions ask for the day they were taken, which their
// files do not say.
void warnAboutUndatedPhotos(const core::Layout &layout, const std::vector<core::GridImage> &images,
                            const core::LayoutPreset &preset)
{
    const std::vector<int> undated =
        core::undatedImages(layout, images, preset.mode, preset.text);
    if (!undated.empty()) {
        warn(QStringLiteral("%1 no date taken in the file, so the caption leaves the date out")
                 .arg(undated.size() == 1 ? QStringLiteral("1 photo has")
                                          : QStringLiteral("%1 photos have").arg(undated.size())));
    }
}

// Notes marks that were asked for but that the margins left no room for.
void noteMissingMarks(const core::Layout &layout, const core::LayoutPreset &preset)
{
    const core::MissingMarks missing = core::missingMarks(layout, preset.marks, preset.mode);
    if (missing.cropMarks && preset.mode == core::LayoutMode::Grid) {
        out() << QStringLiteral("note: the grid leaves no room for crop marks in the margins: "
                                "try --cut-lines")
              << Qt::endl;
    } else if (missing.cropMarks) {
        out() << QStringLiteral("note: some crop marks are left out: the margins are too narrow")
              << Qt::endl;
    }
    if (missing.registrationMarks) {
        out() << QStringLiteral("note: some registration marks are left out: the margins are "
                                "too narrow")
              << Qt::endl;
    }
}

QString paperName(QSizeF size)
{
    if (const core::PaperFormat *format = core::findPaperFormat(size))
        return QString::fromLatin1(format->key);
    return QStringLiteral("%1 × %2 mm")
        .arg(core::ptToMm(size.width()), 0, 'f', 0)
        .arg(core::ptToMm(size.height()), 0, 'f', 0);
}

QString orientationName(core::Orientation orientation)
{
    return orientation == core::Orientation::Portrait ? QStringLiteral("portrait")
                                                      : QStringLiteral("landscape");
}

// The image files of `arguments`, folders standing for the images in them and PDF files
// for each of their pages ("cards.pdf#page=2" names one).
QStringList expandImages(const QStringList &arguments)
{
    QStringList paths;
    for (const QString &argument : arguments) {
        if (QFileInfo(argument).isDir()) {
            const QStringList images = render::imageFilesIn(argument);
            if (images.isEmpty())
                warn(QStringLiteral("no images in %1").arg(native(argument)));
            paths += images;
        } else {
            paths << argument;
        }
    }
    return render::expandSources(paths);
}

// Everything the commands share, read and checked.
struct Job
{
    QStringList arguments;  // images and folders as given
    QStringList imagePaths; // the image files, folders listed
    core::ImageAdjust adjust; // --mirror, --rotate, --crop and the tones; each image's own
                              // comes from adjustFor()
    bool cropGiven = false;   // --crop was given
    core::GridImage image; // poster and photo: the image as layouts see it, after readJob()
    core::LayoutPreset preset; // the sheet settings; each command adds its own
    QString output;
    QString sheets; // the sheets to write, as --sheets gives them; empty for all
    QString dataPath; // --data: the CSV file whose rows are the pieces; empty for none
    batch::JobData data; // read from it by readData()

    double aspectRatio() const
    {
        const QSizeF size = core::adjustedSize(image.size, image.adjust);
        return size.width() / size.height();
    }
};

// The adjustment of the image at `path`: --mirror, --rotate, --crop and the tones, and
// without --crop the trim of a PDF page exported with a bleed, so that it is cut there.
core::ImageAdjust adjustFor(const Job &job, const QString &path)
{
    if (job.cropGiven)
        return job.adjust;
    const std::optional<QRectF> trim = render::sourceTrim(path);
    if (!trim)
        return job.adjust;
    core::ImageAdjust trimmed = job.adjust;
    trimmed.quarterTurns = 0;
    trimmed.mirror = {};
    trimmed.crop = *trim;
    if (job.adjust.mirror.horizontal)
        trimmed = core::mirrored(trimmed, Qt::Horizontal);
    if (job.adjust.mirror.vertical)
        trimmed = core::mirrored(trimmed, Qt::Vertical);
    return core::turned(trimmed, job.adjust.quarterTurns);
}

// Reads --brightness, --contrast, --gamma and --saturation into `tones`; false after
// reporting an error.
bool readTones(const QCommandLineParser &parser, const Options &options, core::ImageTones &tones)
{
    for (const auto &[option, value] : {std::pair{&options.brightness, &tones.brightness},
                                        std::pair{&options.contrast, &tones.contrast},
                                        std::pair{&options.saturation, &tones.saturation}}) {
        bool ok = false;
        const int change = parser.value(*option).toInt(&ok);
        if (!ok || std::abs(change) > core::kMaxToneChange) {
            fail(QStringLiteral("%1 takes -100 to 100: %2")
                     .arg(optionName(*option), parser.value(*option)));
            return false;
        }
        *value = change;
    }
    bool ok = false;
    const double gamma = parser.value(options.gamma).toDouble(&ok);
    if (!ok || !(gamma >= core::kMinGamma && gamma <= core::kMaxGamma)) {
        fail(QStringLiteral("--gamma takes 0.2 to 5: %1").arg(parser.value(options.gamma)));
        return false;
    }
    tones.gamma = gamma;
    return true;
}

std::optional<core::LayoutPreset> findPreset(const QString &text);

// Reads the shared options and, for a poster or a photo, the image; nullopt after
// reporting an error.
std::optional<Job> readJob(const QCommandLineParser &parser, const Options &options,
                           const QString &command, const QStringList &arguments)
{
    Job job;
    job.arguments = arguments;
    job.imagePaths = expandImages(arguments);
    if (job.imagePaths.isEmpty()) {
        fail(QStringLiteral("no images to print"));
        return std::nullopt;
    }
    core::LayoutPreset &preset = job.preset;
    preset.mode = *core::modeFromKey(command);
    const QString paperText = parser.value(options.paper);
    const std::optional<QSizeF> paperSize = core::parsePaperSize(paperText);
    if (!paperSize) {
        fail(QStringLiteral("unknown paper format: %1").arg(paperText));
        return std::nullopt;
    }
    if (!sidesWithin(optionName(options.paper), paperText, *paperSize, core::kMinPaperSide,
                     core::kMaxPaperSide)) {
        return std::nullopt;
    }
    preset.paperSize = *paperSize;

    const std::optional<core::OrientationMode> orientation =
        core::orientationFromKey(parser.value(options.orientation));
    if (!orientation) {
        fail(QStringLiteral("--orientation takes %1: %2")
                 .arg(alternatives(core::orientationKeys()), parser.value(options.orientation)));
        return std::nullopt;
    }
    preset.orientation = *orientation;

    const auto margin = lengthValue(parser, options.margin, 0.0, core::kMaxMargin);
    if (!margin)
        return std::nullopt;
    preset.margins = QMarginsF(*margin, *margin, *margin, *margin);

    if (parser.isSet(options.mirror)) {
        const std::optional<core::Mirror> mirror =
            core::mirrorFromKey(parser.value(options.mirror));
        if (!mirror) {
            fail(QStringLiteral("--mirror takes %1: %2")
                     .arg(alternatives(core::mirrorKeys()), parser.value(options.mirror)));
            return std::nullopt;
        }
        job.adjust.mirror = *mirror;
    }
    if (parser.isSet(options.rotate)) {
        bool ok = false;
        const double degrees = parser.value(options.rotate).toDouble(&ok);
        if (!ok || !std::isfinite(degrees)) {
            fail(QStringLiteral("--rotate takes degrees, e.g. 90 or -1.5: %1")
                     .arg(parser.value(options.rotate)));
            return std::nullopt;
        }
        job.adjust = core::rotatedTo(job.adjust, degrees);
    }
    if (parser.isSet(options.crop)) {
        const std::optional<QRectF> crop = core::parseCropPercent(parser.value(options.crop));
        if (!crop) {
            fail(QStringLiteral("--crop needs x,y,width,height in percent inside the image: %1")
                     .arg(parser.value(options.crop)));
            return std::nullopt;
        }
        job.adjust.crop = *crop;
        job.cropGiven = true;
    }
    if (!readTones(parser, options, job.adjust.tones))
        return std::nullopt;
    const auto bleed = lengthValue(parser, options.bleed, 0.0, core::kMaxBleed);
    if (!bleed)
        return std::nullopt;
    preset.bleed = *bleed;
    preset.marks.registrationMarks = parser.isSet(options.registrationMarks);
    preset.marks.cutLines = parser.isSet(options.cutLines);
    if (parser.isSet(options.noMarks))
        preset.marks = core::MarkOptions::none();
    const std::optional<int> dpi = dpiValue(parser, options.dpi);
    if (!dpi)
        return std::nullopt;
    preset.printDpi = *dpi;
    const std::optional<int> minDpi = dpiValue(parser, options.minDpi);
    if (!minDpi)
        return std::nullopt;
    preset.minimumDpi = *minDpi;
    if (!readColour(parser, options, preset.colour))
        return std::nullopt;
    if (!readText(parser, options, preset.text))
        return std::nullopt;
    if (parser.isSet(options.fields)) {
        const std::optional<core::LayoutPreset> fields = findPreset(parser.value(options.fields));
        if (!fields)
            return std::nullopt;
        if (!fields->fields.isOn() && fields->fields.pictureColumn.isEmpty()) {
            fail(QStringLiteral("the preset %1 has no fields").arg(parser.value(options.fields)));
            return std::nullopt;
        }
        preset.fields = fields->fields;
    }
    job.dataPath = parser.value(options.data);

    job.sheets = parser.value(options.sheets);
    // In the current folder, named as the window and batches name PDFs.
    job.output = parser.isSet(options.output)
                     ? parser.value(options.output)
                     : batch::documentName(core::usesAllImages(preset.mode)
                                               ? job.imagePaths
                                               : QStringList{job.imagePaths.constFirst()},
                                           preset, job.dataPath);

    if (core::usesAllImages(preset.mode))
        return job;
    // The image itself is read when the PDF is written, only as large as the print needs.
    const QString &imagePath = job.imagePaths.constFirst();
    if (const render::SourceFile page = render::splitSource(imagePath);
        page.page > 0 && job.imagePaths.size() > 1) {
        out() << QStringLiteral("note: %1 has %2 pages; this prints the first, "
                                "%3#page=2 would print the second")
                     .arg(native(page.file))
                     .arg(job.imagePaths.size())
                     .arg(QFileInfo(page.file).fileName())
              << Qt::endl;
    }
    QString error;
    job.image = batch::layoutImage(preset, {imagePath, adjustFor(job, imagePath)}, &error);
    if (!job.image.size.isValid()) {
        fail(QStringLiteral("cannot open %1: %2").arg(native(imagePath), error));
        return std::nullopt;
    }
    return job;
}

// The pictures of a CMYK PDF with more ink than the limit, as write() found them.
struct InkCheck
{
    // By the index placements call them: the images, then the data's pictures.
    std::vector<double> coverages; // percent; 0 for pictures not measured
    std::vector<int> over;         // those over `limit`
    int limit = 0;
    bool reduced = false; // brought within the limit (--reduce-ink)
};

// Writes the PDF, each image loaded only as large as the print resolution needs and
// converted to CMYK for a CMYK PDF, those over the ink limit reduced with --reduce-ink.
// What the ink check found, or nullopt after reporting an error.
std::optional<InkCheck> write(const Job &job, const core::Layout &whole)
{
    QString error;
    const std::optional<std::vector<int>> sheets =
        core::parseSheetRange(job.sheets, whole, &error);
    if (!sheets) {
        fail(QStringLiteral("--sheets: %1").arg(error));
        return std::nullopt;
    }
    const core::Layout layout = core::selectSheets(whole, *sheets);
    const std::optional<render::ColourConverter> cmyk =
        render::pdfConverter(job.preset.colour, &error);
    if (!cmyk) {
        fail(error);
        return std::nullopt;
    }
    // Every picture gets the tones of the command line; the data's pictures, which come
    // after them, none.
    const QStringList paths = job.imagePaths + job.data.picturePaths;
    std::vector<core::ImageTones> tones(static_cast<size_t>(job.imagePaths.size()),
                                        job.adjust.tones);
    tones.resize(static_cast<size_t>(paths.size()));
    InkCheck ink;
    if (cmyk->isValid()) {
        const render::OutputProfile &profile = cmyk->settings().profile;
        ink.limit = render::inkLimit(job.preset.colour, profile);
        ink.coverages = core::imageCoverages(layout, batch::inkMaps(paths, tones, profile));
        ink.over = core::overInkLimit(ink.coverages, ink.limit);
        ink.reduced = job.preset.colour.reduceInk;
    }
    const render::PartSource images = render::printImages(
        paths, layout, job.preset.printDpi, 2,
        render::cmykConversion(*cmyk, ink.reduced ? ink.over : std::vector<int>(), ink.limit),
        tones);
    if (!render::exportPdf(job.output, layout, images, *cmyk, &error)) {
        fail(QStringLiteral("cannot write %1: %2").arg(native(job.output), error));
        return std::nullopt;
    }
    return ink;
}

// Warns about each picture of a CMYK PDF with more ink than the limit, or notes that its
// ink was reduced.
void warnAboutInk(const Job &job, const InkCheck &ink)
{
    const QStringList paths = job.imagePaths + job.data.picturePaths;
    for (int index : ink.over) {
        const long coverage = std::lround(ink.coverages[static_cast<size_t>(index)]);
        if (ink.reduced) {
            out() << QStringLiteral("note: the ink of %1, up to %2 %, is reduced to the limit "
                                    "of %3 %")
                         .arg(native(paths.value(index)))
                         .arg(coverage)
                         .arg(ink.limit)
                  << Qt::endl;
        } else {
            warn(QStringLiteral("%1 has up to %2 % ink, over the limit of %3 %: it may smear "
                                "or set off in print; --reduce-ink brings it within")
                     .arg(native(paths.value(index)))
                     .arg(coverage)
                     .arg(ink.limit));
        }
    }
}

// Says which sheets of `layout` went into the PDF when --sheets left some out, and warns
// about sheets of a layout on both sides that went without their other side, as the window
// does.
void noteSheets(const Job &job, const core::Layout &layout)
{
    const std::optional<std::vector<int>> sheets = core::parseSheetRange(job.sheets, layout);
    if (!sheets || static_cast<int>(sheets->size()) >= layout.sheetCount())
        return;
    out() << QStringLiteral("note: only sheets %1 of %2 are in the PDF")
                 .arg(core::sheetRangeText(*sheets))
                 .arg(layout.sheetCount())
          << Qt::endl;
    const std::vector<int> unpaired = core::unpairedSheets(layout, *sheets);
    if (unpaired.size() == 1) {
        warn(QStringLiteral("sheet %1 goes without its other side, so printing both sides puts "
                            "the wrong sheets back to back")
                 .arg(unpaired.front() + 1));
    } else if (!unpaired.empty()) {
        warn(QStringLiteral("sheets %1 go without their other side, so printing both sides puts "
                            "the wrong sheets back to back")
                 .arg(core::sheetRangeText(unpaired)));
    }
}

// "150 dpi", or "450 dpi, printed at 300 dpi" when the image is reduced for the print,
// or for a drawing "vector, sharp at any size" when the PDF keeps it as vectors, otherwise
// "vector, printed at 300 dpi", what it is rendered at.
QString dpiText(const Job &job, double dpi)
{
    const int printDpi = job.preset.printDpi;
    if (job.image.vector && job.image.keepsVectors)
        return QStringLiteral("vector, sharp at any size");
    if (job.image.vector)
        return QStringLiteral("vector, printed at %1 dpi")
            .arg(dpi > 0.0 ? dpi : double(printDpi), 0, 'f', 0);
    if (std::lround(dpi) > printDpi)
        return QStringLiteral("%1 dpi, printed at %2 dpi").arg(std::lround(dpi)).arg(printDpi);
    return QStringLiteral("%1 dpi").arg(dpi, 0, 'f', 0);
}

// The resolution below which an image of the job prints soft.
int softLimit(const Job &job)
{
    return core::softResolutionLimit(job.preset.minimumDpi, job.preset.printDpi);
}

// Warns when the one image of a poster or a photo prints at a soft `dpi`.
void warnIfSoft(const Job &job, double dpi)
{
    if (core::isSoft(dpi, softLimit(job))) {
        warn(QStringLiteral("the image prints at %1 dpi, below %2 dpi: the print will look soft")
                 .arg(std::lround(dpi))
                 .arg(softLimit(job)));
    }
}

// Reads the --data file into job.data, and warns about columns it lacks and pictures its
// rows name that cannot be read; false after reporting an error.
bool readData(Job &job)
{
    if (job.dataPath.isEmpty())
        return true;
    QString error;
    std::optional<batch::JobData> data = batch::readJobData(job.dataPath, job.preset, &error);
    if (!data) {
        fail(QStringLiteral("cannot read %1: %2").arg(native(job.dataPath), error));
        return false;
    }
    job.data = std::move(*data);
    for (const QString &column : job.data.missingColumns) {
        warn(QStringLiteral("%1 has no column \"%2\", which the fields name")
                 .arg(job.data.pieces.name, column));
    }
    for (const batch::BatchProblem &problem : job.data.missingPictures)
        warn(QStringLiteral("%1: %2").arg(native(problem.path), problem.message));
    return true;
}

// Warns about fonts of the fields this computer does not have.
void warnAboutFonts(const core::LayoutPreset &preset)
{
    for (const QString &family : render::missingFontFamilies(preset.fields)) {
        warn(QStringLiteral("the font \"%1\" is not on this computer: its fields are printed "
                            "in a default font")
                 .arg(family));
    }
}

int runPoster(const QCommandLineParser &parser, const Options &options, Job job)
{
    const bool bySize = parser.isSet(options.width) || parser.isSet(options.height);
    const bool bySheets = parser.isSet(options.columns) || parser.isSet(options.rows);
    if (bySize == bySheets)
        return fail(QStringLiteral("give the poster size with --width or --height, "
                                   "or the sheets with --columns and/or --rows"));
    if (parser.isSet(options.width) && parser.isSet(options.height))
        return fail(QStringLiteral("give only one of --width and --height"));

    const auto overlap = lengthValue(parser, options.overlap, 0.0, core::kMaxOverlap);
    if (!overlap)
        return 1;
    core::PosterSettings &poster = job.preset.poster;
    poster.overlap = *overlap;
    poster.assemblySheet = parser.isSet(options.assemblySheet);
    if (bySheets) {
        const std::optional<int> columns =
            countValue(parser, options.columns, core::kMaxPosterSheetsAcross);
        const std::optional<int> rows =
            countValue(parser, options.rows, core::kMaxPosterSheetsAcross);
        if (!columns || !rows)
            return 1;
        poster.sizing = core::PosterSizing::Sheets;
        poster.columns = *columns;
        poster.rows = *rows;
    } else {
        const bool byWidth = parser.isSet(options.width);
        const std::optional<double> size =
            lengthValue(parser, byWidth ? options.width : options.height,
                        core::kMinPosterLength, core::kMaxPosterLength);
        if (!size)
            return 1;
        poster.sizing = byWidth ? core::PosterSizing::Width : core::PosterSizing::Height;
        poster.length = *size;
    }
    const core::PosterPlan plan = core::planPoster(job.preset, job.aspectRatio());
    if (!plan.isValid())
        return fail(plan.error);
    const core::Layout layout = core::presetLayout(job.preset, {job.image});
    const std::optional<InkCheck> ink = write(job, layout);
    if (!ink)
        return 1;

    const double dpi = core::imageResolutions(layout, {job.image}, job.preset.printDpi).front();
    out() << QStringLiteral("%1 × %2 mm on %3 %4: %5 × %6 = %7 sheets, %8 -> %9")
                 .arg(core::ptToMm(plan.posterSize.width()), 0, 'f', 0)
                 .arg(core::ptToMm(plan.posterSize.height()), 0, 'f', 0)
                 .arg(paperName(job.preset.paperSize), orientationName(plan.orientation))
                 .arg(plan.columns)
                 .arg(plan.rows)
                 .arg(plan.sheetCount())
                 .arg(dpiText(job, dpi))
                 .arg(QDir::toNativeSeparators(job.output))
          << Qt::endl;
    if (poster.assemblySheet) {
        out() << QStringLiteral("note: sheet %1 shows how the sheets go together")
                     .arg(plan.sheetCount() + 1)
              << Qt::endl;
    }
    noteSheets(job, layout);
    warnAboutInk(job, *ink);
    warnIfSoft(job, dpi);
    noteMissingMarks(layout, job.preset);

    const QString hint = bySize ? QStringLiteral("; --columns/--rows avoid that") : QString();
    if (const std::optional<double> width = plan.thinLastColumn()) {
        out() << QStringLiteral("note: the last column is only %1 mm wide%2")
                     .arg(core::ptToMm(*width), 0, 'f', 0)
                     .arg(hint)
              << Qt::endl;
    }
    if (const std::optional<double> height = plan.thinLastRow()) {
        out() << QStringLiteral("note: the last row is only %1 mm tall%2")
                     .arg(core::ptToMm(*height), 0, 'f', 0)
                     .arg(hint)
              << Qt::endl;
    }
    return 0;
}

int runPhoto(const QCommandLineParser &parser, const Options &options, Job job)
{
    if (parser.isSet(options.size) && parser.isSet(options.fill))
        return fail(QStringLiteral("give only one of --size and --fill"));

    core::PhotoSettings &spec = job.preset.photo;
    if (parser.isSet(options.size)) {
        const std::optional<QSizeF> size = core::parsePaperSize(parser.value(options.size));
        if (!size)
            return fail(QStringLiteral("--size needs WIDTHxHEIGHT, e.g. 100x150mm: %1")
                            .arg(parser.value(options.size)));
        if (!sidesWithin(optionName(options.size), parser.value(options.size), *size,
                         core::kMinPhotoSide, core::kMaxPhotoSide)) {
            return 1;
        }
        spec.sizing = core::PhotoSizing::Exact;
        spec.exactSize = *size;
    } else if (parser.isSet(options.fill)) {
        spec.sizing = core::PhotoSizing::FillPage;
    }
    const QString align = parser.value(options.align);
    const std::optional<Qt::Alignment> alignment = core::alignmentFromKey(align);
    if (!alignment)
        return fail(QStringLiteral("--align takes %1: %2")
                        .arg(alternatives(core::alignmentKeys()), align));
    spec.alignment = *alignment;

    const core::PhotoPlan plan = core::planPhoto(job.preset, job.aspectRatio());
    if (!plan.isValid())
        return fail(plan.error);
    if (!readData(job))
        return 1;
    const core::Layout layout = core::presetLayout(job.preset, {job.image}, {}, job.data.pieces);
    if (!layout.isValid())
        return fail(layout.error);
    const std::optional<InkCheck> ink = write(job, layout);
    if (!ink)
        return 1;

    const double dpi = core::imageResolutions(layout, {job.image}, job.preset.printDpi).front();
    // "3 sheets from winners.csv, " for a sheet of each row.
    const QString rows =
        job.data.pieces.hasTable()
            ? QStringLiteral("%1 from %2, ")
                  .arg(counted(layout.sheetCount(), "sheet", "sheets"), job.data.pieces.name)
            : QString();
    out() << QStringLiteral("%1 × %2 mm on %3 %4, %5%6 -> %7")
                 .arg(core::ptToMm(plan.frame.width()), 0, 'f', 0)
                 .arg(core::ptToMm(plan.frame.height()), 0, 'f', 0)
                 .arg(paperName(job.preset.paperSize), orientationName(plan.orientation))
                 .arg(rows, dpiText(job, dpi))
                 .arg(QDir::toNativeSeparators(job.output))
          << Qt::endl;
    warnAboutFonts(job.preset);
    noteSheets(job, layout);
    warnAboutInk(job, *ink);
    warnIfSoft(job, dpi);
    warnAboutUndatedPhotos(layout, {job.image}, job.preset);
    noteMissingMarks(layout, job.preset);
    if (plan.cutShare() > core::kNoticeableCut) {
        out() << QStringLiteral("note: %1 % of the image is cut off to fill the frame")
                     .arg(100.0 * plan.cutShare(), 0, 'f', 0)
              << Qt::endl;
    }
    return 0;
}

// The cells and gaps of a grid or contact sheet, with at most `maximumCount` columns or rows
// and `maximumGap` between them; false after reporting an error. Options that are not given
// keep the values in `cells`.
bool readCells(const QCommandLineParser &parser, const Options &options, core::CellSettings &cells,
               int maximumCount, double maximumGap)
{
    if (parser.isSet(options.cell)) {
        if (parser.isSet(options.columns) || parser.isSet(options.rows)) {
            fail(QStringLiteral("give either --cell or --columns and --rows"));
            return false;
        }
        const std::optional<QSizeF> size = core::parsePaperSize(parser.value(options.cell));
        if (!size) {
            fail(QStringLiteral("--cell needs WIDTHxHEIGHT, e.g. 9x13cm: %1")
                     .arg(parser.value(options.cell)));
            return false;
        }
        if (!sidesWithin(optionName(options.cell), parser.value(options.cell), *size,
                         core::kMinCellSide, core::kMaxCellSide)) {
            return false;
        }
        cells.cells = core::GridCells::Size;
        cells.cellSize = *size;
    } else {
        const std::optional<int> columns = countValue(parser, options.columns, maximumCount);
        const std::optional<int> rows = countValue(parser, options.rows, maximumCount);
        if (!columns || !rows)
            return false;
        cells.cells = core::GridCells::Count;
        if (*columns > 0)
            cells.columns = *columns;
        if (*rows > 0)
            cells.rows = *rows;
    }
    if (parser.isSet(options.gap)) {
        const std::optional<double> gap = lengthValue(parser, options.gap, 0.0, maximumGap);
        if (!gap)
            return false;
        cells.columnGap = *gap;
        cells.rowGap = *gap;
    }
    if (parser.isSet(options.rowGap)) {
        const std::optional<double> gap = lengthValue(parser, options.rowGap, 0.0, maximumGap);
        if (!gap)
            return false;
        cells.rowGap = *gap;
    }
    return true;
}

// Reads --copies: a number of cells for each image, or "fill" for core::kFillSheet;
// reports the error and returns nullopt if it is neither.
std::optional<int> copiesValue(const QCommandLineParser &parser, const Options &options)
{
    if (!parser.isSet(options.copies))
        return 1;
    const QString text = parser.value(options.copies);
    const std::optional<int> copies = core::copiesFromText(text);
    if (!copies) {
        fail(QStringLiteral("--copies needs a whole number from 1 to %1, or fill: %2")
                 .arg(core::kMaxCopies)
                 .arg(text));
    }
    return copies;
}

// Reads --backs, --flip and --back-offset; reports the error and returns nullopt when one
// is wrong or --flip or --back-offset comes without --backs.
std::optional<core::BackSettings> backsValue(const QCommandLineParser &parser,
                                             const Options &options)
{
    core::BackSettings backs;
    if (parser.isSet(options.backs)) {
        const std::optional<core::BackImages> images =
            core::backImagesFromKey(parser.value(options.backs));
        if (!images || *images == core::BackImages::None) {
            fail(QStringLiteral("--backs takes %1: %2")
                     .arg(alternatives(core::backImagesKeys()), parser.value(options.backs)));
            return std::nullopt;
        }
        backs.images = *images;
    }
    for (const QCommandLineOption *option : {&options.flip, &options.backOffset}) {
        if (!backs.isOn() && parser.isSet(*option)) {
            fail(QStringLiteral("%1 applies to backs: add --backs").arg(optionName(*option)));
            return std::nullopt;
        }
    }
    if (parser.isSet(options.flip)) {
        const std::optional<core::DuplexFlip> flip =
            core::duplexFlipFromKey(parser.value(options.flip));
        if (!flip) {
            fail(QStringLiteral("--flip takes %1: %2")
                     .arg(alternatives(core::duplexFlipKeys()), parser.value(options.flip)));
            return std::nullopt;
        }
        backs.flip = *flip;
    }
    if (parser.isSet(options.backOffset)) {
        const QString text = parser.value(options.backOffset);
        const QStringList parts = text.split(u',');
        const std::optional<double> x =
            parts.size() == 2 ? core::parseSignedLength(parts[0]) : std::nullopt;
        const std::optional<double> y =
            parts.size() == 2 ? core::parseSignedLength(parts[1]) : std::nullopt;
        if (!x || !y) {
            fail(QStringLiteral("--back-offset needs two lengths, right and down, such as "
                                "0.5mm,-1mm: %1")
                     .arg(text));
            return std::nullopt;
        }
        const double limit = core::kMaxBackOffset;
        if (!core::withinLimits(*x, -limit, limit) || !core::withinLimits(*y, -limit, limit)) {
            fail(QStringLiteral("--back-offset takes lengths from -%1 to %1 mm: %2")
                     .arg(mm(limit), text));
            return std::nullopt;
        }
        backs.offset = QPointF(*x, *y);
    }
    return backs;
}

// The photos of a grid or a contact sheet, or the pages of a booklet, read from their files
// as batches read them; a file that cannot be read leaves its cell or page empty. Empty
// after reporting an error when no file can be read.
std::vector<core::GridImage> readGridImages(const Job &job)
{
    std::vector<core::GridImage> images;
    int readable = 0;
    const QString place = job.preset.mode == core::LayoutMode::Booklet
                              ? QStringLiteral("its page stays blank")
                              : QStringLiteral("its cell stays empty");
    for (const QString &path : job.imagePaths) {
        QString error;
        core::GridImage image =
            batch::layoutImage(job.preset, {path, adjustFor(job, path)}, &error);
        if (image.size.isValid()) {
            ++readable;
        } else {
            warn(QStringLiteral("cannot open %1: %2; %3").arg(native(path), error, place));
        }
        images.push_back(std::move(image));
    }
    if (readable == 0) {
        fail(QStringLiteral("none of the images can be read"));
        images.clear();
    }
    return images;
}

// "3 photos", or "3 photos, 10 copies each" for a grid that repeats them.
QString photosText(int photos, int copies)
{
    QString text = counted(photos, "photo", "photos");
    if (copies > 1)
        text += QStringLiteral(", %1 copies each,").arg(copies);
    return text;
}

// Warns about each photo of a grid, and each picture of its data, that prints at a soft
// resolution.
void warnAboutSoftImages(const Job &job, const std::vector<double> &dpi)
{
    const QStringList paths = job.imagePaths + job.data.picturePaths;
    for (int index : core::softImages(dpi, softLimit(job))) {
        warn(QStringLiteral("%1 prints at %2 dpi, below %3 dpi: it will look soft")
                 .arg(native(paths.value(index)))
                 .arg(std::lround(dpi[static_cast<size_t>(index)]))
                 .arg(softLimit(job)));
    }
}

// Lays out the job's grid on the label sheet --labels names (core::applyLabelSheet()), with
// the margin, bleed and marks the command line asks for besides; false after reporting an
// error, such as an option that the sheet decides.
bool readLabels(const QCommandLineParser &parser, const Options &options, Job &job)
{
    const QString text = parser.value(options.labels);
    const core::LabelSheet *sheet = core::findLabelSheet(text);
    if (!sheet) {
        fail(QStringLiteral("unknown label sheet: %1; prokrustes-cli labels lists them")
                 .arg(text));
        return false;
    }
    for (const QCommandLineOption *option :
         {&options.paper, &options.orientation, &options.cell, &options.columns, &options.rows,
          &options.gap, &options.rowGap, &options.mixed}) {
        if (parser.isSet(*option)) {
            fail(QStringLiteral("%1 does not go with --labels: the label sheet decides")
                     .arg(optionName(*option)));
            return false;
        }
    }
    const core::LayoutPreset asked = job.preset;
    core::applyLabelSheet(job.preset, *sheet);
    if (parser.isSet(options.margin))
        job.preset.margins = asked.margins;
    if (parser.isSet(options.bleed))
        job.preset.bleed = asked.bleed;
    job.preset.marks.registrationMarks = asked.marks.registrationMarks;
    job.preset.marks.cutLines = asked.marks.cutLines;
    return true;
}

int runGrid(const QCommandLineParser &parser, const Options &options, Job job)
{
    core::GridSettings &grid = job.preset.grid;
    grid.sizing = parser.isSet(options.fit) ? core::CellSizing::Fit : core::CellSizing::Fill;
    grid.autoRotate = !parser.isSet(options.noRotate);
    grid.mixedOrientation = parser.isSet(options.mixed);
    const bool onLabels = parser.isSet(options.labels);
    if (onLabels ? !readLabels(parser, options, job)
                 : !readCells(parser, options, grid.cells, core::kMaxGridCells,
                              core::kMaxGridGap))
        return 1;
    if (grid.mixedOrientation && grid.cells.cells != core::GridCells::Size)
        return fail(QStringLiteral("--mixed needs --cell: columns and rows share the sheet "
                                   "evenly"));
    if (grid.mixedOrientation && !grid.autoRotate)
        return fail(QStringLiteral("--mixed turns cells and photos: leave out --no-rotate"));
    const std::optional<int> copies = copiesValue(parser, options);
    if (!copies)
        return 1;
    grid.copies = *copies;
    const std::optional<core::BackSettings> backs = backsValue(parser, options);
    if (!backs)
        return 1;
    grid.backs = *backs;
    if (!job.dataPath.isEmpty() && parser.isSet(options.copies))
        return fail(QStringLiteral("--copies does not go with --data: each row is one cell"));
    const std::vector<core::GridImage> images = readGridImages(job);
    if (images.empty())
        return 1;
    if (!readData(job))
        return 1;

    const std::vector<core::GridImage> pictures = core::layoutPictures(images, job.data.pieces);
    const core::GridPlan plan = core::planGrid(job.preset, core::typicalAspectRatio(pictures));
    if (!plan.isValid())
        return fail(plan.error);
    const core::Layout layout = core::presetLayout(job.preset, images, {}, job.data.pieces);
    if (!layout.isValid())
        return fail(layout.error);
    const std::optional<InkCheck> ink = write(job, layout);
    if (!ink)
        return 1;

    const std::vector<double> dpi = core::imageResolutions(layout, pictures, job.preset.printDpi);
    const double lowest = core::lowestResolution(dpi);
    const QString sharpness = lowest > 0.0
                                  ? QStringLiteral("%1 dpi or finer").arg(lowest, 0, 'f', 0)
                                  : QStringLiteral("vector");
    // "2 × 1 cells of 100 × 150 mm", and " and 1 × 1 turned" for the second block; "3 × 7
    // labels of 63.5 × 38.1 mm" on a label sheet.
    QString cells = QStringLiteral("%1 × %2 %3 of %4 × %5 mm")
                        .arg(plan.columns)
                        .arg(plan.rows)
                        .arg(onLabels ? QStringLiteral("labels") : QStringLiteral("cells"),
                             mm(plan.cellSize.width()), mm(plan.cellSize.height()));
    if (plan.mixesOrientations()) {
        cells += QStringLiteral(" and %1 × %2 turned")
                     .arg(plan.blocks[1].columns)
                     .arg(plan.blocks[1].rows);
    }
    // A sheet printed on both sides is two sheets of the layout.
    const core::DuplexImages sides =
        core::duplexImages(static_cast<int>(images.size()), grid.backs.images);
    QString sheets = counted(layout.sheetCount() / (grid.backs.isOn() ? 2 : 1), "sheet", "sheets");
    if (grid.backs.isOn()) {
        sheets += grid.backs.flip == core::DuplexFlip::LongEdge
                      ? QStringLiteral(" with backs (long edge)")
                      : QStringLiteral(" with backs (short edge)");
    }
    // "24 cards from names.csv" for a card of each row.
    const QString pieces =
        job.data.pieces.hasTable()
            ? QStringLiteral("%1 from %2")
                  .arg(counted(job.data.pieces.rowCount(), "card", "cards"), job.data.pieces.name)
            : photosText(static_cast<int>(sides.fronts.size()),
                         core::copiesPerImage(plan, grid.copies));
    out() << QStringLiteral("%1 on %2 %3: %4 on %5, %6 -> %7")
                 .arg(cells, paperName(job.preset.paperSize), orientationName(plan.orientation),
                      pieces, sheets, sharpness, native(job.output))
          << Qt::endl;
    warnAboutFonts(job.preset);
    if (core::lastBackMissing(static_cast<int>(images.size()), grid.backs.images))
        warn(QStringLiteral("the last image has no back: add its back after it"));
    noteSheets(job, layout);
    warnAboutInk(job, *ink);
    warnAboutSoftImages(job, dpi);
    warnAboutUndatedPhotos(layout, images, job.preset);
    noteMissingMarks(layout, job.preset);
    return 0;
}

int runContact(const QCommandLineParser &parser, const Options &options, Job job)
{
    core::ContactSettings &contact = job.preset.contact;
    if (!readCells(parser, options, contact.cells, core::kMaxContactCells, core::kMaxContactGap))
        return 1;
    contact.captions = !parser.isSet(options.noCaptions);
    contact.title = parser.value(options.title);
    const std::vector<core::GridImage> images = readGridImages(job);
    if (images.empty())
        return 1;

    const core::ContactPlan plan =
        core::planContactSheet(job.preset, core::typicalAspectRatio(images));
    if (!plan.isValid())
        return fail(plan.error());
    // The folder the photos come from, unless told otherwise.
    const core::Layout layout =
        core::presetLayout(job.preset, images, batch::folderName(job.imagePaths.constFirst()));
    const std::optional<InkCheck> ink = write(job, layout);
    if (!ink)
        return 1;

    out() << QStringLiteral("%1 × %2 photos per sheet on %3 %4: %5 on %6 -> %7")
                 .arg(plan.grid.columns)
                 .arg(plan.grid.rows)
                 .arg(paperName(job.preset.paperSize), orientationName(plan.grid.orientation),
                      counted(static_cast<int>(images.size()), "photo", "photos"),
                      counted(layout.sheetCount(), "sheet", "sheets"), native(job.output))
          << Qt::endl;
    noteSheets(job, layout);
    warnAboutInk(job, *ink);
    return 0;
}

// Reads --binding, --sheets-per-signature, --paper-thickness, --binding-edge, --folds and
// --page-size into `booklet`; false after reporting an error, such as signatures' sheets
// without signatures.
bool readBooklet(const QCommandLineParser &parser, const Options &options,
                 core::BookletSettings &booklet)
{
    if (parser.isSet(options.binding)) {
        const std::optional<core::Binding> binding =
            core::bindingFromKey(parser.value(options.binding));
        if (!binding) {
            fail(QStringLiteral("--binding takes %1: %2")
                     .arg(alternatives(core::bindingKeys()), parser.value(options.binding)));
            return false;
        }
        booklet.binding = *binding;
    }
    if (parser.isSet(options.sheetsPerSignature)) {
        if (booklet.binding != core::Binding::Signatures) {
            fail(QStringLiteral("--sheets-per-signature applies to signatures: add --binding "
                                "signatures"));
            return false;
        }
        const std::optional<int> sheets =
            countValue(parser, options.sheetsPerSignature, core::kMaxSheetsPerSignature);
        if (!sheets)
            return false;
        booklet.sheetsPerSignature = *sheets;
    }
    if (parser.isSet(options.paperThickness)) {
        const std::optional<double> thickness =
            lengthValue(parser, options.paperThickness, 0.0, core::kMaxPaperThickness);
        if (!thickness)
            return false;
        booklet.paperThickness = *thickness;
    }
    if (parser.isSet(options.bindingEdge)) {
        const std::optional<core::BindingEdge> edge =
            core::bindingEdgeFromKey(parser.value(options.bindingEdge));
        if (!edge) {
            fail(QStringLiteral("--binding-edge takes %1: %2")
                     .arg(alternatives(core::bindingEdgeKeys()),
                          parser.value(options.bindingEdge)));
            return false;
        }
        booklet.edge = *edge;
    }
    if (parser.isSet(options.folds)) {
        bool ok = false;
        const int count = parser.value(options.folds).toInt(&ok);
        if (!ok || count < core::kMinFolds || count > core::kMaxFolds) {
            fail(QStringLiteral("--folds takes 1, 2 or 3: %1").arg(parser.value(options.folds)));
            return false;
        }
        booklet.folds = count;
    }
    if (parser.isSet(options.pageSize)) {
        const QString text = parser.value(options.pageSize);
        const std::optional<QSizeF> size = core::parsePaperSize(text);
        if (!size) {
            fail(QStringLiteral("--page-size needs a format or WIDTHxHEIGHT, e.g. A6 or "
                                "100x140mm: %1")
                     .arg(text));
            return false;
        }
        if (!sidesWithin(optionName(options.pageSize), text, *size, core::kMinBookletPageSide,
                         core::kMaxBookletPageSide)) {
            return false;
        }
        booklet.pageSize = *size;
    }
    return true;
}

int runBooklet(const QCommandLineParser &parser, const Options &options, Job job)
{
    core::BookletSettings &booklet = job.preset.booklet;
    if (!readBooklet(parser, options, booklet))
        return 1;
    const std::vector<core::GridImage> images = readGridImages(job);
    if (images.empty())
        return 1;

    const core::BookletPlan plan = core::planBooklet(job.preset, static_cast<int>(images.size()),
                                                     core::typicalAspectRatio(images));
    if (!plan.isValid())
        return fail(plan.error);
    const core::Layout layout = core::presetLayout(job.preset, images);
    if (!layout.isValid())
        return fail(layout.error);
    const std::optional<InkCheck> ink = write(job, layout);
    if (!ink)
        return 1;

    const std::vector<double> dpi = core::imageResolutions(layout, images, job.preset.printDpi);
    const double lowest = core::lowestResolution(dpi);
    const QString sharpness = lowest > 0.0
                                  ? QStringLiteral("%1 dpi or finer").arg(lowest, 0, 'f', 0)
                                  : QStringLiteral("vector");
    QString sheets = counted(plan.sheetCount(), "sheet", "sheets");
    if (booklet.binding == core::Binding::Signatures)
        sheets += QStringLiteral(", ") + counted(plan.signatureCount(), "signature", "signatures");
    if (plan.edge == core::BindingEdge::Right)
        sheets += QStringLiteral(", bound at the right");
    const QString edge = plan.flip() == core::DuplexFlip::ShortEdge ? QStringLiteral("short edge")
                                                                    : QStringLiteral("long edge");
    const QString folded = plan.folds == 2   ? QStringLiteral(" folded twice")
                           : plan.folds == 3 ? QStringLiteral(" folded three times")
                                             : QString();
    out() << QStringLiteral("%1 pages of %2 × %3 mm on %4 %5%6: %7, both sides turned on the "
                            "%8, %9 -> %10")
                 .arg(plan.pageCount())
                 .arg(mm(plan.pageSize.width()), mm(plan.pageSize.height()),
                      paperName(job.preset.paperSize), orientationName(plan.orientation), folded,
                      sheets, edge, sharpness, native(job.output))
          << Qt::endl;
    if (plan.folds > 1) {
        out() << QStringLiteral("note: fold each sheet %1with the first page outside, the "
                                "heads together, and last at the spine; the %2 open when the "
                                "booklet is trimmed")
                     .arg(plan.folds == 3 ? QStringLiteral("down its middle, across, ")
                                          : QStringLiteral("across its middle "),
                          plan.folds == 3 ? QStringLiteral("head and fore-edge are cut")
                                          : QStringLiteral("head is cut"))
              << Qt::endl;
    }
    if (const int blanks = plan.blankPages(); blanks > 0) {
        out() << QStringLiteral("note: %1 before the last page")
                     .arg(counted(blanks, "blank page goes", "blank pages go"))
              << Qt::endl;
    }
    if (const double creep = plan.largestCreep(); creep > 0.0) {
        out() << (plan.folds == 1 ? QStringLiteral("note: for creep, the pages of the innermost "
                                                   "sheets move %1 mm toward the fold")
                                  : QStringLiteral("note: for creep, the pages of the innermost "
                                                   "leaves move %1 mm toward the spine"))
                     .arg(core::ptToMm(creep), 0, 'f', 2)
              << Qt::endl;
    }
    for (int index : core::pagesOfAnotherShape(plan, images)) {
        warn((plan.ownPageSize ? QStringLiteral("%1 has another shape than the page size, so it "
                                                "prints smaller, with paper beside it")
                               : QStringLiteral("%1 has another shape than the first page, so "
                                                "it prints smaller, with paper beside it"))
                 .arg(native(job.imagePaths[index])));
    }
    noteSheets(job, layout);
    warnAboutInk(job, *ink);
    warnAboutSoftImages(job, dpi);
    noteMissingMarks(layout, job.preset);
    return 0;
}

// A preset file, or a preset by its name or key; nullopt after reporting an error.
std::optional<core::LayoutPreset> findPreset(const QString &text)
{
    if (QFileInfo(text).isFile()) {
        QString error;
        std::optional<core::LayoutPreset> preset = batch::readPresetFile(text, &error);
        if (!preset)
            fail(QStringLiteral("cannot read the preset %1: %2").arg(native(text), error));
        return preset;
    }
    if (const std::optional<batch::StoredPreset> stored = batch::PresetStore().find(text))
        return stored->preset;
    fail(QStringLiteral("unknown preset: %1; prokrustes-cli presets lists them").arg(text));
    return std::nullopt;
}

int listLabels()
{
    // Keys in a column as wide as the longest; codes the name leaves out after it.
    qsizetype width = 0;
    for (const core::LabelSheet &sheet : core::labelSheets())
        width = std::max(width, sheet.key().size());
    for (const core::LabelSheet &sheet : core::labelSheets()) {
        QStringList others = sheet.codeList();
        for (const QString &code : sheet.namedCodes())
            others.removeOne(code);
        QString line = QStringLiteral("%1  %2").arg(sheet.key().leftJustified(width),
                                                    core::labelSheetName(sheet, QLocale::c()));
        if (!others.isEmpty())
            line += QStringLiteral("; also ") + others.join(QStringLiteral(", "));
        out() << line << Qt::endl;
    }
    return 0;
}

int listPresets()
{
    const batch::PresetStore store;
    QStringList problems;
    const std::vector<batch::StoredPreset> presets = store.presets(&problems);
    // Keys in a column as wide as the longest.
    qsizetype width = 0;
    for (const batch::StoredPreset &stored : presets)
        width = std::max(width, batch::presetKey(stored.preset.name).size());
    for (const batch::StoredPreset &stored : presets) {
        const core::LayoutPreset &preset = stored.preset;
        out() << QStringLiteral("%1  %2 (%3%4)")
                     .arg(batch::presetKey(preset.name).leftJustified(width), preset.name,
                          core::modeKey(preset.mode),
                          stored.isBuiltIn() ? QStringLiteral(", built in") : QString())
              << Qt::endl;
    }
    for (const QString &problem : problems)
        warn(problem);
    out() << QStringLiteral("Saved presets are in %1").arg(native(store.folder())) << Qt::endl;
    return 0;
}

// A page to check that a printer prints at actual size.
int runCalibration(const QCommandLineParser &parser, const Options &options)
{
    for (const QCommandLineOption &option : options.all()) {
        const QStringList names = option.names();
        if (parser.isSet(option) && !names.contains(QStringLiteral("paper"))
            && !names.contains(QStringLiteral("output")))
            return fail(QStringLiteral("%1 does not apply to calibration").arg(optionName(option)));
    }
    const QString paperText = parser.value(options.paper);
    const std::optional<QSizeF> paper = core::parsePaperSize(paperText);
    if (!paper)
        return fail(QStringLiteral("unknown paper format: %1").arg(paperText));
    const core::Layout layout = core::calibrationLayout(*paper);
    if (!layout.isValid())
        return fail(layout.error);
    const QString output = parser.isSet(options.output) ? parser.value(options.output)
                                                         : QStringLiteral("calibration.pdf");
    QString error;
    if (!render::exportPdf(output, layout, render::ImageSource(), {}, &error))
        return fail(QStringLiteral("cannot write %1: %2").arg(native(output), error));
    out() << QStringLiteral("%1 × %1 mm square on %2 -> %3: print it at actual size (100 %) "
                            "and measure the square")
                 .arg(mm(core::calibrationSquareSide(*paper)), paperName(*paper), native(output))
          << Qt::endl;
    return 0;
}

int runBatchCommand(const QCommandLineParser &parser, const Options &options,
                    const QStringList &arguments)
{
    batch::BatchSpec spec;
    bool hasPreset = false;
    if (parser.isSet(options.job)) {
        QString error;
        const std::optional<batch::Job> job = batch::readJobFile(parser.value(options.job), &error);
        if (!job)
            return fail(QStringLiteral("cannot open %1: %2")
                            .arg(native(parser.value(options.job)), error));
        spec.preset = job->preset;
        spec.images = job->images;
        spec.dataPath = job->dataPath;
        hasPreset = true;
    }
    if (parser.isSet(options.data))
        spec.dataPath = parser.value(options.data);
    if (parser.isSet(options.preset)) {
        const std::optional<core::LayoutPreset> preset = findPreset(parser.value(options.preset));
        if (!preset)
            return 1;
        spec.preset = *preset;
        hasPreset = true;
    }
    if (parser.isSet(options.dpi)) {
        const std::optional<int> dpi = dpiValue(parser, options.dpi);
        if (!dpi)
            return 1;
        spec.preset.printDpi = *dpi;
    }
    if (parser.isSet(options.minDpi)) {
        const std::optional<int> minDpi = dpiValue(parser, options.minDpi);
        if (!minDpi)
            return 1;
        spec.preset.minimumDpi = *minDpi;
    }
    if (!readColour(parser, options, spec.preset.colour))
        return 1;
    if (!hasPreset)
        return fail(QStringLiteral("give a preset with --preset or a job with --job; "
                                   "prokrustes-cli presets lists the presets"));
    // As grid and photo take --data and the other commands refuse it.
    if (parser.isSet(options.data) && !core::printsFields(spec.preset.mode))
        return fail(QStringLiteral("--data does not apply to a %1 preset: only grid and photo "
                                   "presets print a piece for each row")
                        .arg(core::modeKey(spec.preset.mode)));
    // PDF pages exported with a bleed are cut at their trim, as in the window.
    for (const QString &path : expandImages(arguments)) {
        core::ImageAdjust adjust;
        if (const std::optional<QRectF> trim = render::sourceTrim(path))
            adjust.crop = *trim;
        spec.images.push_back({path, adjust});
    }
    if (spec.images.empty())
        return fail(QStringLiteral("no images to print"));

    const QString target = parser.isSet(options.output) ? parser.value(options.output)
                                                         : QDir::currentPath();
    spec.output = target.endsWith(u".pdf", Qt::CaseInsensitive) ? batch::BatchOutput::CombinedPdf
                                                                : batch::BatchOutput::PdfFiles;
    spec.target = target;
    if (parser.isSet(options.names))
        spec.nameTemplate = parser.value(options.names);

    const batch::BatchReport report = batch::runBatch(spec);
    const auto text = [](const batch::BatchProblem &problem) {
        return problem.path.isEmpty()
                   ? problem.message
                   : QStringLiteral("%1: %2").arg(native(problem.path), problem.message);
    };
    for (const auto &entries : {report.problems, report.softImages, report.inkImages}) {
        for (const batch::BatchProblem &problem : entries)
            warn(text(problem));
    }
    for (const batch::BatchProblem &note : report.notes)
        out() << QStringLiteral("note: ") << text(note) << Qt::endl;
    const QString name =
        spec.preset.name.isEmpty() ? core::modeKey(spec.preset.mode) : spec.preset.name;
    // "24 cards from names.csv" or "3 sheets from winners.csv" for pieces made from data.
    const QString laidOut =
        report.pieces > 0
            ? QStringLiteral("%1 from %2")
                  .arg(spec.preset.mode == core::LayoutMode::Grid
                           ? counted(report.pieces, "card", "cards")
                           : counted(report.pieces, "sheet", "sheets"),
                       QFileInfo(spec.dataPath).fileName())
            : counted(report.images, "image", "images");
    out() << QStringLiteral("%1 with %2: %3 in %4 -> %5")
                 .arg(laidOut, name,
                      counted(report.sheets, "sheet", "sheets"),
                      counted(static_cast<int>(report.outputs.size()), "PDF", "PDFs"),
                      native(target))
          << Qt::endl;
    return report.problems.empty() ? 0 : 1;
}

} // namespace

int main(int argc, char *argv[])
{
#ifdef Q_OS_LINUX
    // Rendering text needs QGuiApplication, but the command line must not need a display.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("prokrustes-cli"));
    QGuiApplication::setApplicationVersion(QStringLiteral(PROKRUSTES_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "Prokrustes on the command line.\n\n"
        "Commands:\n"
        "  poster   Split an image across several sheets and write a PDF.\n"
        "           Size it with --width or --height, or let --columns and/or --rows\n"
        "           make it as large as fits on that many sheets.\n"
        "  photo    Print an image on one sheet: as large as fits, filling the sheet\n"
        "           (--fill) or at an exact size (--size).\n"
        "  grid     Print several images in a grid of equal cells, as many sheets as\n"
        "           they need: --columns and --rows share the sheet, --cell repeats a\n"
        "           size as often as it fits, --labels lays them out on a sheet of\n"
        "           labels such as L7160 or 5160; with --data an address on each.\n"
        "  contact  An overview of images or of a folder: small photos with their file\n"
        "           names, and a header with the folder and the page number.\n"
        "  booklet  Pages for a folded booklet: every image, SVG or PDF page in order, two\n"
        "           to each side of a sheet, printed on both sides; saddle stitched, or\n"
        "           in signatures (--binding signatures); blank pages before the last.\n"
        "           --folds 2 or 3 gives four or eight to each side, --page-size pages of\n"
        "           a size of their own, --binding-edge right a book read right to left;\n"
        "           --paper-thickness moves the pages of inner sheets for creep.\n"
        "  batch    Lay out many images with one preset (--preset) or a job file (--job):\n"
        "           a PDF for each in the folder -o names, or one PDF when -o ends in .pdf.\n"
        "  presets  List the built-in and the saved presets.\n"
        "  labels   List the built-in label sheets, which grid takes with --labels.\n"
        "  calibration\n"
        "           A page with a 100 mm square that shows whether a printer prints at\n"
        "           actual size: print it at 100 % and measure it. Takes --paper and -o.\n\n"
        "Options marked with commands belong to those only. grid, contact and booklet\n"
        "take several images; a folder stands for the images in it. A PDF stands for each\n"
        "of its pages, cards.pdf#page=2 for one; PDF pages and SVG drawings print sharp\n"
        "at any size. PDFs are RGB unless --cmyk or --profile asks for CMYK (PDF/X-4)\n"
        "for a press; CMYK pictures that go into it unchanged get a warning when they\n"
        "have more ink than the press takes, which --reduce-ink brings within the limit.\n"
        "Lengths take a unit: mm (default), cm, in or pt; a decimal comma works too.\n\n"
        "Variable data: a preset saved in the window may hold text fields for every\n"
        "card of a grid or sheet of a photo (grid and photo take them with --fields,\n"
        "batch with --preset). In a field, {n} is the piece's number, {n:000} the number\n"
        "with zeros in front, {Name} the value of the column Name of the --data file,\n"
        "and {{ and }} are braces. With --data each row of the CSV file is one piece."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("command"),
                                 QStringLiteral("poster, photo, grid, contact, booklet, batch, "
                                                "presets, labels or calibration."));
    parser.addPositionalArgument(QStringLiteral("image"),
                                 QStringLiteral("Source image, SVG drawing or PDF; grid, contact "
                                                "and booklet take several, or folders."),
                                 QStringLiteral("image..."));

    const Options options;
    parser.addOptions(options.all());
    parser.process(app);

    const QStringList arguments = parser.positionalArguments();
    const QString command = arguments.value(0);
    const std::optional<core::LayoutMode> mode = core::modeFromKey(command);
    const QStringList commands = core::modeKeys()
                                 + QStringList{QStringLiteral("batch"), QStringLiteral("presets"),
                                               QStringLiteral("labels"),
                                               QStringLiteral("calibration")};
    // The layout modes print images; the other commands take them or not.
    const bool needsImages = mode.has_value();
    if (!commands.contains(command) || (needsImages && arguments.size() < 2))
        return fail(QStringLiteral("usage: prokrustes-cli (poster | photo) <image> [options], "
                                   "prokrustes-cli (grid | contact | booklet) <image or "
                                   "folder>... "
                                   "[options], prokrustes-cli batch (--preset <name> | --job "
                                   "<file>) [<image or folder>...] [-o <folder or file.pdf>], "
                                   "prokrustes-cli presets, prokrustes-cli labels, "
                                   "prokrustes-cli calibration "
                                   "[--paper <format>] [-o <file.pdf>]; see --help"));
    const bool oneImage = mode && !core::usesAllImages(*mode);
    if (oneImage && arguments.size() != 2)
        return fail(QStringLiteral("%1 takes one image").arg(command));

    // Options of other commands are a mistake, not something to ignore.
    for (const auto &[option, owners] : options.restricted()) {
        if (parser.isSet(option) && !owners.contains(command))
            return fail(QStringLiteral("%1 does not apply to %2").arg(optionName(option), command));
    }

    if (command == u"presets") {
        if (arguments.size() > 1)
            return fail(QStringLiteral("presets takes no images"));
        return listPresets();
    }
    if (command == u"labels") {
        if (arguments.size() > 1)
            return fail(QStringLiteral("labels takes no images"));
        return listLabels();
    }
    if (command == u"calibration") {
        if (arguments.size() > 1)
            return fail(QStringLiteral("calibration takes no images"));
        return runCalibration(parser, options);
    }
    if (command == u"batch") {
        // The preset decides the sheet; only where the PDFs go is up to the command line.
        for (const QCommandLineOption *option :
             {&options.paper, &options.margin, &options.orientation, &options.mirror,
              &options.rotate, &options.crop, &options.brightness, &options.contrast,
              &options.gamma, &options.saturation}) {
            if (parser.isSet(*option))
                return fail(QStringLiteral("%1 does not apply to batch: the preset decides")
                                .arg(optionName(*option)));
        }
        return runBatchCommand(parser, options, arguments.mid(1));
    }

    const std::optional<Job> job = readJob(parser, options, command, arguments.mid(1));
    if (!job)
        return 1;
    switch (job->preset.mode) {
    case core::LayoutMode::Poster:
        return runPoster(parser, options, *job);
    case core::LayoutMode::Photo:
        return runPhoto(parser, options, *job);
    case core::LayoutMode::Grid:
        return runGrid(parser, options, *job);
    case core::LayoutMode::Contact:
        return runContact(parser, options, *job);
    case core::LayoutMode::Booklet:
        return runBooklet(parser, options, *job);
    }
    return 1;
}
