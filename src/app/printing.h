// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QStringList>

class QPrinter;

namespace bb::app {

// CUPS options that make a printer print at actual size instead of fitting the page into
// its printable area: `options` with "print-scaling" set to "none" and "fit-to-page" to
// "false". Options are name, value pairs, as Qt keeps them.
QStringList actualSizeOptions(QStringList options);

// Asks `printer` to print at actual size, after the print dialog has set its options.
// Only CUPS takes these options; other systems print at actual size in full-page mode.
void printAtActualSize(QPrinter &printer);

} // namespace bb::app
