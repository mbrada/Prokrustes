// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/preset.h"

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

// Colour management with lcms2 for CMYK output: see docs/adr/0003-colour-management.md.
namespace pk::render {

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
    // The most ink the profile separates colours to, cyan, magenta, yellow and black added
    // up, in whole percent (core/ink.h): its own limit, estimated with lcms2 when it is read
    // from the darkest colours its tables give. 330 for FOGRA39, 300 for FOGRA47.
    int inkLimit = core::kMaxInkLimit;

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

// Whether `image` goes into a CMYK PDF of `profile` as it is: a CMYK picture without a
// profile of its own, taken as already in that one, or with that very profile. Its ink is
// then its own, which may be more than the press takes; every other picture is converted
// and so keeps within the profile's limit (OutputProfile::inkLimit).
bool passesUnchanged(const QImage &image, const OutputProfile &profile);

// The ink limit of CMYK output with `colour` and its `profile`, in percent:
// ColourSettings::inkLimit, or the profile's own when that is 0.
int inkLimit(const core::ColourSettings &colour, const OutputProfile &profile);

// How pictures are converted for CMYK output.
struct CmykSettings
{
    OutputProfile profile = defaultOutputProfile();
    core::RenderingIntent intent = core::RenderingIntent::RelativeColorimetric;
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

    // The picture in the output profile, as Format_CMYK8888 without a colour space, so a
    // PDF does not carry the profile in every picture. CMYK pictures without a profile
    // are taken as already in it and come back unchanged. A null picture, or an invalid
    // converter, gives a null image.
    QImage toCmyk(const QImage &image) const;

    // An sRGB colour, such as that of text, in the output profile as toCmyk() converts
    // pictures: a CMYK colour. An invalid converter gives the colour as it is.
    QColor toCmyk(const QColor &colour) const;

    // `image`, a CMYK picture in the output profile, with no pixel over `limit` percent of
    // ink: through the output profile to its colours and back, relative colorimetric and
    // keeping the black plate (lcms2's black preserving intent), which gives the colours
    // the profile's own separation within its limit and leaves black text black, then
    // any pixel still over `limit` with less cyan, magenta and yellow, in proportion.
    // Format_CMYK8888 without a colour space, as toCmyk() gives. Any other picture, and an
    // invalid converter, give the picture as it is.
    QImage reduceInk(const QImage &image, int limit) const;

    // How the picture prints, for an sRGB screen, as Format_RGB32. With `gamutWarning`,
    // colours the press cannot print show as kGamutWarningColour.
    QImage proof(const QImage &image, bool gamutWarning = false) const;

private:
    struct Engine;
    std::shared_ptr<Engine> d;
};

// The converter for PDFs with `settings`: an invalid one for RGB, which needs none.
// nullopt, with the error, when the CMYK profile cannot be found or used.
std::optional<ColourConverter> pdfConverter(const core::ColourSettings &settings,
                                            QString *error = nullptr);

// Turns picture `index`, by the index placements call it, into the one to print, such as
// ColourConverter::toCmyk().
using ImageConversion = std::function<QImage(const QImage &image, int index)>;

// For printImages(): the converter's toCmyk(), and for the pictures `reduced` names by
// their index reduceInk() to `limit` after it; no conversion when the converter is invalid
// (RGB).
ImageConversion cmykConversion(const ColourConverter &converter,
                               const std::vector<int> &reduced = {}, int limit = 0);

} // namespace pk::render
