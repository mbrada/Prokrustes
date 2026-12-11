// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/adjust.h"
#include "core/paper.h"
#include "core/photo.h"
#include "core/poster.h"
#include "core/units.h"
#include "render/imageio.h"
#include "render/sheet_renderer.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTextStream>

#include <optional>

using namespace bb;

namespace {

QTextStream &out()
{
    static QTextStream stream(stdout);
    return stream;
}

int fail(const QString &message)
{
    QTextStream(stderr) << "bleedbuddy-cli: " << message << Qt::endl;
    return 1;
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
        QStringLiteral("Output PDF (default: <image name>-<command>.pdf in the current folder)."),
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
                       "largest print."),
        QStringLiteral("mode"), QStringLiteral("auto"));
    QCommandLineOption rotate = makeOption(
        QStringLiteral("rotate"),
        QStringLiteral("Turn the image clockwise first: 90, 180 or 270 (-90 works too)."),
        QStringLiteral("degrees"));
    QCommandLineOption crop = makeOption(
        QStringLiteral("crop"),
        QStringLiteral("Use only part of the (turned) image: x,y,width,height in percent, "
                       "e.g. 10,0,80,100."),
        QStringLiteral("x,y,w,h"));
    QCommandLineOption noMarks = makeOption(
        QStringLiteral("no-marks"), QStringLiteral("Leave out crop marks, guides and labels."));
    QCommandLineOption bleed = makeOption(
        QStringLiteral("bleed"),
        QStringLiteral("Picture past the cut on every side (posters: outer edges), e.g. 3mm "
                       "(default 0)."),
        QStringLiteral("length"), QStringLiteral("0"));
    QCommandLineOption registrationMarks = makeOption(
        QStringLiteral("registration-marks"),
        QStringLiteral("photo: add registration marks for a printing press."));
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
        QStringLiteral("poster: largest poster that fits this many sheets across."),
        QStringLiteral("count"));
    QCommandLineOption rows = makeOption(
        QStringLiteral("rows"),
        QStringLiteral("poster: largest poster that fits this many sheets down."),
        QStringLiteral("count"));
    QCommandLineOption overlap = makeOption(
        QStringLiteral("overlap"),
        QStringLiteral("poster: overlap of neighbouring sheets (default 10mm)."),
        QStringLiteral("length"), QStringLiteral("10mm"));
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
        QStringLiteral("align"), QStringLiteral("photo: centre (default) or top-left."),
        QStringLiteral("position"), QStringLiteral("centre"));

    QList<QCommandLineOption> all() const
    {
        return {output,  paper,  margin, orientation, rotate, crop, noMarks, bleed,
                width,   height, columns, rows,       overlap, size, fill,    align,
                registrationMarks};
    }
};

// Reads a length option; reports the error and returns nullopt if it is not a length.
std::optional<double> lengthValue(const QCommandLineParser &parser,
                                  const QCommandLineOption &option)
{
    const QString text = parser.value(option);
    const std::optional<double> value = core::parseLength(text);
    if (!value)
        fail(QStringLiteral("invalid length for %1: %2").arg(optionName(option), text));
    return value;
}

// Reads a sheet count: 0 when the option is not given, otherwise 1 or more.
std::optional<int> countValue(const QCommandLineParser &parser, const QCommandLineOption &option)
{
    if (!parser.isSet(option))
        return 0;
    bool ok = false;
    const int value = parser.value(option).toInt(&ok);
    if (!ok || value < 1) {
        fail(QStringLiteral("%1 needs a whole number of sheets, 1 or more: %2")
                 .arg(optionName(option), parser.value(option)));
        return std::nullopt;
    }
    return value;
}

// The format's key, or its size for custom paper: "A4", "100 × 150 mm".
QString paperName(const QString &text, QSizeF size)
{
    if (const core::PaperFormat *format = core::findPaperFormat(text))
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

std::optional<core::OrientationMode> parseOrientation(const QString &text)
{
    if (text == u"auto")
        return core::OrientationMode::Auto;
    if (text == u"portrait")
        return core::OrientationMode::Portrait;
    if (text == u"landscape")
        return core::OrientationMode::Landscape;
    return std::nullopt;
}

// Everything both commands share, read and checked.
struct Job
{
    QString imagePath;
    QImage image;
    core::ImageAdjust adjust;
    QSizeF adjustedPixels; // image size after the adjustment
    QString paperText;
    QSizeF paperSize;
    QMarginsF margins;
    core::OrientationMode orientation = core::OrientationMode::Auto;
    core::MarkOptions marks;
    double bleed = 0.0;
    QString output;

    double aspectRatio() const { return adjustedPixels.width() / adjustedPixels.height(); }
};

// Reads the shared options and the image; nullopt after reporting an error.
std::optional<Job> readJob(const QCommandLineParser &parser, const Options &options,
                           const QString &command, const QString &imagePath)
{
    Job job;
    job.imagePath = imagePath;
    job.paperText = parser.value(options.paper);
    const std::optional<QSizeF> paperSize = core::parsePaperSize(job.paperText);
    if (!paperSize) {
        fail(QStringLiteral("unknown paper format: %1").arg(job.paperText));
        return std::nullopt;
    }
    job.paperSize = *paperSize;

    const auto orientation = parseOrientation(parser.value(options.orientation));
    if (!orientation) {
        fail(QStringLiteral("unknown orientation: %1").arg(parser.value(options.orientation)));
        return std::nullopt;
    }
    job.orientation = *orientation;

    const auto margin = lengthValue(parser, options.margin);
    if (!margin)
        return std::nullopt;
    job.margins = QMarginsF(*margin, *margin, *margin, *margin);

    if (parser.isSet(options.rotate)) {
        bool ok = false;
        const int degrees = parser.value(options.rotate).toInt(&ok);
        if (!ok || degrees % 90 != 0) {
            fail(QStringLiteral("--rotate takes 90, 180 or 270: %1")
                     .arg(parser.value(options.rotate)));
            return std::nullopt;
        }
        job.adjust.quarterTurns = core::normalizedTurns(degrees / 90);
    }
    if (parser.isSet(options.crop)) {
        const std::optional<QRectF> crop = core::parseCropPercent(parser.value(options.crop));
        if (!crop) {
            fail(QStringLiteral("--crop needs x,y,width,height in percent inside the image: %1")
                     .arg(parser.value(options.crop)));
            return std::nullopt;
        }
        job.adjust.crop = *crop;
    }
    const auto bleed = lengthValue(parser, options.bleed);
    if (!bleed)
        return std::nullopt;
    job.bleed = *bleed;
    job.marks.registrationMarks = parser.isSet(options.registrationMarks);
    if (parser.isSet(options.noMarks))
        job.marks = core::MarkOptions::none();

    job.output = parser.isSet(options.output)
                     ? parser.value(options.output)
                     : QFileInfo(imagePath).completeBaseName() + u'-' + command + ".pdf";

    QString error;
    job.image = render::loadImage(imagePath, &error);
    if (job.image.isNull()) {
        fail(QStringLiteral("cannot open %1: %2").arg(QDir::toNativeSeparators(imagePath), error));
        return std::nullopt;
    }
    job.adjustedPixels = core::adjustedSize(QSizeF(job.image.size()), job.adjust);
    return job;
}

bool write(const Job &job, const core::Layout &layout)
{
    QString error;
    if (!render::exportPdf(job.output, layout, render::singleImage(job.image), &error)) {
        fail(QStringLiteral("cannot write %1: %2")
                 .arg(QDir::toNativeSeparators(job.output), error));
        return false;
    }
    return true;
}

int runPoster(const QCommandLineParser &parser, const Options &options, const Job &job)
{
    const bool bySize = parser.isSet(options.width) || parser.isSet(options.height);
    const bool bySheets = parser.isSet(options.columns) || parser.isSet(options.rows);
    if (bySize == bySheets)
        return fail(QStringLiteral("give the poster size with --width or --height, "
                                   "or the sheets with --columns and/or --rows"));
    if (parser.isSet(options.width) && parser.isSet(options.height))
        return fail(QStringLiteral("give only one of --width and --height"));

    const auto overlap = lengthValue(parser, options.overlap);
    if (!overlap)
        return 1;
    core::PosterSpec spec;
    spec.paperSize = job.paperSize;
    spec.margins = job.margins;
    spec.overlap = *overlap;
    spec.orientation = job.orientation;
    spec.bleed = job.bleed;

    const double aspectRatio = job.aspectRatio();
    core::PosterPlan plan;
    if (bySheets) {
        const std::optional<int> columns = countValue(parser, options.columns);
        const std::optional<int> rows = countValue(parser, options.rows);
        if (!columns || !rows)
            return 1;
        plan = core::planPosterToFit(spec, aspectRatio, *columns, *rows);
    } else {
        const bool byWidth = parser.isSet(options.width);
        const std::optional<double> size =
            lengthValue(parser, byWidth ? options.width : options.height);
        if (!size)
            return 1;
        spec.posterSize = byWidth ? QSizeF(*size, *size / aspectRatio)
                                  : QSizeF(*size * aspectRatio, *size);
        plan = core::planPoster(spec);
    }
    if (!plan.isValid())
        return fail(plan.error);
    if (!write(job, core::posterLayout(plan, job.marks, job.adjust)))
        return 1;

    const double inches = plan.posterSize.width() / core::kPointsPerInch;
    const double dpi = job.adjustedPixels.width() / inches;
    out() << QStringLiteral("%1 × %2 mm on %3 %4: %5 × %6 = %7 sheets, %8 dpi -> %9")
                 .arg(core::ptToMm(plan.posterSize.width()), 0, 'f', 0)
                 .arg(core::ptToMm(plan.posterSize.height()), 0, 'f', 0)
                 .arg(paperName(job.paperText, job.paperSize), orientationName(plan.orientation))
                 .arg(plan.columns)
                 .arg(plan.rows)
                 .arg(plan.sheetCount())
                 .arg(dpi, 0, 'f', 0)
                 .arg(QDir::toNativeSeparators(job.output))
          << Qt::endl;

    const QString hint = bySize ? QStringLiteral("; --columns/--rows avoid that") : QString();
    if (plan.lastColumnUsage() < core::kThinStripUsage) {
        const auto &tile = plan.tiles[static_cast<size_t>(plan.columns - 1)];
        out() << QStringLiteral("note: the last column is only %1 mm wide%2")
                     .arg(core::ptToMm(tile.source.width()), 0, 'f', 0)
                     .arg(hint)
              << Qt::endl;
    }
    if (plan.lastRowUsage() < core::kThinStripUsage) {
        out() << QStringLiteral("note: the last row is only %1 mm tall%2")
                     .arg(core::ptToMm(plan.tiles.back().source.height()), 0, 'f', 0)
                     .arg(hint)
              << Qt::endl;
    }
    return 0;
}

int runPhoto(const QCommandLineParser &parser, const Options &options, const Job &job)
{
    if (parser.isSet(options.size) && parser.isSet(options.fill))
        return fail(QStringLiteral("give only one of --size and --fill"));

    core::PhotoSpec spec;
    spec.paperSize = job.paperSize;
    spec.margins = job.margins;
    spec.orientation = job.orientation;
    spec.bleed = job.bleed;
    if (parser.isSet(options.size)) {
        const std::optional<QSizeF> size = core::parsePaperSize(parser.value(options.size));
        if (!size)
            return fail(QStringLiteral("--size needs WIDTHxHEIGHT, e.g. 100x150mm: %1")
                            .arg(parser.value(options.size)));
        spec.sizing = core::PhotoSizing::Exact;
        spec.exactSize = *size;
    } else if (parser.isSet(options.fill)) {
        spec.sizing = core::PhotoSizing::FillPage;
    }
    const QString align = parser.value(options.align);
    if (align == u"top-left")
        spec.alignment = Qt::AlignTop | Qt::AlignLeft;
    else if (align != u"centre" && align != u"center")
        return fail(QStringLiteral("--align takes centre or top-left: %1").arg(align));

    const core::PhotoPlan plan = core::planPhoto(spec, job.aspectRatio());
    if (!plan.isValid())
        return fail(plan.error);
    if (!write(job, core::photoLayout(plan, job.marks, job.adjust)))
        return 1;

    const double shownPixels = job.adjustedPixels.width() * plan.share.width();
    const double dpi = shownPixels / (plan.frame.width() / core::kPointsPerInch);
    out() << QStringLiteral("%1 × %2 mm on %3 %4, %5 dpi -> %6")
                 .arg(core::ptToMm(plan.frame.width()), 0, 'f', 0)
                 .arg(core::ptToMm(plan.frame.height()), 0, 'f', 0)
                 .arg(paperName(job.paperText, job.paperSize), orientationName(plan.orientation))
                 .arg(dpi, 0, 'f', 0)
                 .arg(QDir::toNativeSeparators(job.output))
          << Qt::endl;
    const double cut = 1.0 - plan.share.width() * plan.share.height();
    if (cut > 0.005)
        out() << QStringLiteral("note: %1 % of the image is cut off to fill the frame")
                     .arg(100.0 * cut, 0, 'f', 0)
              << Qt::endl;
    return 0;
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
    QGuiApplication::setApplicationName(QStringLiteral("bleedbuddy-cli"));
    QGuiApplication::setApplicationVersion(QStringLiteral(BLEEDBUDDY_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "BleedBuddy on the command line.\n\n"
        "Commands:\n"
        "  poster   Split an image across several sheets and write a PDF.\n"
        "           Size it with --width or --height, or let --columns and/or --rows\n"
        "           make it as large as fits on that many sheets.\n"
        "  photo    Print an image on one sheet: as large as fits, filling the sheet\n"
        "           (--fill) or at an exact size (--size).\n\n"
        "Options marked poster: or photo: belong to that command only.\n"
        "Lengths take a unit: mm (default), cm, in or pt; a decimal comma works too."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("command"),
                                 QStringLiteral("poster or photo."));
    parser.addPositionalArgument(QStringLiteral("image"), QStringLiteral("Source image."));

    const Options options;
    parser.addOptions(options.all());
    parser.process(app);

    const QStringList arguments = parser.positionalArguments();
    const QString command = arguments.value(0);
    if (arguments.size() != 2 || (command != u"poster" && command != u"photo"))
        return fail(QStringLiteral("usage: bleedbuddy-cli (poster | photo) <image> [options]; "
                                   "see --help"));

    // Options of the other command are a mistake, not something to ignore.
    const QList<QCommandLineOption> posterOnly = {options.width, options.height, options.columns,
                                                  options.rows, options.overlap};
    const QList<QCommandLineOption> photoOnly = {options.size, options.fill, options.align,
                                                 options.registrationMarks};
    for (const QCommandLineOption &option : command == u"poster" ? photoOnly : posterOnly) {
        if (parser.isSet(option))
            return fail(QStringLiteral("%1 does not apply to %2").arg(optionName(option), command));
    }

    const std::optional<Job> job = readJob(parser, options, command, arguments[1]);
    if (!job)
        return 1;
    return command == u"poster" ? runPoster(parser, options, *job)
                                : runPhoto(parser, options, *job);
}
