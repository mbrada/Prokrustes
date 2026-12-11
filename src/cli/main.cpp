#include "core/paper.h"
#include "core/poster.h"
#include "core/units.h"
#include "render/imageio.h"
#include "render/poster_renderer.h"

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
        QStringLiteral("Sheet format: A0–A6, Letter, Legal or Tabloid (default A4)."),
        QStringLiteral("format"), QStringLiteral("A4"));
    const QCommandLineOption widthOption(
        QStringLiteral("width"),
        QStringLiteral("Poster width; the height follows the image aspect ratio."),
        QStringLiteral("length"));
    const QCommandLineOption heightOption(QStringLiteral("height"),
                                          QStringLiteral("Poster height, instead of --width."),
                                          QStringLiteral("length"));
    const QCommandLineOption overlapOption(
        QStringLiteral("overlap"), QStringLiteral("Overlap of neighbouring sheets (default 10mm)."),
        QStringLiteral("length"), QStringLiteral("10mm"));
    const QCommandLineOption marginOption(
        QStringLiteral("margin"),
        QStringLiteral("Sheet margin kept free for marks and the printer (default 10mm)."),
        QStringLiteral("length"), QStringLiteral("10mm"));
    const QCommandLineOption orientationOption(
        QStringLiteral("orientation"),
        QStringLiteral("auto (fewest sheets, default), portrait or landscape."),
        QStringLiteral("mode"), QStringLiteral("auto"));
    const QCommandLineOption noMarksOption(
        QStringLiteral("no-marks"), QStringLiteral("Leave out crop marks, guides and labels."));
    parser.addOptions({outputOption, paperOption, widthOption, heightOption, overlapOption,
                       marginOption, orientationOption, noMarksOption});
    parser.process(app);

    const QStringList arguments = parser.positionalArguments();
    if (arguments.size() != 2 || arguments[0] != u"poster")
        return fail(QStringLiteral("usage: bleedbuddy-cli poster <image> --width <length> "
                                   "[options]; see --help"));
    const QString imagePath = arguments[1];

    const bb::core::PaperFormat *paper = bb::core::findPaperFormat(parser.value(paperOption));
    if (!paper)
        return fail(QStringLiteral("unknown paper format: %1").arg(parser.value(paperOption)));

    const auto orientation = parseOrientation(parser.value(orientationOption));
    if (!orientation)
        return fail(QStringLiteral("unknown orientation: %1").arg(parser.value(orientationOption)));

    if (parser.isSet(widthOption) == parser.isSet(heightOption))
        return fail(QStringLiteral("give exactly one of --width and --height"));
    const QCommandLineOption &sizeOption = parser.isSet(widthOption) ? widthOption : heightOption;

    double lengths[3] = {};
    const QCommandLineOption *lengthOptions[3] = {&sizeOption, &overlapOption, &marginOption};
    for (int i = 0; i < 3; ++i) {
        const QString text = parser.value(*lengthOptions[i]);
        const auto value = bb::core::parseLength(text);
        if (!value)
            return fail(QStringLiteral("invalid length for --%1: %2")
                            .arg(lengthOptions[i]->names().constLast(), text));
        lengths[i] = *value;
    }
    const auto [size, overlap, margin] = lengths;

    QString error;
    const QImage image = bb::render::loadImage(imagePath, &error);
    if (image.isNull())
        return fail(QStringLiteral("cannot open %1: %2")
                        .arg(QDir::toNativeSeparators(imagePath), error));

    const double aspect = static_cast<double>(image.height()) / image.width();
    bb::core::PosterSpec spec;
    spec.posterSize = parser.isSet(widthOption) ? QSizeF(size, size * aspect)
                                                : QSizeF(size / aspect, size);
    spec.paperSize = paper->sizePt();
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.overlap = overlap;
    spec.orientation = *orientation;

    const bb::core::PosterPlan plan = bb::core::planPoster(spec);
    if (!plan.isValid())
        return fail(plan.error);

    const QString output = parser.isSet(outputOption)
                               ? parser.value(outputOption)
                               : QFileInfo(imagePath).completeBaseName() + "-poster.pdf";
    bb::render::PosterRenderOptions options;
    if (parser.isSet(noMarksOption))
        options = {false, false, false};
    if (!bb::render::exportPosterPdf(output, image, plan, options, &error))
        return fail(QStringLiteral("cannot write %1: %2")
                        .arg(QDir::toNativeSeparators(output), error));

    const double dpi = image.width() / (plan.posterSize.width() / bb::core::kPointsPerInch);
    out() << QStringLiteral("%1 × %2 mm on %3 %4: %5 × %6 = %7 sheets, %8 dpi -> %9")
                 .arg(bb::core::ptToMm(plan.posterSize.width()), 0, 'f', 0)
                 .arg(bb::core::ptToMm(plan.posterSize.height()), 0, 'f', 0)
                 .arg(QString::fromLatin1(paper->key),
                      plan.orientation == bb::core::Orientation::Portrait
                          ? QStringLiteral("portrait")
                          : QStringLiteral("landscape"))
                 .arg(plan.columns)
                 .arg(plan.rows)
                 .arg(plan.sheetCount())
                 .arg(dpi, 0, 'f', 0)
                 .arg(QDir::toNativeSeparators(output))
          << Qt::endl;
    return 0;
}
