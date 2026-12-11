// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/paper.h"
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

// Reads a length option; reports the error and returns nullopt if it is not a length.
std::optional<double> lengthValue(const QCommandLineParser &parser,
                                  const QCommandLineOption &option)
{
    const QString text = parser.value(option);
    const std::optional<double> value = bb::core::parseLength(text);
    if (!value)
        fail(QStringLiteral("invalid length for --%1: %2").arg(option.names().constLast(), text));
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
        fail(QStringLiteral("--%1 needs a whole number of sheets, 1 or more: %2")
                 .arg(option.names().constLast(), parser.value(option)));
        return std::nullopt;
    }
    return value;
}

// The format's key, or its size for custom paper: "A4", "100 × 150 mm".
QString paperName(const QString &text, QSizeF size)
{
    if (const bb::core::PaperFormat *format = bb::core::findPaperFormat(text))
        return QString::fromLatin1(format->key);
    return QStringLiteral("%1 × %2 mm")
        .arg(bb::core::ptToMm(size.width()), 0, 'f', 0)
        .arg(bb::core::ptToMm(size.height()), 0, 'f', 0);
}

std::optional<bb::core::OrientationMode> parseOrientation(const QString &text)
{
    if (text == u"auto")
        return bb::core::OrientationMode::Auto;
    if (text == u"portrait")
        return bb::core::OrientationMode::Portrait;
    if (text == u"landscape")
        return bb::core::OrientationMode::Landscape;
    return std::nullopt;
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
        "  poster   Split an image across several sheets and write a PDF.\n\n"
        "Size the poster with --width or --height, or let --columns and/or --rows\n"
        "make it as large as fits on that many sheets.\n\n"
        "Lengths take a unit: mm (default), cm, in or pt; a decimal comma works too."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("command"), QStringLiteral("Command to run."));
    parser.addPositionalArgument(QStringLiteral("image"), QStringLiteral("Source image."));

    const QCommandLineOption outputOption(
        {QStringLiteral("o"), QStringLiteral("output")},
        QStringLiteral("Output PDF (default: <image name>-poster.pdf in the current folder)."),
        QStringLiteral("file"));
    const QCommandLineOption paperOption(
        QStringLiteral("paper"),
        QStringLiteral("Sheet format: A0–A6, Letter, Legal, Tabloid, a photo size such as "
                       "10x15cm or 4x6in, or any WIDTHxHEIGHT (default A4)."),
        QStringLiteral("format"), QStringLiteral("A4"));
    const QCommandLineOption widthOption(
        QStringLiteral("width"),
        QStringLiteral("Poster width; the height follows the image aspect ratio."),
        QStringLiteral("length"));
    const QCommandLineOption heightOption(QStringLiteral("height"),
                                          QStringLiteral("Poster height, instead of --width."),
                                          QStringLiteral("length"));
    const QCommandLineOption columnsOption(
        QStringLiteral("columns"),
        QStringLiteral("Largest poster that fits this many sheets across."),
        QStringLiteral("count"));
    const QCommandLineOption rowsOption(
        QStringLiteral("rows"), QStringLiteral("Largest poster that fits this many sheets down."),
        QStringLiteral("count"));
    const QCommandLineOption overlapOption(
        QStringLiteral("overlap"), QStringLiteral("Overlap of neighbouring sheets (default 10mm)."),
        QStringLiteral("length"), QStringLiteral("10mm"));
    const QCommandLineOption marginOption(
        QStringLiteral("margin"),
        QStringLiteral("Sheet margin kept free for marks and the printer (default 10mm)."),
        QStringLiteral("length"), QStringLiteral("10mm"));
    const QCommandLineOption orientationOption(
        QStringLiteral("orientation"),
        QStringLiteral("portrait, landscape or auto (default): fewest sheets, or with "
                       "--columns/--rows the largest poster."),
        QStringLiteral("mode"), QStringLiteral("auto"));
    const QCommandLineOption noMarksOption(
        QStringLiteral("no-marks"), QStringLiteral("Leave out crop marks, guides and labels."));
    parser.addOptions({outputOption, paperOption, widthOption, heightOption, columnsOption,
                       rowsOption, overlapOption, marginOption, orientationOption,
                       noMarksOption});
    parser.process(app);

    const QStringList arguments = parser.positionalArguments();
    if (arguments.size() != 2 || arguments[0] != u"poster")
        return fail(QStringLiteral("usage: bleedbuddy-cli poster <image> "
                                   "(--width <length> | --columns <count>) [options]; "
                                   "see --help"));
    const QString imagePath = arguments[1];

    const QString paperText = parser.value(paperOption);
    const std::optional<QSizeF> paperSize = bb::core::parsePaperSize(paperText);
    if (!paperSize)
        return fail(QStringLiteral("unknown paper format: %1").arg(paperText));

    const auto orientation = parseOrientation(parser.value(orientationOption));
    if (!orientation)
        return fail(QStringLiteral("unknown orientation: %1").arg(parser.value(orientationOption)));

    const bool bySize = parser.isSet(widthOption) || parser.isSet(heightOption);
    const bool bySheets = parser.isSet(columnsOption) || parser.isSet(rowsOption);
    if (bySize == bySheets)
        return fail(QStringLiteral("give the poster size with --width or --height, "
                                   "or the sheets with --columns and/or --rows"));
    if (parser.isSet(widthOption) && parser.isSet(heightOption))
        return fail(QStringLiteral("give only one of --width and --height"));

    const auto overlap = lengthValue(parser, overlapOption);
    const auto margin = lengthValue(parser, marginOption);
    if (!overlap || !margin)
        return 1;
    std::optional<double> size;
    std::optional<int> columns = 0;
    std::optional<int> rows = 0;
    if (bySize) {
        size = lengthValue(parser, parser.isSet(widthOption) ? widthOption : heightOption);
        if (!size)
            return 1;
    } else {
        columns = countValue(parser, columnsOption);
        rows = countValue(parser, rowsOption);
        if (!columns || !rows)
            return 1;
    }

    QString error;
    const QImage image = bb::render::loadImage(imagePath, &error);
    if (image.isNull())
        return fail(QStringLiteral("cannot open %1: %2")
                        .arg(QDir::toNativeSeparators(imagePath), error));

    const double aspectRatio = static_cast<double>(image.width()) / image.height();
    bb::core::PosterSpec spec;
    spec.paperSize = *paperSize;
    spec.margins = QMarginsF(*margin, *margin, *margin, *margin);
    spec.overlap = *overlap;
    spec.orientation = *orientation;

    bb::core::PosterPlan plan;
    if (bySheets) {
        plan = bb::core::planPosterToFit(spec, aspectRatio, *columns, *rows);
    } else {
        spec.posterSize = parser.isSet(widthOption) ? QSizeF(*size, *size / aspectRatio)
                                                    : QSizeF(*size * aspectRatio, *size);
        plan = bb::core::planPoster(spec);
    }
    if (!plan.isValid())
        return fail(plan.error);

    const QString output = parser.isSet(outputOption)
                               ? parser.value(outputOption)
                               : QFileInfo(imagePath).completeBaseName() + "-poster.pdf";
    bb::core::MarkOptions marks;
    if (parser.isSet(noMarksOption))
        marks = {false, false, false};
    if (!bb::render::exportPdf(output, bb::core::posterLayout(plan, marks),
                               bb::render::singleImage(image), &error))
        return fail(QStringLiteral("cannot write %1: %2")
                        .arg(QDir::toNativeSeparators(output), error));

    const double dpi = image.width() / (plan.posterSize.width() / bb::core::kPointsPerInch);
    out() << QStringLiteral("%1 × %2 mm on %3 %4: %5 × %6 = %7 sheets, %8 dpi -> %9")
                 .arg(bb::core::ptToMm(plan.posterSize.width()), 0, 'f', 0)
                 .arg(bb::core::ptToMm(plan.posterSize.height()), 0, 'f', 0)
                 .arg(paperName(paperText, *paperSize),
                      plan.orientation == bb::core::Orientation::Portrait
                          ? QStringLiteral("portrait")
                          : QStringLiteral("landscape"))
                 .arg(plan.columns)
                 .arg(plan.rows)
                 .arg(plan.sheetCount())
                 .arg(dpi, 0, 'f', 0)
                 .arg(QDir::toNativeSeparators(output))
          << Qt::endl;

    const QString hint = bySize ? QStringLiteral("; --columns/--rows avoid that") : QString();
    if (plan.lastColumnUsage() < bb::core::kThinStripUsage) {
        const auto &tile = plan.tiles[static_cast<size_t>(plan.columns - 1)];
        out() << QStringLiteral("note: the last column is only %1 mm wide%2")
                     .arg(bb::core::ptToMm(tile.source.width()), 0, 'f', 0)
                     .arg(hint)
              << Qt::endl;
    }
    if (plan.lastRowUsage() < bb::core::kThinStripUsage) {
        out() << QStringLiteral("note: the last row is only %1 mm tall%2")
                     .arg(bb::core::ptToMm(plan.tiles.back().source.height()), 0, 'f', 0)
                     .arg(hint)
              << Qt::endl;
    }
    return 0;
}
