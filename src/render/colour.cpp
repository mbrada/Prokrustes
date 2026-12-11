// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/colour.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QSysInfo>

#include <lcms2.h>

#include <map>
#include <mutex>
#include <tuple>
#include <vector>

namespace bb::render {
namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("bb::render", text);
}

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
    {"fogra39", "ISOcoated_v2_bas.ICC", QT_TRANSLATE_NOOP("bb::render", "ISO Coated v2 (FOGRA39)"),
     "FOGRA39", "Coated FOGRA39 (ISO 12647-2:2004)"},
    {"fogra47", "PSO_Uncoated_ISO12647_bas.ICC",
     QT_TRANSLATE_NOOP("bb::render", "PSO Uncoated (FOGRA47)"), "FOGRA47",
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

// Checks that `icc` is a CMYK printer profile that lcms2 and Qt's PDF writer can use.
std::optional<OutputProfile> outputProfileFrom(const QByteArray &icc, QString *error)
{
    const Profile profile = openProfile(icc);
    if (!profile)
        return fail(error, tr("This is not a colour profile."));
    if (cmsGetDeviceClass(profile.get()) != cmsSigOutputClass
        || cmsGetColorSpace(profile.get()) != cmsSigCmykData)
        return fail(error, tr("This is not a CMYK printer profile."));
    // The PDF output intent is written by Qt, which has to read the profile as well.
    const QColorSpace space = QColorSpace::fromIccProfile(icc);
    if (!space.isValid() || space.colorModel() != QColorSpace::ColorModel::Cmyk)
        return fail(error, tr("This profile cannot be used for a PDF: Qt does not read it."));
    OutputProfile result;
    result.icc = icc;
    result.description = profileDescription(profile.get());
    return result;
}

// Pixels of a picture as lcms2 reads them.
enum class Input { Rgb, Gray, Cmyk };
enum class Purpose { Cmyk, Proof, ProofWithGamut };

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

cmsUInt32Number lcmsIntent(RenderingIntent intent)
{
    switch (intent) {
    case RenderingIntent::Perceptual:
        return INTENT_PERCEPTUAL;
    case RenderingIntent::RelativeColorimetric:
        return INTENT_RELATIVE_COLORIMETRIC;
    case RenderingIntent::Saturation:
        return INTENT_SATURATION;
    case RenderingIntent::AbsoluteColorimetric:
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

QString intentKey(RenderingIntent intent)
{
    switch (intent) {
    case RenderingIntent::Perceptual:
        return QStringLiteral("perceptual");
    case RenderingIntent::RelativeColorimetric:
        return QStringLiteral("relative");
    case RenderingIntent::Saturation:
        return QStringLiteral("saturation");
    case RenderingIntent::AbsoluteColorimetric:
        return QStringLiteral("absolute");
    }
    return QStringLiteral("relative");
}

std::optional<RenderingIntent> intentFromKey(QStringView key)
{
    for (const RenderingIntent intent :
         {RenderingIntent::Perceptual, RenderingIntent::RelativeColorimetric,
          RenderingIntent::Saturation, RenderingIntent::AbsoluteColorimetric}) {
        if (key.compare(intentKey(intent), Qt::CaseInsensitive) == 0)
            return intent;
    }
    return std::nullopt;
}

QStringList intentKeys()
{
    QStringList keys;
    for (const RenderingIntent intent :
         {RenderingIntent::Perceptual, RenderingIntent::RelativeColorimetric,
          RenderingIntent::Saturation, RenderingIntent::AbsoluteColorimetric})
        keys << intentKey(intent);
    return keys;
}

QString intentName(RenderingIntent intent)
{
    switch (intent) {
    case RenderingIntent::Perceptual:
        return tr("Perceptual");
    case RenderingIntent::RelativeColorimetric:
        return tr("Relative colorimetric");
    case RenderingIntent::Saturation:
        return tr("Saturation");
    case RenderingIntent::AbsoluteColorimetric:
        return tr("Absolute colorimetric");
    }
    return {};
}

QString OutputProfile::displayName() const
{
    for (const BuiltInProfile &builtIn : kBuiltInProfiles) {
        if (key == QLatin1StringView(builtIn.key))
            return tr(builtIn.name);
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
            QFile file(QStringLiteral(":/bleedbuddy/profiles/") + QLatin1StringView(builtIn.file));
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
        return fail(error, tr("The profile cannot be read: %1").arg(file.errorString()));
    if (file.size() > kMaxProfileBytes)
        return fail(error, tr("This is not a colour profile."));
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
        return fail(error, tr("There is no profile “%1”: give %2 or a profile file.")
                               .arg(keyOrPath, keys.join(QStringLiteral(", "))));
    }
    return readOutputProfile(keyOrPath, error);
}

// The output profile, opened once, and the transforms made from it by source profile.
struct ColourConverter::Engine
{
    CmykSettings settings;
    QColorSpace outputSpace;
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
            *error = tr("There is no output profile.");
        return;
    }
    auto engine = std::make_shared<Engine>();
    engine->settings = settings;
    engine->output = openProfile(settings.profile.icc);
    engine->outputSpace = QColorSpace::fromIccProfile(settings.profile.icc);
    if (!engine->output || cmsGetColorSpace(engine->output.get()) != cmsSigCmykData) {
        if (error)
            *error = tr("This is not a CMYK printer profile.");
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

QImage ColourConverter::toCmyk(const QImage &image) const
{
    if (!d || image.isNull())
        return {};
    if (image.format() == QImage::Format_CMYK8888) {
        const QColorSpace space = image.colorSpace();
        if (!space.isValid() || space.iccProfile() == d->settings.profile.icc)
            return image;
    }
    const auto [prepared, transform] = d->lookup(Purpose::Cmyk, image);
    if (!transform)
        return image.format() == QImage::Format_CMYK8888 ? image : QImage();
    QImage converted(prepared.pixels.size(), QImage::Format_CMYK8888);
    if (converted.isNull())
        return {};
    transformPixels(transform, prepared.pixels, converted);
    converted.setColorSpace(d->outputSpace);
    converted.setDotsPerMeterX(image.dotsPerMeterX());
    converted.setDotsPerMeterY(image.dotsPerMeterY());
    return converted;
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

} // namespace bb::render
