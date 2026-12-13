// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/colour.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QSysInfo>

#include <lcms2.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <tuple>
#include <vector>

namespace pk::render {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::render)
};

struct BuiltInProfile
{
    const char *key;
    const char *file;
    const char *name;
    const char *identifier;
    const char *condition;
};

// The characterisations are registered at the ICC (www.color.org), so a print shop's
// software knows the printing condition from the identifier alone.
constexpr BuiltInProfile kBuiltInProfiles[] = {
    {"fogra39", "ISOcoated_v2_bas.ICC", QT_TRANSLATE_NOOP("pk::render", "ISO Coated v2 (FOGRA39)"),
     "FOGRA39", "Coated FOGRA39 (ISO 12647-2:2004)"},
    {"fogra47", "PSO_Uncoated_ISO12647_bas.ICC",
     QT_TRANSLATE_NOOP("pk::render", "PSO Uncoated (FOGRA47)"), "FOGRA47",
     "Uncoated FOGRA47 (ISO 12647-2:2004/Amd 1:2007)"},
};
constexpr const char *kIccRegistry = "http://www.color.org";
constexpr qint64 kMaxProfileBytes = 64 * 1024 * 1024;

struct ProfileCloser
{
    void operator()(void *profile) const { cmsCloseProfile(profile); }
};
using Profile = std::unique_ptr<void, ProfileCloser>;

struct TransformDeleter
{
    void operator()(void *transform) const { cmsDeleteTransform(transform); }
};
using Transform = std::unique_ptr<void, TransformDeleter>;

Profile openProfile(const QByteArray &icc)
{
    return Profile(
        cmsOpenProfileFromMem(icc.constData(), static_cast<cmsUInt32Number>(icc.size())));
}

QString profileDescription(cmsHPROFILE profile)
{
    const cmsUInt32Number bytes =
        cmsGetProfileInfo(profile, cmsInfoDescription, "en", "US", nullptr, 0);
    if (bytes == 0)
        return {};
    std::vector<wchar_t> text(bytes / sizeof(wchar_t) + 1, L'\0');
    cmsGetProfileInfo(profile, cmsInfoDescription, "en", "US", text.data(), bytes);
    return QString::fromWCharArray(text.data()).trimmed();
}

std::optional<OutputProfile> fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return std::nullopt;
}

// The most ink `output`, a CMYK printer profile, separates any colour to, in whole percent:
// colours all over the Lab space, the darkest of which take the most, through each of its
// tables without black point compensation, which keep to the limit the profile was made
// with. What converting a picture to it can give, so a limit no lower leaves every
// converted picture within it.
int estimateInkLimit(cmsHPROFILE output)
{
    std::vector<cmsCIELab> colours;
    for (int lightness = 0; lightness <= 100; lightness += 2) {
        for (int a = -128; a <= 128; a += 8) {
            for (int b = -128; b <= 128; b += 8)
                colours.push_back({double(lightness), double(a), double(b)});
        }
    }
    const Profile lab(cmsCreateLab4Profile(nullptr));
    std::vector<double> inks(colours.size() * 4);
    double most = 0.0;
    for (cmsUInt32Number intent :
         {INTENT_PERCEPTUAL, INTENT_RELATIVE_COLORIMETRIC, INTENT_SATURATION}) {
        const Transform transform(cmsCreateTransform(lab.get(), TYPE_Lab_DBL, output,
                                                     TYPE_CMYK_DBL, intent, cmsFLAGS_NOCACHE));
        if (!transform)
            continue;
        cmsDoTransform(transform.get(), colours.data(), inks.data(),
                       static_cast<cmsUInt32Number>(colours.size()));
        for (size_t i = 0; i < inks.size(); i += 4)
            most = std::max(most, inks[i] + inks[i + 1] + inks[i + 2] + inks[i + 3]);
    }
    if (most <= 0.0)
        return core::kMaxInkLimit;
    return std::clamp(static_cast<int>(std::lround(most)), core::kMinInkLimit,
                      core::kMaxInkLimit);
}

// Brings every pixel of a CMYK picture with more than `limit` percent of ink within it: its
// cyan, magenta and yellow less in proportion, its black as it is unless that alone is more.
void capInk(QImage &image, int limit)
{
    // In bytes, rounded down, so that no pixel shows more than the limit.
    const int most = limit * 255 / 100;
    for (int y = 0; y < image.height(); ++y) {
        uchar *pixel = image.scanLine(y);
        for (int x = 0; x < image.width(); ++x, pixel += 4) {
            const int colour = pixel[0] + pixel[1] + pixel[2];
            const int black = pixel[3];
            if (colour + black <= most)
                continue;
            if (black >= most) {
                pixel[0] = pixel[1] = pixel[2] = 0;
                pixel[3] = static_cast<uchar>(std::min(most, 255));
                continue;
            }
            const double share = double(most - black) / double(colour);
            for (int i = 0; i < 3; ++i)
                pixel[i] = static_cast<uchar>(std::floor(pixel[i] * share));
        }
    }
}

// Checks that `icc` is a CMYK printer profile that lcms2 and Qt's PDF writer can use.
std::optional<OutputProfile> outputProfileFrom(const QByteArray &icc, QString *error)
{
    const Profile profile = openProfile(icc);
    if (!profile)
        return fail(error, Tr::tr("This is not a colour profile."));
    if (cmsGetDeviceClass(profile.get()) != cmsSigOutputClass
        || cmsGetColorSpace(profile.get()) != cmsSigCmykData)
        return fail(error, Tr::tr("This is not a CMYK printer profile."));
    // The PDF output intent is written by Qt, which has to read the profile as well.
    const QColorSpace space = QColorSpace::fromIccProfile(icc);
    if (!space.isValid() || space.colorModel() != QColorSpace::ColorModel::Cmyk)
        return fail(error, Tr::tr("This profile cannot be used for a PDF: Qt does not read it."));
    OutputProfile result;
    result.icc = icc;
    result.description = profileDescription(profile.get());
    result.inkLimit = estimateInkLimit(profile.get());
    return result;
}

// Pixels of a picture as lcms2 reads them.
enum class Input { Rgb, Gray, Cmyk };
enum class Purpose { Cmyk, Proof, ProofWithGamut, ReduceInk };

// Format_RGB32 is 0xffRRGGBB in native byte order.
constexpr cmsUInt32Number kRgb32Type =
    QSysInfo::ByteOrder == QSysInfo::LittleEndian ? TYPE_BGRA_8 : TYPE_ARGB_8;

cmsUInt32Number pixelType(Input input)
{
    switch (input) {
    case Input::Rgb:
        return kRgb32Type;
    case Input::Gray:
        return TYPE_GRAY_8;
    case Input::Cmyk:
        return TYPE_CMYK_8;
    }
    return kRgb32Type;
}

cmsColorSpaceSignature colourSpaceOf(Input input)
{
    switch (input) {
    case Input::Rgb:
        return cmsSigRgbData;
    case Input::Gray:
        return cmsSigGrayData;
    case Input::Cmyk:
        return cmsSigCmykData;
    }
    return cmsSigRgbData;
}

cmsUInt32Number lcmsIntent(core::RenderingIntent intent)
{
    switch (intent) {
    case core::RenderingIntent::Perceptual:
        return INTENT_PERCEPTUAL;
    case core::RenderingIntent::RelativeColorimetric:
        return INTENT_RELATIVE_COLORIMETRIC;
    case core::RenderingIntent::Saturation:
        return INTENT_SATURATION;
    case core::RenderingIntent::AbsoluteColorimetric:
        return INTENT_ABSOLUTE_COLORIMETRIC;
    }
    return INTENT_RELATIVE_COLORIMETRIC;
}

// The picture without transparency, laid on white paper, as Format_RGB32.
QImage onWhitePaper(const QImage &image)
{
    if (!image.hasAlphaChannel())
        return image.convertToFormat(QImage::Format_RGB32);
    QImage pixels = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < pixels.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(pixels.scanLine(y));
        for (int x = 0; x < pixels.width(); ++x) {
            const QRgb p = line[x];
            const int paper = 255 - qAlpha(p);
            line[x] = qRgb(qRed(p) + paper, qGreen(p) + paper, qBlue(p) + paper);
        }
    }
    pixels.reinterpretAsFormat(QImage::Format_RGB32);
    return pixels;
}

// A picture made ready for lcms2: its pixels, how to read them and its own profile
// (empty for sRGB).
struct Prepared
{
    QImage pixels;
    Input input = Input::Rgb;
    QByteArray icc;
};

Prepared prepare(const QImage &image)
{
    const QColorSpace space = image.colorSpace();
    if (image.format() == QImage::Format_CMYK8888) {
        const bool own = space.isValid() && space.colorModel() == QColorSpace::ColorModel::Cmyk;
        return {image, Input::Cmyk, own ? space.iccProfile() : QByteArray()};
    }
    const bool grey = image.format() == QImage::Format_Grayscale8
                      || image.format() == QImage::Format_Grayscale16;
    if (grey && space.isValid() && space.colorModel() == QColorSpace::ColorModel::Gray) {
        return {image.convertToFormat(QImage::Format_Grayscale8), Input::Gray, space.iccProfile()};
    }
    const bool own = space.isValid() && space.colorModel() == QColorSpace::ColorModel::Rgb
                     && space != QColorSpace(QColorSpace::SRgb);
    return {onWhitePaper(image), Input::Rgb, own ? space.iccProfile() : QByteArray()};
}

void transformPixels(cmsHTRANSFORM transform, const QImage &from, QImage &to)
{
    cmsDoTransformLineStride(transform, from.constBits(), to.bits(),
                             static_cast<cmsUInt32Number>(from.width()),
                             static_cast<cmsUInt32Number>(from.height()),
                             static_cast<cmsUInt32Number>(from.bytesPerLine()),
                             static_cast<cmsUInt32Number>(to.bytesPerLine()), 0, 0);
}

} // namespace

QString OutputProfile::displayName() const
{
    for (const BuiltInProfile &builtIn : kBuiltInProfiles) {
        if (key == QLatin1StringView(builtIn.key))
            return Tr::tr(builtIn.name);
    }
    if (!description.isEmpty())
        return description;
    return QFileInfo(path).completeBaseName();
}

const std::vector<OutputProfile> &builtInProfiles()
{
    static const std::vector<OutputProfile> profiles = [] {
        std::vector<OutputProfile> result;
        for (const BuiltInProfile &builtIn : kBuiltInProfiles) {
            QFile file(QStringLiteral(":/prokrustes/profiles/") + QLatin1StringView(builtIn.file));
            if (!file.open(QIODevice::ReadOnly))
                qFatal("The built-in colour profile %s is missing.", builtIn.file);
            QString error;
            std::optional<OutputProfile> profile = outputProfileFrom(file.readAll(), &error);
            if (!profile)
                qFatal("The built-in colour profile %s is broken: %s", builtIn.file,
                       qPrintable(error));
            profile->key = QString::fromLatin1(builtIn.key);
            profile->identifier = QString::fromLatin1(builtIn.identifier);
            profile->condition = QString::fromLatin1(builtIn.condition);
            profile->registry = QString::fromLatin1(kIccRegistry);
            result.push_back(*profile);
        }
        return result;
    }();
    return profiles;
}

const OutputProfile &defaultOutputProfile()
{
    return builtInProfiles().front();
}

std::optional<OutputProfile> readOutputProfile(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(error, Tr::tr("The profile cannot be read: %1").arg(file.errorString()));
    if (file.size() > kMaxProfileBytes)
        return fail(error, Tr::tr("This is not a colour profile."));
    std::optional<OutputProfile> profile = outputProfileFrom(file.readAll(), error);
    if (!profile)
        return std::nullopt;
    profile->path = path;
    if (profile->description.isEmpty())
        profile->description = QFileInfo(path).completeBaseName();
    profile->identifier = profile->description;
    profile->condition = profile->description;
    return profile;
}

std::optional<OutputProfile> findOutputProfile(const QString &keyOrPath, QString *error)
{
    for (const OutputProfile &profile : builtInProfiles()) {
        if (keyOrPath.compare(profile.key, Qt::CaseInsensitive) == 0)
            return profile;
    }
    if (!QFileInfo(keyOrPath).isFile()) {
        QStringList keys;
        for (const OutputProfile &profile : builtInProfiles())
            keys << profile.key;
        return fail(error, Tr::tr("There is no profile “%1”: give %2 or a profile file.")
                               .arg(keyOrPath, keys.join(QStringLiteral(", "))));
    }
    return readOutputProfile(keyOrPath, error);
}

// The output profile, opened once, and the transforms made from it by source profile.
struct ColourConverter::Engine
{
    CmykSettings settings;
    Profile output;

    std::mutex mutex;
    std::map<std::tuple<Purpose, Input, QByteArray>, Transform> transforms;

    // The transform for pictures with the profile `icc` (empty: sRGB); null when the
    // profile does not suit `input`.
    cmsHTRANSFORM transform(Purpose purpose, Input input, const QByteArray &icc)
    {
        const std::lock_guard lock(mutex);
        auto key = std::make_tuple(purpose, input, icc);
        if (const auto found = transforms.find(key); found != transforms.end())
            return found->second.get();
        Transform made = make(purpose, input, icc);
        cmsHTRANSFORM raw = made.get();
        transforms.emplace(std::move(key), std::move(made));
        return raw;
    }

    Transform make(Purpose purpose, Input input, const QByteArray &icc) const
    {
        // Pictures without a profile of their own are sRGB.
        const Profile source = !icc.isEmpty()            ? openProfile(icc)
                               : input == Input::Rgb ? Profile(cmsCreate_sRGBProfile())
                                                     : Profile();
        if (!source || cmsGetColorSpace(source.get()) != colourSpaceOf(input))
            return {};
        if (purpose == Purpose::ReduceInk) {
            // From the output profile to itself, where black point compensation changes
            // nothing: colours keep their place in the profile's gamut (relative
            // colorimetric), the black plate stays where it can, and lcms2 keeps the result
            // within the profile's own limit.
            return Transform(cmsCreateTransform(source.get(), TYPE_CMYK_8, output.get(),
                                                TYPE_CMYK_8,
                                                INTENT_PRESERVE_K_PLANE_RELATIVE_COLORIMETRIC,
                                                cmsFLAGS_NOCACHE));
        }
        // No cache: one transform then serves several threads at once.
        cmsUInt32Number flags = cmsFLAGS_NOCACHE;
        if (settings.blackPointCompensation)
            flags |= cmsFLAGS_BLACKPOINTCOMPENSATION;
        const cmsUInt32Number intent = lcmsIntent(settings.intent);
        if (purpose == Purpose::Cmyk) {
            return Transform(cmsCreateTransform(source.get(), pixelType(input), output.get(),
                                                TYPE_CMYK_8, intent, flags));
        }
        flags |= cmsFLAGS_SOFTPROOFING;
        if (purpose == Purpose::ProofWithGamut)
            flags |= cmsFLAGS_GAMUTCHECK;
        const Profile screen(cmsCreate_sRGBProfile());
        return Transform(cmsCreateProofingTransform(source.get(), pixelType(input), screen.get(),
                                                    kRgb32Type, output.get(), intent,
                                                    INTENT_RELATIVE_COLORIMETRIC, flags));
    }

    // Prepares the picture and finds its transform, falling back to sRGB when its own
    // profile cannot be used.
    std::pair<Prepared, cmsHTRANSFORM> lookup(Purpose purpose, const QImage &image)
    {
        Prepared prepared = prepare(image);
        if (prepared.input == Input::Cmyk && prepared.icc.isEmpty())
            prepared.icc = settings.profile.icc;
        if (cmsHTRANSFORM found = transform(purpose, prepared.input, prepared.icc))
            return {prepared, found};
        if (prepared.input != Input::Cmyk) {
            prepared = {onWhitePaper(image), Input::Rgb, {}};
            return {prepared, transform(purpose, Input::Rgb, {})};
        }
        return {prepared, nullptr};
    }
};

ColourConverter::ColourConverter(const CmykSettings &settings, QString *error)
{
    if (!settings.profile.isValid()) {
        if (error)
            *error = Tr::tr("There is no output profile.");
        return;
    }
    auto engine = std::make_shared<Engine>();
    engine->settings = settings;
    engine->output = openProfile(settings.profile.icc);
    if (!engine->output || cmsGetColorSpace(engine->output.get()) != cmsSigCmykData) {
        if (error)
            *error = Tr::tr("This is not a CMYK printer profile.");
        return;
    }
    // lcms2 keeps the alarm colour for every proofing transform made afterwards.
    static std::once_flag alarmSet;
    std::call_once(alarmSet, [] {
        cmsUInt16Number codes[cmsMAXCHANNELS] = {};
        codes[0] = static_cast<cmsUInt16Number>(qRed(kGamutWarningColour) * 257);
        codes[1] = static_cast<cmsUInt16Number>(qGreen(kGamutWarningColour) * 257);
        codes[2] = static_cast<cmsUInt16Number>(qBlue(kGamutWarningColour) * 257);
        cmsSetAlarmCodes(codes);
    });
    d = std::move(engine);
}

CmykSettings ColourConverter::settings() const
{
    return d ? d->settings : CmykSettings{};
}

bool passesUnchanged(const QImage &image, const OutputProfile &profile)
{
    if (image.format() != QImage::Format_CMYK8888)
        return false;
    const QColorSpace space = image.colorSpace();
    return !space.isValid() || space.iccProfile() == profile.icc;
}

int inkLimit(const core::ColourSettings &colour, const OutputProfile &profile)
{
    return colour.inkLimit > 0 ? colour.inkLimit : profile.inkLimit;
}

QImage ColourConverter::toCmyk(const QImage &image) const
{
    if (!d || image.isNull())
        return {};
    if (passesUnchanged(image, d->settings.profile))
        return image;
    const auto [prepared, transform] = d->lookup(Purpose::Cmyk, image);
    if (!transform)
        return image.format() == QImage::Format_CMYK8888 ? image : QImage();
    QImage converted(prepared.pixels.size(), QImage::Format_CMYK8888);
    if (converted.isNull())
        return {};
    transformPixels(transform, prepared.pixels, converted);
    // No colour space: Qt's JPEG writer would embed the whole profile in every picture
    // of a PDF, where the output intent already names it once.
    converted.setDotsPerMeterX(image.dotsPerMeterX());
    converted.setDotsPerMeterY(image.dotsPerMeterY());
    return converted;
}

QColor ColourConverter::toCmyk(const QColor &colour) const
{
    if (!d || !colour.isValid())
        return colour;
    QImage pixel(1, 1, QImage::Format_RGB32);
    pixel.fill(colour.rgb());
    const QImage converted = toCmyk(pixel);
    if (converted.format() != QImage::Format_CMYK8888)
        return colour;
    // Byte by byte: cyan, magenta, yellow and black, 255 for full ink.
    const uchar *inks = converted.constBits();
    QColor cmyk = QColor::fromCmyk(inks[0], inks[1], inks[2], inks[3]);
    cmyk.setAlpha(colour.alpha());
    return cmyk;
}

QImage ColourConverter::reduceInk(const QImage &image, int limit) const
{
    if (!d || image.format() != QImage::Format_CMYK8888)
        return image;
    cmsHTRANSFORM transform = d->transform(Purpose::ReduceInk, Input::Cmyk, d->settings.profile.icc);
    QImage reduced(image.size(), QImage::Format_CMYK8888);
    if (!transform || reduced.isNull())
        return image;
    transformPixels(transform, image, reduced);
    capInk(reduced, limit);
    reduced.setDotsPerMeterX(image.dotsPerMeterX());
    reduced.setDotsPerMeterY(image.dotsPerMeterY());
    return reduced;
}

QImage ColourConverter::proof(const QImage &image, bool gamutWarning) const
{
    if (!d || image.isNull())
        return {};
    const auto [prepared, transform] =
        d->lookup(gamutWarning ? Purpose::ProofWithGamut : Purpose::Proof, image);
    if (!transform)
        return {};
    // lcms2 leaves the unused fourth byte alone, so it starts out opaque.
    QImage proofed(prepared.pixels.size(), QImage::Format_RGB32);
    if (proofed.isNull())
        return {};
    proofed.fill(Qt::white);
    transformPixels(transform, prepared.pixels, proofed);
    proofed.setColorSpace(QColorSpace(QColorSpace::SRgb));
    return proofed;
}

std::optional<ColourConverter> pdfConverter(const core::ColourSettings &settings, QString *error)
{
    if (!settings.cmyk)
        return ColourConverter();
    CmykSettings cmyk;
    if (!settings.profile.isEmpty()) {
        std::optional<OutputProfile> profile = findOutputProfile(settings.profile, error);
        if (!profile)
            return std::nullopt;
        cmyk.profile = std::move(*profile);
    }
    cmyk.intent = settings.intent;
    cmyk.blackPointCompensation = settings.blackPointCompensation;
    ColourConverter converter(cmyk, error);
    if (!converter.isValid())
        return std::nullopt;
    return converter;
}

ImageConversion cmykConversion(const ColourConverter &converter, const std::vector<int> &reduced,
                               int limit)
{
    if (!converter.isValid())
        return {};
    return [converter, reduced, limit](const QImage &image, int index) {
        const QImage cmyk = converter.toCmyk(image);
        if (std::find(reduced.cbegin(), reduced.cend(), index) == reduced.cend())
            return cmyk;
        return converter.reduceInk(cmyk, limit);
    };
}

} // namespace pk::render
