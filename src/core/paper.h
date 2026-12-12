// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QSizeF>
#include <QStringView>

#include <optional>
#include <span>

namespace cs::core {

struct PaperFormat
{
    const char *key;   // stable identifier, also used on the command line ("A4", "10x15cm")
    const char *label; // for people, in UTF-8: "A4 (210 × 297 mm)", "10 × 15 cm"
    double widthMm;    // portrait
    double heightMm;

    QSizeF sizePt() const;
};

// Office sizes first, then photo paper.
std::span<const PaperFormat> paperFormats();

// Case-insensitive lookup by key; nullptr when the format is unknown.
const PaperFormat *findPaperFormat(QStringView key);

// The format of this size in either orientation, to a hundredth of a point; nullptr for
// any other size.
const PaperFormat *findPaperFormat(QSizeF size);

// A format key, or "width x height" such as "100x150mm", "4 x 6 in" or "21×29,7cm".
// A unit after only the second number applies to both; without any, millimetres.
// Returns the size in points, or nullopt when the text is neither or a side is zero.
std::optional<QSizeF> parsePaperSize(QStringView text);

} // namespace cs::core
