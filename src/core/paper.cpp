// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/paper.h"

#include "core/units.h"

#include <QLatin1StringView>

namespace bb::core {
namespace {

constexpr PaperFormat kFormats[] = {
    {"A0", 841.0, 1189.0},
    {"A1", 594.0, 841.0},
    {"A2", 420.0, 594.0},
    {"A3", 297.0, 420.0},
    {"A4", 210.0, 297.0},
    {"A5", 148.0, 210.0},
    {"A6", 105.0, 148.0},
    {"Letter", 215.9, 279.4},
    {"Legal", 215.9, 355.6},
    {"Tabloid", 279.4, 431.8},
};

} // namespace

QSizeF PaperFormat::sizePt() const
{
    return {mmToPt(widthMm), mmToPt(heightMm)};
}

std::span<const PaperFormat> paperFormats()
{
    return kFormats;
}

const PaperFormat *findPaperFormat(QStringView key)
{
    for (const PaperFormat &format : kFormats) {
        if (key.compare(QLatin1StringView(format.key), Qt::CaseInsensitive) == 0)
            return &format;
    }
    return nullptr;
}

} // namespace bb::core
