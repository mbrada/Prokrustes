// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/ink.h"
#include "core/units.h"
#include "render/colour.h"
#include "render/ink.h"
#include "render/printimages.h"

#include <QColorSpace>
#include <QFile>
#include <QImageWriter>
#include <QTemporaryDir>
#include <QTest>

#include <array>
#include <cstdlib>
#include <thread>

using namespace pk;
using render::ColourConverter;
using render::CmykSettings;
using core::RenderingIntent;

namespace {

using Cmyk = std::array<int, 4>;

QImage solid(QColor colour, QImage::Format format = QImage::Format_RGB32)
{
    QImage image(4, 4, format);
    image.fill(colour);
    return image;
}

Cmyk cmykAt(const QImage &image, int x = 0, int y = 0)
{
    const uchar *pixel = image.constScanLine(y) + 4 * x;
    return {pixel[0], pixel[1], pixel[2], pixel[3]};
}

Cmyk toCmyk(QColor colour, const CmykSettings &settings = {})
{
    const QImage converted = ColourConverter(settings).toCmyk(solid(colour));
    return cmykAt(converted);
}

int largestDifference(const Cmyk &a, const Cmyk &b)
{
    int largest = 0;
    for (size_t i = 0; i < a.size(); ++i)
        largest = std::max(largest, std::abs(a[i] - b[i]));
    return largest;
}

int largestDifference(QRgb a, QRgb b)
{
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)),
                     std::abs(qBlue(a) - qBlue(b))});
}

const render::OutputProfile &uncoated()
{
    return render::builtInProfiles().at(1);
}

QImage cmykImage(Cmyk values, const QColorSpace &space = {})
{
    QImage image(4, 4, QImage::Format_CMYK8888);
    for (int y = 0; y < image.height(); ++y) {
        uchar *pixel = image.scanLine(y);
        for (int x = 0; x < image.width(); ++x, pixel += 4) {
            for (int i = 0; i < 4; ++i)
                pixel[i] = static_cast<uchar>(values[static_cast<size_t>(i)]);
        }
    }
    if (space.isValid())
        image.setColorSpace(space);
    return image;
}

// The ink of a CMYK pixel, in percent.
double inkOf(const Cmyk &pixel)
{
    return (pixel[0] + pixel[1] + pixel[2] + pixel[3]) * 100.0 / 255.0;
}

// The most ink of any pixel of a CMYK picture, in percent.
double mostInk(const QImage &cmyk)
{
    double most = 0.0;
    for (int y = 0; y < cmyk.height(); ++y) {
        for (int x = 0; x < cmyk.width(); ++x)
            most = std::max(most, inkOf(cmykAt(cmyk, x, y)));
    }
    return most;
}

// A CMYK picture of `size` in `background`, with `block` (in pixels) in `ink`.
QImage cmykPicture(QSize size, Cmyk background, const QRect &block = {},
                   Cmyk ink = {255, 255, 255, 255})
{
    QImage image(size, QImage::Format_CMYK8888);
    for (int y = 0; y < image.height(); ++y) {
        uchar *pixel = image.scanLine(y);
        for (int x = 0; x < image.width(); ++x, pixel += 4) {
            const Cmyk &values = block.contains(x, y) ? ink : background;
            for (int i = 0; i < 4; ++i)
                pixel[i] = static_cast<uchar>(values[static_cast<size_t>(i)]);
        }
    }
    return image;
}

// A layout of the pictures 0 to count - 1, each whole in a trim of `side` millimetres.
core::Layout picturesLayout(int count, double side)
{
    core::Layout layout;
    core::Sheet sheet;
    sheet.size = QSizeF(core::mmToPt(1000.0), core::mmToPt(1000.0));
    for (int i = 0; i < count; ++i) {
        core::Placement placement;
        placement.image = i;
        placement.source = QRectF(0, 0, 1, 1);
        placement.trim = QRectF(0, 0, core::mmToPt(side), core::mmToPt(side * 0.6));
        sheet.placements.push_back(placement);
    }
    layout.sheets.push_back(sheet);
    return layout;
}

} // namespace

class TestColour : public QObject
{
    Q_OBJECT

private slots:
    void builtInProfiles();
    void readsProfileFiles();
    void refusesOtherProfiles();
    void findsProfiles();
    void convertsToCmyk();
    void convertsColours();
    void intentAndBlackPointMatter();
    void laysTransparencyOnPaper();
    void usesTheImagesProfile();
    void convertsGreyImages();
    void keepsCmykWithoutProfile();
    void convertsBetweenCmykProfiles();
    void convertsInSeveralThreads();
    void proofs();
    void marksColoursOutOfGamut();
    void printImagesConvert();
    void profilesKnowTheirInkLimit();
    void convertedPicturesKeepWithinTheLimit();
    void picturesThatPassUnchanged();
    void reducesInk();
    void measuresInk();
    void isolatedPixelsDoNotCount();
    void loadsInkSamples();
    void printImagesReduceInk();
};

void TestColour::builtInProfiles()
{
    const std::vector<render::OutputProfile> &profiles = render::builtInProfiles();
    QCOMPARE(profiles.size(), size_t(2));

    const render::OutputProfile &coated = render::defaultOutputProfile();
    QCOMPARE(coated.key, QStringLiteral("fogra39"));
    QCOMPARE(coated.identifier, QStringLiteral("FOGRA39"));
    QCOMPARE(coated.registry, QStringLiteral("http://www.color.org"));
    QCOMPARE(coated.description, QStringLiteral("ISO Coated v2 (basICColor)"));
    QCOMPARE(coated.displayName(), QStringLiteral("ISO Coated v2 (FOGRA39)"));
    QVERIFY(coated.isBuiltIn());
    QVERIFY(coated.path.isEmpty());

    QCOMPARE(uncoated().key, QStringLiteral("fogra47"));
    QCOMPARE(uncoated().identifier, QStringLiteral("FOGRA47"));
    QCOMPARE(uncoated().description, QStringLiteral("PSO Uncoated ISO12647 (basICColor)"));

    for (const render::OutputProfile &profile : profiles) {
        QVERIFY(!profile.condition.isEmpty());
        const QColorSpace space = QColorSpace::fromIccProfile(profile.icc);
        QVERIFY(space.isValid());
        QCOMPARE(space.colorModel(), QColorSpace::ColorModel::Cmyk);
    }
}

void TestColour::readsProfileFiles()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("shop.icc"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(uncoated().icc);
    file.close();

    QString error;
    const std::optional<render::OutputProfile> profile = render::readOutputProfile(path, &error);
    QVERIFY2(profile, qPrintable(error));
    QCOMPARE(profile->icc, uncoated().icc);
    QCOMPARE(profile->path, path);
    QVERIFY(!profile->isBuiltIn());
    QCOMPARE(profile->description, QStringLiteral("PSO Uncoated ISO12647 (basICColor)"));
    // Without a registered identifier the output intent names the profile.
    QCOMPARE(profile->identifier, profile->description);
    QCOMPARE(profile->condition, profile->description);
    QVERIFY(profile->registry.isEmpty());
    QCOMPARE(profile->displayName(), profile->description);
}

void TestColour::refusesOtherProfiles()
{
    QTemporaryDir dir;
    const auto write = [&](const QString &name, const QByteArray &data) {
        const QString path = dir.filePath(name);
        QFile file(path);
        if (file.open(QIODevice::WriteOnly))
            file.write(data);
        return path;
    };
    QString error;
    QVERIFY(!render::readOutputProfile(
        write(QStringLiteral("srgb.icc"), QColorSpace(QColorSpace::SRgb).iccProfile()), &error));
    QCOMPARE(error, QStringLiteral("This is not a CMYK printer profile."));
    QVERIFY(!render::readOutputProfile(write(QStringLiteral("text.icc"), "not a profile"), &error));
    QCOMPARE(error, QStringLiteral("This is not a colour profile."));
    QVERIFY(!render::readOutputProfile(dir.filePath(QStringLiteral("missing.icc")), &error));
    QVERIFY(error.startsWith(QStringLiteral("The profile cannot be read")));
}

void TestColour::findsProfiles()
{
    QString error;
    std::optional<render::OutputProfile> found =
        render::findOutputProfile(QStringLiteral("FOGRA47"));
    QVERIFY(found);
    QCOMPARE(found->key, QStringLiteral("fogra47"));

    QVERIFY(!render::findOutputProfile(QStringLiteral("glossy"), &error));
    QCOMPARE(error, QStringLiteral("There is no profile “glossy”: give fogra39, fogra47 or a "
                                   "profile file."));

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("coated.icc"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(render::defaultOutputProfile().icc);
    file.close();
    found = render::findOutputProfile(path, &error);
    QVERIFY2(found, qPrintable(error));
    QCOMPARE(found->path, path);
}

void TestColour::convertsToCmyk()
{
    const ColourConverter converter{CmykSettings{}};
    QVERIFY(converter.isValid());
    QCOMPARE(converter.settings().intent, RenderingIntent::RelativeColorimetric);
    QVERIFY(converter.settings().blackPointCompensation);

    const QImage converted = converter.toCmyk(solid(Qt::red));
    QCOMPARE(converted.format(), QImage::Format_CMYK8888);
    QCOMPARE(converted.size(), QSize(4, 4));
    // Without a colour space, so the PDF writer does not embed the profile in it.
    QVERIFY(!converted.colorSpace().isValid());
    QCOMPARE(converter.toCmyk(converted).constBits(), converted.constBits());

    // Paper white needs no ink.
    QVERIFY(largestDifference(toCmyk(Qt::white), Cmyk{0, 0, 0, 0}) <= 1);
    // Red is magenta and yellow.
    const Cmyk red = cmykAt(converted);
    QVERIFY(red[0] < 30);
    QVERIFY(red[1] > 200);
    QVERIFY(red[2] > 200);
    // Black is rich black within the profile's total ink limit of 330 %.
    const Cmyk black = toCmyk(Qt::black);
    QVERIFY(black[3] > 200);
    QVERIFY(black[0] > 100);
    QVERIFY(black[0] + black[1] + black[2] + black[3] <= 330 * 255 / 100 + 4);

    QVERIFY(ColourConverter().toCmyk(solid(Qt::red)).isNull());
    QVERIFY(converter.toCmyk(QImage()).isNull());
}

void TestColour::convertsColours()
{
    // A colour of text as the pictures convert: the same inks as a picture of it.
    const ColourConverter converter{CmykSettings{}};
    const QColor navy(0x1d, 0x4e, 0x89);
    const QColor cmyk = converter.toCmyk(navy);
    QCOMPARE(cmyk.spec(), QColor::Cmyk);
    const Cmyk picture = cmykAt(converter.toCmyk(solid(navy)));
    QVERIFY(largestDifference(Cmyk{cmyk.cyan(), cmyk.magenta(), cmyk.yellow(), cmyk.black()},
                              picture)
            <= 1);
    QVERIFY(cmyk.cyan() > 150);
    // An invalid converter, for RGB, leaves it as it is.
    QCOMPARE(ColourConverter().toCmyk(navy), navy);
    QVERIFY(!converter.toCmyk(QColor()).isValid());
}

void TestColour::intentAndBlackPointMatter()
{
    CmykSettings perceptual;
    perceptual.intent = RenderingIntent::Perceptual;
    const QColor blue(0, 0, 255);
    QVERIFY(largestDifference(toCmyk(blue), toCmyk(blue, perceptual)) > 2);

    CmykSettings withoutBlackPoint;
    withoutBlackPoint.blackPointCompensation = false;
    const QColor darkGrey(30, 30, 30);
    QVERIFY(largestDifference(toCmyk(darkGrey), toCmyk(darkGrey, withoutBlackPoint)) > 2);

    CmykSettings onUncoated;
    onUncoated.profile = uncoated();
    const QColor brick(200, 60, 40);
    QVERIFY(largestDifference(toCmyk(brick), toCmyk(brick, onUncoated)) > 2);
}

void TestColour::laysTransparencyOnPaper()
{
    QImage image(4, 4, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    image.setPixel(1, 1, qRgba(0, 0, 0, 255));
    const QImage converted = ColourConverter(CmykSettings{}).toCmyk(image);
    QVERIFY(largestDifference(cmykAt(converted, 0, 0), Cmyk{0, 0, 0, 0}) <= 1);
    QCOMPARE(cmykAt(converted, 1, 1), toCmyk(Qt::black));
}

void TestColour::usesTheImagesProfile()
{
    const QColor colour(100, 180, 100);
    QImage adobe = solid(colour);
    adobe.setColorSpace(QColorSpace(QColorSpace::AdobeRgb));
    const ColourConverter converter{CmykSettings{}};
    QVERIFY(largestDifference(cmykAt(converter.toCmyk(adobe)), toCmyk(colour)) > 5);

    // An image tagged sRGB converts like one without a profile.
    QImage srgb = solid(colour);
    srgb.setColorSpace(QColorSpace(QColorSpace::SRgb));
    QCOMPARE(cmykAt(converter.toCmyk(srgb)), toCmyk(colour));
}

void TestColour::convertsGreyImages()
{
    const ColourConverter converter{CmykSettings{}};
    QImage grey(4, 4, QImage::Format_Grayscale8);
    grey.fill(128);
    // Without a profile, and with an sRGB grey one, grey converts as sRGB grey does.
    QVERIFY(largestDifference(cmykAt(converter.toCmyk(grey)), toCmyk(QColor(128, 128, 128))) <= 2);
    grey.setColorSpace(QColorSpace(QPointF(0.3127, 0.3290), QColorSpace::TransferFunction::SRgb));
    QVERIFY(grey.colorSpace().isValid());
    QVERIFY(largestDifference(cmykAt(converter.toCmyk(grey)), toCmyk(QColor(128, 128, 128))) <= 2);
}

void TestColour::keepsCmykWithoutProfile()
{
    const QImage image = cmykImage({10, 20, 30, 40});
    const QImage converted = ColourConverter(CmykSettings{}).toCmyk(image);
    QCOMPARE(converted.format(), QImage::Format_CMYK8888);
    QCOMPARE(cmykAt(converted), (Cmyk{10, 20, 30, 40}));
}

void TestColour::convertsBetweenCmykProfiles()
{
    const ColourConverter converter{CmykSettings{}};
    const Cmyk values{20, 60, 70, 10};
    const QImage same =
        cmykImage(values, QColorSpace::fromIccProfile(render::defaultOutputProfile().icc));
    QCOMPARE(cmykAt(converter.toCmyk(same)), values);
    const QImage other = cmykImage(values, QColorSpace::fromIccProfile(uncoated().icc));
    QVERIFY(largestDifference(cmykAt(converter.toCmyk(other)), values) > 2);
}

void TestColour::convertsInSeveralThreads()
{
    QImage gradient(300, 200, QImage::Format_RGB32);
    for (int y = 0; y < gradient.height(); ++y) {
        for (int x = 0; x < gradient.width(); ++x)
            gradient.setPixel(x, y, qRgb(x % 256, y, (x * y) % 256));
    }
    const ColourConverter converter{CmykSettings{}};
    const QImage expected = converter.toCmyk(gradient);
    std::array<QImage, 4> results;
    std::vector<std::thread> threads;
    for (QImage &result : results) {
        threads.emplace_back([&converter, &gradient, &result] {
            for (int i = 0; i < 5; ++i)
                result = converter.toCmyk(gradient);
        });
    }
    for (std::thread &thread : threads)
        thread.join();
    for (const QImage &result : results)
        QCOMPARE(result, expected);
}

void TestColour::proofs()
{
    const ColourConverter converter{CmykSettings{}};
    const QImage proofed = converter.proof(solid(Qt::white));
    QCOMPARE(proofed.format(), QImage::Format_RGB32);
    QCOMPARE(proofed.size(), QSize(4, 4));
    QCOMPARE(qAlpha(proofed.pixel(0, 0)), 255);
    QVERIFY(largestDifference(proofed.pixel(0, 0), qRgb(255, 255, 255)) <= 2);

    // Saturated screen blue cannot be printed: the proof shows a duller one.
    const QRgb blue = converter.proof(solid(QColor(0, 0, 255))).pixel(0, 0);
    QVERIFY(largestDifference(blue, qRgb(0, 0, 255)) > 10);
    // Mid grey prints as it is.
    QVERIFY(largestDifference(converter.proof(solid(QColor(128, 128, 128))).pixel(0, 0),
                              qRgb(128, 128, 128))
            <= 6);
    // CMYK pictures show as they print as well.
    QVERIFY(largestDifference(converter.proof(cmykImage({0, 0, 0, 0})).pixel(0, 0),
                              qRgb(255, 255, 255))
            <= 2);
    QVERIFY(ColourConverter().proof(solid(Qt::white)).isNull());
}

void TestColour::marksColoursOutOfGamut()
{
    const ColourConverter converter{CmykSettings{}};
    QCOMPARE(converter.proof(solid(QColor(0, 0, 255)), true).pixel(0, 0),
             render::kGamutWarningColour);
    QVERIFY(converter.proof(solid(QColor(128, 128, 128)), true).pixel(0, 0)
            != render::kGamutWarningColour);
    QVERIFY(converter.proof(solid(QColor(0, 0, 255)), false).pixel(0, 0)
            != render::kGamutWarningColour);
}

void TestColour::printImagesConvert()
{
    const QString sample = QFINDTESTDATA("data/sample.png");
    QVERIFY(!sample.isEmpty());
    core::Layout layout;
    core::Sheet sheet;
    sheet.size = QSizeF(595, 842);
    core::Placement placement;
    placement.source = QRectF(0, 0, 1, 1);
    placement.trim = QRectF(10, 10, 300, 200);
    sheet.placements.push_back(placement);
    layout.sheets.push_back(sheet);

    const ColourConverter converter{CmykSettings{}};
    int conversions = 0;
    const render::PartSource images = render::printImages(
        {sample}, layout, 300, 2, [&](const QImage &image, int) {
            ++conversions;
            return converter.toCmyk(image);
        });
    QCOMPARE(images(placement).image.format(), QImage::Format_CMYK8888);
    QCOMPARE(images(placement).image.format(), QImage::Format_CMYK8888);
    // The cache keeps the converted image.
    QCOMPARE(conversions, 1);
    core::Placement other = placement;
    other.image = 1;
    QVERIFY(images(other).image.isNull());
}

void TestColour::profilesKnowTheirInkLimit()
{
    QCOMPARE(render::defaultOutputProfile().inkLimit, 330);
    QCOMPARE(uncoated().inkLimit, 300);
    // A profile from a file the same.
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("uncoated.icc"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(uncoated().icc);
    file.close();
    const std::optional<render::OutputProfile> profile = render::readOutputProfile(path);
    QVERIFY(profile);
    QCOMPARE(profile->inkLimit, 300);
    // The settings' own limit, or the profile's.
    core::ColourSettings colour;
    QCOMPARE(render::inkLimit(colour, uncoated()), 300);
    colour.inkLimit = 280;
    QCOMPARE(render::inkLimit(colour, uncoated()), 280);
}

void TestColour::convertedPicturesKeepWithinTheLimit()
{
    // Screen colours from black to white, the darkest ones the heaviest in ink.
    QImage colours(64, 64, QImage::Format_RGB32);
    for (int y = 0; y < colours.height(); ++y) {
        for (int x = 0; x < colours.width(); ++x)
            colours.setPixel(x, y, qRgb((x % 8) * 36, (x / 8) * 36, y * 4));
    }
    colours.setPixel(0, 0, qRgb(0, 0, 0));
    for (const render::OutputProfile &profile : render::builtInProfiles()) {
        for (RenderingIntent intent :
             {RenderingIntent::Perceptual, RenderingIntent::RelativeColorimetric,
              RenderingIntent::Saturation, RenderingIntent::AbsoluteColorimetric}) {
            for (bool blackPoint : {true, false}) {
                const ColourConverter converter(CmykSettings{profile, intent, blackPoint});
                const QImage converted = converter.toCmyk(colours);
                const double most = mostInk(converted);
                QVERIFY2(!core::isOverInkLimit(most, profile.inkLimit),
                         qPrintable(QStringLiteral("%1: %2 %").arg(profile.key).arg(most)));
                // Black is heavy, but no heavier.
                QVERIFY(inkOf(cmykAt(converted)) > profile.inkLimit - 50);
            }
        }
    }
}

void TestColour::picturesThatPassUnchanged()
{
    const render::OutputProfile &coated = render::defaultOutputProfile();
    QVERIFY(render::passesUnchanged(cmykImage({10, 20, 30, 40}), coated));
    QVERIFY(render::passesUnchanged(
        cmykImage({10, 20, 30, 40}, QColorSpace::fromIccProfile(coated.icc)), coated));
    QVERIFY(!render::passesUnchanged(
        cmykImage({10, 20, 30, 40}, QColorSpace::fromIccProfile(uncoated().icc)), coated));
    QVERIFY(!render::passesUnchanged(solid(Qt::black), coated));
    QVERIFY(!render::passesUnchanged(QImage(), coated));
}

void TestColour::reducesInk()
{
    const ColourConverter converter{CmykSettings{}};
    // All four inks in full come down to the profile's own limit or below.
    const QImage full = cmykImage({255, 255, 255, 255});
    const QImage reduced = converter.reduceInk(full, 330);
    QCOMPARE(reduced.format(), QImage::Format_CMYK8888);
    QCOMPARE(reduced.size(), full.size());
    QVERIFY(!reduced.colorSpace().isValid());
    QVERIFY(!core::isOverInkLimit(inkOf(cmykAt(reduced)), 330));
    // Still a deep black, with plenty of black ink.
    QVERIFY(inkOf(cmykAt(reduced)) > 280.0);
    QVERIFY(cmykAt(reduced)[3] > 200);
    // Black text stays black ink alone.
    QCOMPARE(cmykAt(converter.reduceInk(cmykImage({0, 0, 0, 255}), 330)), (Cmyk{0, 0, 0, 255}));
    // Colours within the limit keep their inks, near enough.
    QVERIFY(largestDifference(cmykAt(converter.reduceInk(cmykImage({51, 77, 102, 26}), 330)),
                              Cmyk{51, 77, 102, 26})
            <= 2);
    QVERIFY(largestDifference(cmykAt(converter.reduceInk(cmykImage({0, 0, 0, 0}), 330)),
                              Cmyk{0, 0, 0, 0})
            <= 1);
    // A limit below the profile's own: less cyan, magenta and yellow on top.
    const Cmyk lower = cmykAt(converter.reduceInk(full, 260));
    QVERIFY(inkOf(lower) <= 260.0);
    QVERIFY(inkOf(lower) > 255.0);
    QVERIFY(lower[3] > 200);
    // A picture with a profile of its own is in the output profile as well.
    const QImage tagged = cmykImage({255, 255, 255, 255},
                                    QColorSpace::fromIccProfile(render::defaultOutputProfile().icc));
    QVERIFY(!core::isOverInkLimit(inkOf(cmykAt(converter.reduceInk(tagged, 330))), 330));
    // Other pictures, and no converter, leave it as it is.
    QCOMPARE(converter.reduceInk(solid(Qt::black), 330), solid(Qt::black));
    QCOMPARE(ColourConverter().reduceInk(full, 330), full);
}

void TestColour::measuresInk()
{
    const QImage picture =
        cmykPicture(QSize(4, 2), {51, 51, 0, 0}, QRect(1, 0, 1, 1), {255, 255, 255, 255});
    const core::InkMap map = render::inkMap(picture);
    QCOMPARE(map.width(), 4);
    QCOMPARE(map.height(), 2);
    QVERIFY(qAbs(map.at(0, 0) - 40.0) < 1e-3);
    QVERIFY(qAbs(map.at(1, 0) - 400.0) < 1e-3);
    QVERIFY(render::inkMap(solid(Qt::black)).isEmpty());
    QVERIFY(render::inkMap(QImage()).isEmpty());

    // Only pictures that go into the PDF unchanged are measured, with their tones.
    const render::OutputProfile &coated = render::defaultOutputProfile();
    QVERIFY(qAbs(render::inkMap(picture, {}, coated).at(1, 0) - 400.0) < 1e-3);
    QVERIFY(render::inkMap(solid(Qt::black), {}, coated).isEmpty());
    QImage converted = picture;
    converted.setColorSpace(QColorSpace::fromIccProfile(uncoated().icc));
    QVERIFY(render::inkMap(converted, {}, coated).isEmpty());
    core::ImageTones lighter;
    lighter.brightness = 50;
    QVERIFY(render::inkMap(picture, lighter, coated).at(1, 0) < 300.0f);
}

void TestColour::isolatedPixelsDoNotCount()
{
    // 384 × 256 pixels printed 100 mm wide: a millimetre is about 4 pixels.
    const core::Layout layout = picturesLayout(1, 100.0);
    const QImage speck = cmykPicture(QSize(384, 256), {80, 60, 60, 40}, QRect(100, 100, 1, 1));
    const double speckInk =
        core::imageCoverages(layout, {render::inkMap(speck)}).front();
    QVERIFY2(!core::isOverInkLimit(speckInk, 330), qPrintable(QString::number(speckInk)));
    // A rich black area the size of a fingernail does count.
    const QImage area = cmykPicture(QSize(384, 256), {80, 60, 60, 40}, QRect(100, 100, 40, 40));
    const double areaInk = core::imageCoverages(layout, {render::inkMap(area)}).front();
    QVERIFY(qAbs(areaInk - 400.0) < 1e-3);
    // A line half a millimetre wide does not: thin lines do not soak the paper.
    const QImage line = cmykPicture(QSize(384, 256), {0, 0, 0, 0}, QRect(0, 120, 384, 2));
    const double lineInk = core::imageCoverages(layout, {render::inkMap(line)}).front();
    QVERIFY2(!core::isOverInkLimit(lineInk, 300), qPrintable(QString::number(lineInk)));
}

void TestColour::loadsInkSamples()
{
    QTemporaryDir dir;
    const QString cmyk = dir.filePath(QStringLiteral("rich.jpg"));
    QImageWriter writer(cmyk, "jpeg");
    QVERIFY(writer.write(cmykPicture(QSize(1000, 600), {255, 255, 255, 255})));
    const QImage sample = render::loadInkSample(cmyk);
    QCOMPARE(sample.format(), QImage::Format_CMYK8888);
    QCOMPARE(sample.size(), QSize(384, 230));
    QVERIFY(qAbs(render::inkMap(sample).at(100, 100) - 400.0) < 1.0);

    const QString rgb = dir.filePath(QStringLiteral("screen.png"));
    QVERIFY(solid(Qt::black).save(rgb));
    QVERIFY(render::loadInkSample(rgb).isNull());
    QVERIFY(render::loadInkSample(dir.filePath(QStringLiteral("missing.jpg"))).isNull());
}

void TestColour::printImagesReduceInk()
{
    QTemporaryDir dir;
    const QString first = dir.filePath(QStringLiteral("first.jpg"));
    const QString second = dir.filePath(QStringLiteral("second.jpg"));
    const QImage rich = cmykPicture(QSize(300, 200), {255, 255, 255, 255});
    QVERIFY(rich.save(first, "jpeg"));
    QVERIFY(rich.save(second, "jpeg"));
    const core::Layout layout = picturesLayout(2, 50.0);
    const ColourConverter converter{CmykSettings{}};
    const render::ImageConversion reduce = render::cmykConversion(converter, {0}, 330);
    int conversions = 0;
    const render::PartSource images = render::printImages(
        {first, second}, layout, 300, 2, [&](const QImage &image, int index) {
            ++conversions;
            return reduce(image, index);
        });
    const core::Placement &a = layout.sheets[0].placements[0];
    const core::Placement &b = layout.sheets[0].placements[1];
    const QImage reduced = images(a).image;
    QCOMPARE(reduced.format(), QImage::Format_CMYK8888);
    QVERIFY(!core::isOverInkLimit(mostInk(reduced), 330));
    // The other keeps every ink in full.
    const QImage kept = images(b).image;
    QCOMPARE(cmykAt(kept, 10, 10), (Cmyk{255, 255, 255, 255}));
    // Each is converted once, and the cache keeps the result.
    QCOMPARE(images(a).image, reduced);
    QCOMPARE(conversions, 2);
}

QTEST_GUILESS_MAIN(TestColour)
#include "tst_colour.moc"
