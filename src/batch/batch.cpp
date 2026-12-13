// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "batch/batch.h"

#include "batch/data.h"
#include "batch/presetstore.h"
#include "core/printing.h"
#include "core/resolution.h"
#include "render/exif.h"
#include "render/imageio.h"
#include "render/ink.h"
#include "render/printimages.h"
#include "render/sheet_renderer.h"
#include "render/vectoroutput.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QPagedPaintDevice>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace pk::batch {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::batch::Batch)
};

// Text for a file name: no folder separators, nothing Windows refuses.
QString fileNamePart(QString text)
{
    static const QString refused = QStringLiteral("/\\:*?\"<>|");
    for (QChar &c : text) {
        if (refused.contains(c) || c.unicode() < 0x20)
            c = u'_';
    }
    return text;
}

// "name (2).pdf" for the second document that would be called "name.pdf".
QString numbered(const QString &fileName, int number)
{
    const QString suffix = QFileInfo(fileName).suffix();
    const QString base = fileName.left(fileName.size() - suffix.size() - 1);
    return QStringLiteral("%1 (%2).%3").arg(base).arg(number).arg(suffix);
}

// The sheets of one document and the images on them.
struct DocumentLayout
{
    core::Layout layout;
    std::map<int, int> lastSheet; // image index -> the last sheet it is on
};

// Lays out a document, with `data` (none without a data file); images that cannot be laid
// out go into the report. The data's pictures come after the batch's images.
DocumentLayout layOut(const BatchSpec &spec, const BatchDocument &document, BatchReport &report,
                      const JobData *data)
{
    const core::LayoutPreset &preset = spec.preset;
    const core::PieceData noData;
    // On a printer, clear of what it cannot print on, the way the sheets lie.
    const auto layoutOf = [&spec, &preset](const std::vector<core::GridImage> &images,
                                           const QString &folderTitle,
                                           const core::PieceData &pieces) {
        if (spec.output == BatchOutput::Printer && spec.printerMargins)
            return core::printerLayout(preset, images, folderTitle, *spec.printerMargins,
                                       pieces);
        return core::presetLayout(preset, images, folderTitle, pieces);
    };
    DocumentLayout result;
    core::Layout &layout = result.layout;
    // By the batch's image index, then the data's pictures.
    std::vector<core::GridImage> laidOut(spec.images.size());
    if (data)
        laidOut.insert(laidOut.end(), data->pieces.pictures.begin(), data->pieces.pictures.end());
    const bool rows = data && core::laysOutRows(preset.mode, data->pieces);
    if (core::usesAllImages(preset.mode) || rows) {
        // One grid of every image; one that cannot be read leaves its cell empty.
        std::vector<core::GridImage> images;
        for (int index : document.images) {
            const BatchImage &image = spec.images[static_cast<size_t>(index)];
            QString error;
            core::GridImage grid = layoutImage(preset, image, &error, spec.output);
            if (!grid.size.isValid())
                report.problems.push_back({image.path, error});
            laidOut[static_cast<size_t>(index)] = grid;
            images.push_back(std::move(grid));
        }
        const QString &first = spec.images[static_cast<size_t>(document.images.front())].path;
        layout = layoutOf(images, folderName(first), rows ? data->pieces : noData);
        if (!layout.isValid()) {
            report.problems.push_back({document.output, layout.error});
            layout.sheets.clear();
        }
        // Pages a booklet prints smaller than the others, as their shapes differ.
        if (preset.mode == core::LayoutMode::Booklet && layout.isValid()) {
            const core::BookletPlan plan = core::planBooklet(
                preset, static_cast<int>(images.size()), core::typicalAspectRatio(images));
            for (int page : core::pagesOfAnotherShape(plan, images)) {
                const int index = document.images[static_cast<size_t>(page)];
                report.notes.push_back({spec.images[static_cast<size_t>(index)].path,
                                        Tr::tr("Its shape differs from the booklet's pages, so "
                                               "it prints smaller, with paper beside it.")});
            }
            // How to fold sheets folded more than once.
            if (const QString folding = core::foldingNote(plan.folds); !folding.isEmpty())
                report.notes.push_back({document.output, folding});
        }
        // The layout numbers the images of the document, then the data's pictures; make
        // them the batch's.
        const int own = static_cast<int>(images.size());
        const int count = static_cast<int>(spec.images.size());
        for (core::Sheet &sheet : layout.sheets) {
            for (core::Placement &placement : sheet.placements) {
                placement.image = placement.image < own
                                      ? document.images[static_cast<size_t>(placement.image)]
                                      : count + placement.image - own;
            }
        }
        if (rows)
            report.pieces += data->pieces.rowCount();
    } else {
        // Posters and photos: the sheets of each image, one image after another.
        for (int index : document.images) {
            const BatchImage &image = spec.images[static_cast<size_t>(index)];
            QString error;
            const core::GridImage grid = layoutImage(preset, image, &error, spec.output);
            if (!grid.size.isValid()) {
                report.problems.push_back({image.path, error});
                continue;
            }
            laidOut[static_cast<size_t>(index)] = grid;
            // Photos are numbered one sheet after another.
            core::PieceData part;
            part.firstPiece = layout.sheetCount();
            core::Layout own = layoutOf({grid}, QString(), part);
            if (!own.isValid()) {
                report.problems.push_back({image.path, own.error});
                continue;
            }
            for (core::Sheet &sheet : own.sheets) {
                for (core::Placement &placement : sheet.placements)
                    placement.image = index;
                layout.sheets.push_back(std::move(sheet));
            }
        }
    }
    for (int sheet = 0; sheet < layout.sheetCount(); ++sheet) {
        for (const core::Placement &placement : layout.sheets[static_cast<size_t>(sheet)].placements) {
            if (placement.image < static_cast<int>(spec.images.size()))
                result.lastSheet[placement.image] = sheet;
        }
    }
    for (int index : core::undatedImages(layout, laidOut, preset.mode, preset.text)) {
        report.notes.push_back({spec.images[static_cast<size_t>(index)].path,
                                Tr::tr("Its file does not say when it was taken, so its caption "
                                       "leaves the date out.")});
    }
    for (const QString &note :
         core::missingMarksNotes(core::missingMarks(layout, preset.marks, preset.mode),
                                 preset.mode)) {
        report.notes.push_back({document.output, note});
    }
    if (core::checksResolution(preset.mode)) {
        const std::vector<double> dpi = core::imageResolutions(layout, laidOut, preset.printDpi);
        const int limit = core::softResolutionLimit(preset.minimumDpi, preset.printDpi);
        for (int index : core::softImages(dpi, limit)) {
            const auto count = static_cast<int>(spec.images.size());
            report.softImages.push_back(
                {index < count ? spec.images[static_cast<size_t>(index)].path
                               : data->picturePaths.value(index - count),
                 Tr::tr("Prints at %1 dpi, below %2 dpi: it will look soft.")
                     .arg(std::lround(dpi[static_cast<size_t>(index)]))
                     .arg(limit)});
        }
    }
    return result;
}

} // namespace

std::vector<core::InkMap> inkMaps(const QStringList &paths,
                                  const std::vector<core::ImageTones> &tones,
                                  const render::OutputProfile &profile)
{
    std::vector<core::InkMap> maps;
    maps.reserve(static_cast<size_t>(paths.size()));
    for (qsizetype i = 0; i < paths.size(); ++i) {
        const auto index = static_cast<size_t>(i);
        maps.push_back(render::inkMap(render::loadInkSample(paths[i]),
                                      index < tones.size() ? tones[index] : core::ImageTones(),
                                      profile));
    }
    return maps;
}

core::GridImage layoutImage(const core::LayoutPreset &preset, const BatchImage &image,
                            QString *error, BatchOutput output)
{
    core::GridImage grid;
    grid.size = QSizeF(render::readImageSize(image.path, error));
    grid.adjust = image.adjust;
    grid.name = render::sourceName(image.path);
    grid.vector = render::isVectorSource(image.path);
    if (grid.vector && grid.size.isValid()) {
        const render::Output target = output == BatchOutput::Printer
                                          ? render::Output::Printer
                                          : render::pdfOutput(preset.colour);
        grid.keepsVectors = render::keepsVectors(image.path, image.adjust.tones, target);
    }
    if (core::showsDateTaken(preset.mode, preset.text))
        grid.taken = render::photoTakenOn(image.path);
    return grid;
}

std::optional<core::DuplexFlip> batchDuplex(const BatchSpec &spec)
{
    double aspectRatio = core::typicalAspectRatio({});
    if (spec.preset.mode == core::LayoutMode::Booklet && !spec.images.empty())
        aspectRatio = core::typicalAspectRatio({layoutImage(spec.preset, spec.images.front())});
    return core::presetDuplex(spec.preset, aspectRatio);
}

QString folderName(const QString &path)
{
    return QFileInfo(path).absoluteDir().dirName();
}

QString outputName(const QString &nameTemplate, const QString &name, const QString &folder,
                   const core::LayoutPreset &preset, int number, int count)
{
    const QString mode = core::modeKey(preset.mode);
    const QString presetName = preset.name.isEmpty() ? mode : presetKey(preset.name);
    const int width = static_cast<int>(QString::number(std::max(count, 1)).size());
    const QString pattern =
        nameTemplate.trimmed().isEmpty() ? QString::fromLatin1(kDefaultNameTemplate) : nameTemplate;

    // One pass, so a value that happens to contain "{mode}" stays as it is.
    QString result;
    for (qsizetype i = 0; i < pattern.size();) {
        const qsizetype end = pattern[i] == u'{' ? pattern.indexOf(u'}', i) : -1;
        if (end > i) {
            const QStringView key = QStringView(pattern).sliced(i + 1, end - i - 1);
            std::optional<QString> value;
            if (key == u"name")
                value = name;
            else if (key == u"folder")
                value = folder;
            else if (key == u"mode")
                value = mode;
            else if (key == u"preset")
                value = presetName;
            else if (key == u"n")
                value = QStringLiteral("%1").arg(number, width, 10, QLatin1Char('0'));
            if (value) {
                result += *value;
                i = end + 1;
                continue;
            }
        }
        result += pattern[i];
        ++i;
    }
    result = fileNamePart(result).trimmed();
    if (result.compare(u".pdf", Qt::CaseInsensitive) == 0 || result.isEmpty())
        result = mode;
    if (!result.endsWith(u".pdf", Qt::CaseInsensitive))
        result += QStringLiteral(".pdf");
    return result;
}

QString documentBaseName(const QStringList &paths, core::LayoutMode mode,
                         const QString &dataPath)
{
    if (!dataPath.isEmpty() && core::printsFields(mode))
        return QFileInfo(dataPath).completeBaseName();
    if (paths.isEmpty())
        return {};
    if (!core::usesAllImages(mode) || paths.size() == 1)
        return render::sourceBaseName(paths.constFirst());
    // The pages of one PDF are named after it.
    const QString file = render::splitSource(paths.constFirst()).file;
    const bool onePdf = std::all_of(paths.cbegin(), paths.cend(), [&file](const QString &path) {
        const render::SourceFile source = render::splitSource(path);
        return source.page > 0 && source.file == file;
    });
    return onePdf ? QFileInfo(file).completeBaseName() : folderName(paths.constFirst());
}

QString documentName(const QStringList &paths, const core::LayoutPreset &preset,
                     const QString &dataPath)
{
    const QString name = documentBaseName(paths, preset.mode, dataPath);
    const QString folder = paths.isEmpty() ? QString() : folderName(paths.constFirst());
    return outputName(QString::fromLatin1(kDefaultNameTemplate), name, folder, preset, 1, 1);
}

std::vector<BatchDocument> batchDocuments(const BatchSpec &spec)
{
    std::vector<BatchDocument> documents;
    const int count = static_cast<int>(spec.images.size());
    if (count == 0)
        return documents;
    const QDir folder(spec.target);
    const bool rows = !spec.dataPath.isEmpty() && core::printsFields(spec.preset.mode);
    if (spec.output == BatchOutput::PdfFiles && !core::usesAllImages(spec.preset.mode) && !rows) {
        QSet<QString> used; // in lower case: Windows and macOS ignore it in file names
        for (int i = 0; i < count; ++i) {
            const QString &path = spec.images[static_cast<size_t>(i)].path;
            const QString fileName =
                outputName(spec.nameTemplate, render::sourceBaseName(path), folderName(path),
                           spec.preset, i + 1, count);
            QString unique = fileName;
            for (int n = 2; used.contains(unique.toLower()); ++n)
                unique = numbered(fileName, n);
            used.insert(unique.toLower());
            documents.push_back({{i}, folder.filePath(unique)});
        }
        return documents;
    }

    BatchDocument all;
    QStringList paths;
    for (int i = 0; i < count; ++i) {
        all.images.push_back(i);
        paths << spec.images[static_cast<size_t>(i)].path;
    }
    if (spec.output == BatchOutput::CombinedPdf) {
        all.output = spec.target;
    } else if (spec.output == BatchOutput::PdfFiles) {
        all.output = folder.filePath(
            outputName(spec.nameTemplate,
                       documentBaseName(paths, spec.preset.mode, rows ? spec.dataPath : QString()),
                       folderName(paths.constFirst()), spec.preset, 1, 1));
    }
    documents.push_back(std::move(all));
    return documents;
}

BatchReport runBatch(const BatchSpec &spec, QPagedPaintDevice *printer,
                     const BatchCallbacks &callbacks)
{
    BatchReport report;
    const int total = static_cast<int>(spec.images.size());
    const auto progress = [&](int done, const QString &current) {
        if (callbacks.progress)
            callbacks.progress(done, total, current);
    };
    const auto cancelled = [&] {
        if (!report.cancelled && callbacks.cancelled && callbacks.cancelled())
            report.cancelled = true;
        return report.cancelled;
    };
    const auto failed = [&](const QString &path, const QString &message) {
        report.problems.push_back({path, message});
        return report;
    };

    if (total == 0)
        return failed(QString(), Tr::tr("There are no images to print."));
    if (spec.output == BatchOutput::Printer && !printer)
        return failed(QString(), Tr::tr("There is no printer to print on."));
    if (spec.output == BatchOutput::CombinedPdf && spec.target.isEmpty())
        return failed(QString(), Tr::tr("There is no file to write."));
    if (spec.output == BatchOutput::PdfFiles && !QDir().mkpath(spec.target))
        return failed(spec.target, Tr::tr("The folder cannot be created."));

    // CMYK PDFs; the printer always gets RGB.
    render::ColourConverter cmyk;
    if (spec.output != BatchOutput::Printer) {
        QString error;
        const std::optional<render::ColourConverter> converter =
            render::pdfConverter(spec.preset.colour, &error);
        if (!converter)
            return failed(spec.preset.colour.profile, error);
        cmyk = *converter;
    }

    QStringList paths;
    std::vector<core::ImageTones> tones;
    for (const BatchImage &image : spec.images) {
        paths << image.path;
        tones.push_back(image.adjust.tones);
    }

    // The data's pictures come after the images, as layOut() numbers them.
    std::optional<JobData> data;
    if (!spec.dataPath.isEmpty() && core::printsFields(spec.preset.mode)) {
        QString error;
        data = readJobData(spec.dataPath, spec.preset, &error, spec.output);
        if (!data)
            return failed(spec.dataPath, error);
        for (const QString &column : data->missingColumns) {
            report.problems.push_back(
                {spec.dataPath, Tr::tr("The fields name the column “%1”, which the file does "
                                       "not have.")
                                    .arg(column)});
        }
        report.problems.insert(report.problems.end(), data->missingPictures.begin(),
                               data->missingPictures.end());
        paths += data->picturePaths;
        tones.resize(static_cast<size_t>(paths.size()));
    }
    if (core::printsFields(spec.preset.mode)) {
        for (const QString &family : render::missingFontFamilies(spec.preset.fields)) {
            report.notes.push_back(
                {QString(), Tr::tr("The font “%1” is not on this computer: its fields are "
                                   "printed in a default font.")
                                .arg(family)});
        }
    }

    // The ink of the pictures that go into CMYK PDFs unchanged, against the limit.
    const std::vector<core::InkMap> maps =
        cmyk.isValid() ? inkMaps(paths, tones, cmyk.settings().profile)
                       : std::vector<core::InkMap>();
    const int limit = render::inkLimit(spec.preset.colour, cmyk.settings().profile);

    for (const BatchDocument &document : batchDocuments(spec)) {
        const int first = document.images.front();
        if (cancelled())
            break;
        progress(first, paths[first]);
        const DocumentLayout laidOut = layOut(spec, document, report, data ? &*data : nullptr);
        const core::Layout &layout = laidOut.layout;
        if (layout.sheets.empty())
            continue;

        std::vector<int> reduced;
        const std::vector<double> coverages = core::imageCoverages(layout, maps);
        for (int index : core::overInkLimit(coverages, limit)) {
            const long ink = std::lround(coverages[static_cast<size_t>(index)]);
            if (spec.preset.colour.reduceInk) {
                reduced.push_back(index);
                report.notes.push_back({paths[index],
                                        Tr::tr("Its ink, up to %1 %, is reduced to the limit "
                                               "of %2 %.")
                                            .arg(ink)
                                            .arg(limit)});
            } else {
                report.inkImages.push_back({paths[index],
                                            Tr::tr("Ink up to %1 %, over the limit of %2 %: it "
                                                   "may smear or set off in print.")
                                                .arg(ink)
                                                .arg(limit)});
            }
        }

        // Images that turn out unreadable now leave a blank where they go.
        std::set<int> missing;
        const render::PartSource load = render::printImages(
            paths, layout, spec.preset.printDpi, 1, render::cmykConversion(cmyk, reduced, limit),
            tones, render::kWholePictureBytes,
            spec.output == BatchOutput::Printer ? render::Output::Printer
                                                : render::pdfOutput(spec.preset.colour));
        const render::PartSource images = [&](const core::Placement &placement) {
            render::PicturePart part = load(placement);
            if (part.isNull()) {
                if (missing.insert(placement.image).second) {
                    report.problems.push_back(
                        {paths[placement.image], Tr::tr("The image cannot be read.")});
                }
                part.image = QImage(1, 1, QImage::Format_RGB32);
                part.image.fill(Qt::white);
                part.share = QRectF(0.0, 0.0, 1.0, 1.0);
            }
            return part;
        };
        const render::SheetProgress sheetProgress = [&](int sheet) {
            if (cancelled())
                return false;
            if (sheet > 0) {
                const auto finished = std::count_if(
                    laidOut.lastSheet.cbegin(), laidOut.lastSheet.cend(),
                    [sheet](const auto &entry) { return entry.second < sheet; });
                const auto &placements = layout.sheets[static_cast<size_t>(sheet)].placements;
                const int image = placements.empty() ? first : placements.front().image;
                progress(first + static_cast<int>(finished), paths[image]);
            }
            return true;
        };

        QString error;
        const bool written =
            document.output.isEmpty()
                ? render::renderLayout(*printer, layout, images, &error, sheetProgress)
                : render::exportPdf(document.output, layout, images, cmyk, &error,
                                    sheetProgress);
        if (report.cancelled)
            break;
        if (!written) {
            report.problems.push_back({document.output, error});
            continue;
        }
        if (!document.output.isEmpty())
            report.outputs << document.output;
        report.sheets += layout.sheetCount();
        for (const auto &entry : laidOut.lastSheet)
            report.images += missing.count(entry.first) ? 0 : 1;
    }
    if (!report.cancelled)
        progress(total, QString());
    return report;
}

} // namespace pk::batch
