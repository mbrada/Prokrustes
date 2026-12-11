// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    // Settings live under this name: ~/.config/BleedBuddy/BleedBuddy.conf, or the registry.
    QApplication::setOrganizationName(QStringLiteral("BleedBuddy"));
    QApplication::setApplicationName(QStringLiteral("BleedBuddy"));
    QApplication::setApplicationVersion(QStringLiteral(BLEEDBUDDY_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("bleedbuddy"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QApplication::translate("main", "Print layout studio for posters and contact sheets."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("image"),
                                 QApplication::translate("main", "Image to open."),
                                 QStringLiteral("[image]"));
    parser.process(app);

    bb::app::MainWindow window;
    window.resize(1100, 750);
    if (const QStringList images = parser.positionalArguments(); !images.isEmpty()) {
        QString error;
        if (!window.openImage(images.constFirst(), &error))
            qWarning("Cannot open %s: %s", qPrintable(QDir::toNativeSeparators(images.constFirst())),
                     qPrintable(error));
    }
    window.show();
    return app.exec();
}
