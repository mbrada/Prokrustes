// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>
#include <vector>

// Colour management with lcms2 for CMYK output: see docs/adr/0003-colour-management.md.
namespace bb::render {

// How colours outside the press's gamut are brought into it.
enum class RenderingIntent { Perceptual, RelativeColorimetric, Saturation, AbsoluteColorimetric };

// "perceptual", "relative", "saturation" and "absolute": for settings and the command line.
QString intentKey(RenderingIntent intent);
std::optional<RenderingIntent> intentFromKey(QStringView key);
QStringList intentKeys();
// The name to show, translated.
QString intentName(RenderingIntent intent);

// A CMYK printer profile and how a PDF/X output intent names its printing condition.
struct OutputProfile
{
    QByteArray icc;
    QString key;         // "fogra39" for a built-in profile, empty for one from a file
    QString path;        // the file it was read from, empty for a built-in profile
    QString description; // from the profile: "ISO Coated v2 (basICColor)"
    QString identifier;  // OutputConditionIdentifier: "FOGRA39", or the description
    QString condition;   // OutputCondition, for people to read
    QString registry;    // where the identifier is registered; empty for a file's profile

    bool isValid() const { return !icc.isEmpty(); }
    bool isBuiltIn() const { return !key.isEmpty(); }
    // The name to show: the built-in profile's, or the description of one from a file.
    QString displayName() const;
};

// The profiles built into the program: ISO Coated v2 (FOGRA39), the default, and PSO
// Uncoated ISO12647 (FOGRA47), both by basICColor under the zlib licence.
const std::vector<OutputProfile> &builtInProfiles();
const OutputProfile &defaultOutputProfile();

// Reads a CMYK printer profile from a file; any other kind of profile is refused.
std::optional<OutputProfile> readOutputProfile(const QString &path, QString *error = nullptr);

// A built-in profile by its key ("fogra39"), otherwise a profile file.
std::optional<OutputProfile> findOutputProfile(const QString &keyOrPath, QString *error = nullptr);

// How pictures are converted for CMYK output.
struct CmykSettings
{
    OutputProfile profile = defaultOutputProfile();
    RenderingIntent intent = RenderingIntent::RelativeColorimetric;
    bool blackPointCompensation = true;
};

// The colour that marks pixels outside the press's gamut in a soft proof.
inline constexpr QRgb kGamutWarningColour = 0xffff00ff;

// Converts pictures to the CMYK of an output profile, and shows on screen how they print.
// A picture's own profile is its source (QImage::colorSpace()), sRGB when it has none or
// it cannot be read; transparent pixels are laid on white paper. Copies share their
// lcms2 transforms, which are made once per source profile; safe to use from several
// threads at once.
class ColourConverter
{
public:
    ColourConverter() = default;
    explicit ColourConverter(const CmykSettings &settings, QString *error = nullptr);

    bool isValid() const { return d != nullptr; }
    CmykSettings settings() const;

    // The picture in the output profile, as Format_CMYK8888. CMYK pictures without a
    // profile are taken as already in it and come back unchanged. A null picture, or
    // an invalid converter, gives a null image.
    QImage toCmyk(const QImage &image) const;

    // How the picture prints, for an sRGB screen, as Format_RGB32. With `gamutWarning`,
    // colours the press cannot print show as kGamutWarningColour.
    QImage proof(const QImage &image, bool gamutWarning = false) const;

private:
    struct Engine;
    std::shared_ptr<Engine> d;
};

} // namespace bb::render
