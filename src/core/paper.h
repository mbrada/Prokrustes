// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QSizeF>
#include <QStringView>

#include <span>

namespace bb::core {

struct PaperFormat
{
    const char *key; // stable identifier, also used on the command line ("A4")
    double widthMm;  // portrait
    double heightMm;

    QSizeF sizePt() const;
};

std::span<const PaperFormat> paperFormats();

// Case-insensitive lookup by key; nullptr when the format is unknown.
const PaperFormat *findPaperFormat(QStringView key);

} // namespace bb::core
