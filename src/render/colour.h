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

// Turns a picture into the one to print, such as ColourConverter::toCmyk().
using ImageConversion = std::function<QImage(const QImage &)>;

// For printImages(): the converter's toCmyk(), or no conversion when it is invalid (RGB).
ImageConversion cmykConversion(const ColourConverter &converter);

} // namespace pk::render
