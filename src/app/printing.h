// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"

#include <QStringList>

#include <optional>

class QPrinter;

namespace pk::app {

// CUPS options that make a printer print at actual size instead of fitting the page into
// its printable area: `options` with "print-scaling" set to "none" and "fit-to-page" to
// "false". Options are name, value pairs, as Qt keeps them.
QStringList actualSizeOptions(QStringList options);

// Asks `printer` to print at actual size, after the print dialog has set its options.
// Only CUPS takes these options; other systems print at actual size in full-page mode.
void printAtActualSize(QPrinter &printer);

// Sets `printer` to print on both sides of the paper, turning it over on `duplex`, for a
// layout with backs; leaves it as it is for one printed on one side. Call it before the
// print dialog, which shows the setting and lets the user change it.
void printBothSides(QPrinter &printer, std::optional<core::DuplexFlip> duplex);

} // namespace pk::app
