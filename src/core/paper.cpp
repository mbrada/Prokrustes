// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/paper.h"

#include "core/units.h"

#include <QLatin1StringView>
#include <QRegularExpression>
#include <QString>

#include <algorithm>
#include <cmath>

namespace pk::core {
namespace {

constexpr PaperFormat kFormats[] = {
    {"A0", "A0 (841 × 1189 mm)", 841.0, 1189.0},
    {"A1", "A1 (594 × 841 mm)", 594.0, 841.0},
    {"A2", "A2 (420 × 594 mm)", 420.0, 594.0},
    {"A3", "A3 (297 × 420 mm)", 297.0, 420.0},
    {"A4", "A4 (210 × 297 mm)", 210.0, 297.0},
    {"A5", "A5 (148 × 210 mm)", 148.0, 210.0},
    {"A6", "A6 (105 × 148 mm)", 105.0, 148.0},
    {"Letter", "Letter (8.5 × 11 in)", 215.9, 279.4},
    {"Legal", "Legal (8.5 × 14 in)", 215.9, 355.6},
    {"Tabloid", "Tabloid (11 × 17 in)", 279.4, 431.8},
    {"10x15cm", "10 × 15 cm", 100.0, 150.0},
    {"13x18cm", "13 × 18 cm", 130.0, 180.0},
    {"15x20cm", "15 × 20 cm", 150.0, 200.0},
    {"4x6in", "4 × 6 in", 101.6, 152.4},
    {"5x7in", "5 × 7 in", 127.0, 177.8},
    {"8x10in", "8 × 10 in", 203.2, 254.0},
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

const PaperFormat *findPaperFormat(QSizeF size)
{
    constexpr double kTolerance = 0.01;
    const double shorter = std::min(size.width(), size.height());
    const double longer = std::max(size.width(), size.height());
    for (const PaperFormat &format : kFormats) {
        const QSizeF formatSize = format.sizePt();
        if (std::abs(formatSize.width() - shorter) < kTolerance
            && std::abs(formatSize.height() - longer) < kTolerance) {
            return &format;
        }
    }
    return nullptr;
}

std::optional<QSizeF> parsePaperSize(QStringView text)
{
    if (const PaperFormat *format = findPaperFormat(text.trimmed()))
        return format->sizePt();

    static const QRegularExpression pattern(
        QStringLiteral(R"(^\s*(\d+(?:[.,]\d+)?)\s*(mm|cm|in|pt|")?\s*[x×*]\s*)"
                       R"((\d+(?:[.,]\d+)?)\s*(mm|cm|in|pt|")?\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = pattern.match(text.toString());
    if (!match.hasMatch())
        return std::nullopt;

    const QString secondUnit = match.captured(4);
    const QString firstUnit = match.captured(2).isEmpty() ? secondUnit : match.captured(2);
    const std::optional<double> width = parseLength(QString(match.captured(1) + firstUnit));
    const std::optional<double> height = parseLength(QString(match.captured(3) + secondUnit));
    if (!width || !height || *width <= 0.0 || *height <= 0.0)
        return std::nullopt;
    return QSizeF(*width, *height);
}

} // namespace pk::core
