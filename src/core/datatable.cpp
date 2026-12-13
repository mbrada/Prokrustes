// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/datatable.h"

#include <QCoreApplication>
#include <QStringDecoder>

#include <algorithm>
#include <array>

namespace pk::core {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::core::DataTable)
};

// On a tie the one text holds least often wins: a tab, then a semicolon, then a comma.
constexpr std::array<char16_t, 3> kSeparators{u'\t', u';', u','};

// The separator the first line has most of outside quotes; a comma when it has none.
char16_t separatorOf(QStringView text)
{
    std::array<int, kSeparators.size()> counts{};
    bool quoted = false;
    for (const QChar c : text) {
        if (c == u'"') {
            quoted = !quoted;
        } else if (!quoted && (c == u'\n' || c == u'\r')) {
            break;
        } else if (!quoted) {
            for (size_t i = 0; i < kSeparators.size(); ++i)
                counts[i] += c == kSeparators[i] ? 1 : 0;
        }
    }
    const auto most = std::max_element(counts.begin(), counts.end());
    return *most == 0 ? u',' : kSeparators[static_cast<size_t>(most - counts.begin())];
}

} // namespace

int DataTable::columnIndex(QStringView name) const
{
    const QStringView wanted = name.trimmed();
    for (qsizetype i = 0; i < columns.size(); ++i) {
        if (columns[i] == wanted)
            return static_cast<int>(i);
    }
    for (qsizetype i = 0; i < columns.size(); ++i) {
        if (columns[i].compare(wanted, Qt::CaseInsensitive) == 0)
            return static_cast<int>(i);
    }
    return -1;
}

QString DataTable::value(int row, int column) const
{
    if (row < 0 || row >= rowCount() || column < 0)
        return {};
    return rows[static_cast<size_t>(row)].value(column);
}

std::optional<DataTable> parseCsv(const QByteArray &bytes, QString *error)
{
    const auto failed = [error](const QString &message) {
        if (error)
            *error = message;
        return std::nullopt;
    };
    QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString text = decoder.decode(bytes);
    if (decoder.hasError())
        return failed(Tr::tr("The file is not UTF-8 text: save it as CSV in UTF-8."));
    // The decoder drops a byte order mark at the start.

    const char16_t separator = separatorOf(text);
    std::vector<QStringList> records;
    QStringList record;
    QString value;
    bool quoted = false;     // inside a quoted value
    bool wasQuoted = false;  // the value began with a quote, so its spaces are its own
    bool lineHasText = false;
    const auto endValue = [&] {
        record << (wasQuoted ? value : value.trimmed());
        value.clear();
        wasQuoted = false;
    };
    const auto endRecord = [&] {
        endValue();
        if (lineHasText)
            records.push_back(record);
        record.clear();
        lineHasText = false;
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (quoted) {
            if (c != u'"') {
                value += c;
            } else if (i + 1 < text.size() && text[i + 1] == u'"') {
                value += c;
                ++i;
            } else {
                quoted = false;
            }
            continue;
        }
        if (c == u'"' && value.trimmed().isEmpty() && !wasQuoted) {
            value.clear();
            quoted = true;
            wasQuoted = true;
            lineHasText = true;
        } else if (c == separator) {
            endValue();
            lineHasText = true;
        } else if (c == u'\r' || c == u'\n') {
            if (c == u'\r' && i + 1 < text.size() && text[i + 1] == u'\n')
                ++i;
            endRecord();
        } else if (wasQuoted) {
            // Text after the closing quote belongs to the value, as spreadsheets read it.
            if (!c.isSpace())
                value += c;
        } else {
            value += c;
            lineHasText = lineHasText || !c.isSpace();
        }
        if (static_cast<int>(records.size()) > kMaxDataRows + 1)
            return failed(Tr::tr("The file has more than %L1 rows.").arg(kMaxDataRows));
    }
    if (quoted)
        return failed(Tr::tr("A quote is not closed: a value that begins with \" must end "
                             "with \"."));
    endRecord();
    if (records.empty())
        return failed(Tr::tr("The file has no header row naming the columns."));
    if (static_cast<int>(records.size()) - 1 > kMaxDataRows)
        return failed(Tr::tr("The file has more than %L1 rows.").arg(kMaxDataRows));

    DataTable table;
    table.columns = records.front();
    const qsizetype width = table.columns.size();
    for (size_t r = 1; r < records.size(); ++r) {
        QStringList &row = records[r];
        if (row.size() > width)
            row.resize(width);
        while (row.size() < width)
            row << QString();
        table.rows.push_back(std::move(row));
    }
    return table;
}

} // namespace pk::core
