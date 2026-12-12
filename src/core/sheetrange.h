// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"

#include <QString>
#include <QStringView>

#include <optional>
#include <vector>

namespace pk::core {

// The sheets of `layout` that `text` asks for, as indices into layout.sheets in ascending
// order, each once: sheet numbers from 1 ("3"), ranges ("2-5", "7-" to the last, "-3" from
// the first) and sheet names ("B3" for a poster, in any case), separated by commas or
// spaces. Text with none of them asks for every sheet. nullopt, with `error` set, for
// anything else and for a sheet the layout does not have.
std::optional<std::vector<int>> parseSheetRange(QStringView text, const Layout &layout,
                                                QString *error = nullptr);

// `layout` with only the sheets at `indices`, in that order.
Layout selectSheets(const Layout &layout, const std::vector<int> &indices);

// The sheets at `indices` (ascending) of a layout printed on both sides whose other side
// is not among them, so that a printer printing both sides would put another sheet behind
// them; empty for a layout printed on one side.
std::vector<int> unpairedSheets(const Layout &layout, const std::vector<int> &indices);

// The sheets at `indices` (ascending) as people number them: "1-3, 5".
QString sheetRangeText(const std::vector<int> &indices);

} // namespace pk::core
