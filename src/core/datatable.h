// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <optional>
#include <vector>

namespace pk::core {

// A table of text, such as a CSV file: named columns and rows of values, one row for each
// piece of a layout with variable data (core/fields.h).
struct DataTable
{
    QStringList columns;           // the names in the header row, trimmed
    std::vector<QStringList> rows; // each as long as `columns`

    int rowCount() const { return static_cast<int>(rows.size()); }
    // The column named `name`: the exact name first, then the same name in any case; -1
    // when there is none.
    int columnIndex(QStringView name) const;
    // The value in `row` and `column`; empty outside the table.
    QString value(int row, int column) const;
};

// A table may have this many rows, the pieces of one job.
inline constexpr int kMaxDataRows = 10000;

// The table in CSV text: UTF-8 with or without a byte order mark, the first row naming the
// columns. Values are parted by commas, semicolons (as spreadsheets write them where the
// comma is the decimal mark) or tabs, whichever the header row has most of outside quotes.
// A value in double quotes may hold the separator and line breaks, and "" stands for a
// quote. Lines end in LF or CRLF; blank lines are skipped. A row shorter than the header
// gets empty values, a longer one loses the values beyond it. nullopt, with `error` set,
// for text that is not UTF-8, has no header row, leaves a quote open or has more than
// kMaxDataRows rows.
std::optional<DataTable> parseCsv(const QByteArray &bytes, QString *error = nullptr);

} // namespace pk::core
