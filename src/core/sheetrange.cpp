// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/sheetrange.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <set>

namespace pk::core {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::core::SheetRange)
};

// A sheet number from 1 to `count`, as an index; nullopt with `error` set otherwise.
std::optional<int> sheetIndex(const QString &text, int count, QString *error)
{
    bool ok = false;
    const int number = text.toInt(&ok);
    if (!ok || number < 1) {
        *error = Tr::tr("“%1” is not a sheet number.").arg(text);
        return std::nullopt;
    }
    if (number > count) {
        *error = count == 1 ? Tr::tr("There is no sheet %1: the layout has 1 sheet.").arg(number)
                            : Tr::tr("There is no sheet %1: the layout has %2 sheets.")
                                  .arg(number)
                                  .arg(count);
        return std::nullopt;
    }
    return number - 1;
}

} // namespace

std::optional<std::vector<int>> parseSheetRange(QStringView text, const Layout &layout,
                                                QString *error)
{
    QString problem;
    const auto failed = [&] {
        if (error)
            *error = problem;
        return std::nullopt;
    };
    const int count = layout.sheetCount();
    // Dashes of any kind, with or without spaces round them, join a range.
    QString normalized = text.toString();
    normalized.replace(QRegularExpression(QStringLiteral("\\s*[-\u2013\u2014]\\s*")),
                       QStringLiteral("-"));
    const QStringList parts =
        normalized.split(QRegularExpression(QStringLiteral("[,;\\s]+")), Qt::SkipEmptyParts);

    std::set<int> chosen;
    if (parts.isEmpty()) {
        for (int i = 0; i < count; ++i)
            chosen.insert(i);
    }
    static const QRegularExpression range(QStringLiteral("^(\\d*)-(\\d*)$"));
    for (const QString &part : parts) {
        if (const QRegularExpressionMatch match = range.match(part); match.hasMatch()) {
            const QString from = match.captured(1);
            const QString to = match.captured(2);
            if (from.isEmpty() && to.isEmpty()) {
                problem = Tr::tr("“%1” is not a range of sheets.").arg(part);
                return failed();
            }
            const std::optional<int> first =
                from.isEmpty() ? std::optional<int>(0) : sheetIndex(from, count, &problem);
            if (!first)
                return failed();
            const std::optional<int> last =
                to.isEmpty() ? std::optional<int>(count - 1) : sheetIndex(to, count, &problem);
            if (!last)
                return failed();
            if (*first > *last) {
                problem = Tr::tr("The range %1 runs backwards.").arg(part);
                return failed();
            }
            for (int i = *first; i <= *last; ++i)
                chosen.insert(i);
            continue;
        }
        if (part.front().isDigit()) {
            const std::optional<int> index = sheetIndex(part, count, &problem);
            if (!index)
                return failed();
            chosen.insert(*index);
            continue;
        }
        const auto named = std::find_if(layout.sheets.cbegin(), layout.sheets.cend(),
                                        [&](const Sheet &sheet) {
                                            return !sheet.name.isEmpty()
                                                   && sheet.name.compare(part, Qt::CaseInsensitive)
                                                          == 0;
                                        });
        if (named == layout.sheets.cend()) {
            problem = Tr::tr("No sheet is called %1.").arg(part);
            return failed();
        }
        chosen.insert(static_cast<int>(named - layout.sheets.cbegin()));
    }
    return std::vector<int>(chosen.cbegin(), chosen.cend());
}

Layout selectSheets(const Layout &layout, const std::vector<int> &indices)
{
    Layout selected;
    selected.error = layout.error;
    selected.duplex = layout.duplex;
    selected.sheets.reserve(indices.size());
    for (int index : indices) {
        if (index >= 0 && index < layout.sheetCount())
            selected.sheets.push_back(layout.sheets[static_cast<size_t>(index)]);
    }
    return selected;
}

std::vector<int> unpairedSheets(const Layout &layout, const std::vector<int> &indices)
{
    std::vector<int> unpaired;
    if (!layout.duplex)
        return unpaired;
    const std::set<int> chosen(indices.cbegin(), indices.cend());
    const int count = layout.sheetCount();
    const auto isBack = [&layout, count](int index) {
        return index >= 0 && index < count && layout.sheets[static_cast<size_t>(index)].back;
    };
    for (int index : indices) {
        if (index < 0 || index >= count)
            continue;
        // A back goes with the sheet before it, a front with the back after it, if any.
        const int other = isBack(index) ? index - 1 : (isBack(index + 1) ? index + 1 : -1);
        if (other >= 0 && !chosen.contains(other))
            unpaired.push_back(index);
    }
    return unpaired;
}

QString sheetRangeText(const std::vector<int> &indices)
{
    QStringList parts;
    for (size_t i = 0; i < indices.size();) {
        size_t end = i;
        while (end + 1 < indices.size() && indices[end + 1] == indices[end] + 1)
            ++end;
        const int first = indices[i] + 1;
        const int last = indices[end] + 1;
        if (end == i)
            parts << QString::number(first);
        else if (end == i + 1)
            parts << QString::number(first) << QString::number(last);
        else
            parts << QStringLiteral("%1-%2").arg(first).arg(last);
        i = end + 1;
    }
    return parts.join(QStringLiteral(", "));
}

} // namespace pk::core
