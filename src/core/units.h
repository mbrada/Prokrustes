// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QStringView>

#include <optional>

namespace pk::core {

// Every length inside Prokrustes is in PostScript points (1/72 inch), the native
// unit of PDF and of Qt's paged paint devices. Millimetres and inches exist only
// at the edges: user input, the command line and labels.
enum class LengthUnit { Point, Millimeter, Centimeter, Inch };

inline constexpr double kPointsPerInch = 72.0;
inline constexpr double kMillimetersPerInch = 25.4;

constexpr double mmToPt(double mm)
{
    return mm * kPointsPerInch / kMillimetersPerInch;
}

constexpr double ptToMm(double pt)
{
    return pt * kMillimetersPerInch / kPointsPerInch;
}

constexpr double inToPt(double in)
{
    return in * kPointsPerInch;
}

double toPoints(double value, LengthUnit unit);

// The inverse of toPoints(): a length in points expressed in `unit`.
double fromPoints(double points, LengthUnit unit);

// Parses a non-negative length such as "210mm", "21 cm", "8.5in", "8.5\"", "72pt"
// or "12,5" (a decimal comma is accepted). Without a unit, defaultUnit applies.
// Returns points, or nullopt when the text is not a length.
std::optional<double> parseLength(QStringView text,
                                  LengthUnit defaultUnit = LengthUnit::Millimeter);

// parseLength() with an optional sign in front: "-0.5 mm", "+1mm", "−2" (a minus sign).
std::optional<double> parseSignedLength(QStringView text,
                                        LengthUnit defaultUnit = LengthUnit::Millimeter);

} // namespace pk::core
