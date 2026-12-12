// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/printing.h"

#include <QPrintEngine>
#include <QPrinter>

#include <utility>

namespace pk::app {
namespace {

// Qt's PPK_CupsOptions (private/qcups_p.h), unchanged since Qt 5. Print engines without
// CUPS ignore it.
constexpr auto kCupsOptions = QPrintEngine::PrintEnginePropertyKey(0xfe00);

void setOption(QStringList &options, const QString &name, const QString &value)
{
    for (qsizetype i = 0; i + 1 < options.size(); i += 2) {
        if (options[i] == name) {
            options[i + 1] = value;
            return;
        }
    }
    options << name << value;
}

} // namespace

QStringList actualSizeOptions(QStringList options)
{
    setOption(options, QStringLiteral("print-scaling"), QStringLiteral("none"));
    setOption(options, QStringLiteral("fit-to-page"), QStringLiteral("false"));
    return options;
}

void printAtActualSize(QPrinter &printer)
{
    if (printer.outputFormat() != QPrinter::NativeFormat)
        return;
    QPrintEngine *engine = printer.printEngine();
    engine->setProperty(kCupsOptions,
                        actualSizeOptions(engine->property(kCupsOptions).toStringList()));
}

void printBothSides(QPrinter &printer, std::optional<core::DuplexFlip> duplex)
{
    if (!duplex)
        return;
    printer.setDuplex(*duplex == core::DuplexFlip::LongEdge ? QPrinter::DuplexLongSide
                                                            : QPrinter::DuplexShortSide);
}

} // namespace pk::app
