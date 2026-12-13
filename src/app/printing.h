// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"

#include <QMarginsF>
#include <QSizeF>
#include <QStringList>

#include <optional>

class QPrinter;
class QWidget;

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

// Asks which printer and paper to print on, the same for the window and batches: starts from
// the printer used last (rememberPrinter()) while it is there and paper of `paperSize`, sets
// both sides for `duplex` (printBothSides()), shows the print dialog titled `title` over
// `parent` and asks for actual size (printAtActualSize()). False when cancelled.
bool askForPrinter(QPrinter &printer, QWidget *parent, const QString &title, QSizeF paperSize,
                   std::optional<core::DuplexFlip> duplex = std::nullopt);

// The printer's hardware margins for the paper upright, as it feeds, in points: what
// core::printerLayout() lays out clear of. Some systems give them for the orientation of
// the page layout, so that is set upright first; rendering sets each sheet's own again.
QMarginsF uprightHardwareMargins(QPrinter &printer);

// Keeps the printer that printed, for askForPrinter() to start from next time; printing to
// a PDF file leaves the one kept.
void rememberPrinter(const QPrinter &printer);

} // namespace pk::app
