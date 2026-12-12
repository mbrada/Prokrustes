// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/application.h"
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
    QApplication::setDesktopFileName(bb::app::applicationId());
    QApplication::setWindowIcon(bb::app::applicationIcon());
    bb::app::installTranslations(bb::app::uiLanguage(bb::app::languageSetting()));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QApplication::translate("main", "Print layout studio for posters, photos, grids and "
                                        "contact sheets."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(
        QStringLiteral("images"),
        QApplication::translate("main", "Images to open, or a job file (.bbjob)."),
        QStringLiteral("[image...]"));
    parser.process(app);

    bb::app::MainWindow window;
    window.resize(1100, 750);
    const QStringList images = parser.positionalArguments();
    if (images.size() == 1 && images.constFirst().endsWith(QStringLiteral(".bbjob"))) {
        QString error;
        if (!window.openJob(images.constFirst(), &error))
            qWarning("Cannot open %s: %s", qPrintable(QDir::toNativeSeparators(images.constFirst())),
                     qPrintable(error));
    } else if (images.size() == 1) {
        QString error;
        if (!window.openImage(images.constFirst(), &error))
            qWarning("Cannot open %s: %s", qPrintable(QDir::toNativeSeparators(images.constFirst())),
                     qPrintable(error));
    } else {
        window.addImages(images); // read in the background; unreadable ones say so in the list
    }
    window.show();
    return app.exec();
}
