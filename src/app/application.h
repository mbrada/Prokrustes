// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QIcon>
#include <QList>
#include <QString>

namespace pk::app {

// The reverse-DNS name of the desktop file, the icon and the AppStream metadata
// (packaging/linux); Wayland compositors find the icon and the name through it.
QString applicationId();

// The Prokrustes icon at every size it is drawn at, 16 to 512 px (src/app/icons).
QIcon applicationIcon();

// A language of the user interface: its code, such as "cs", and its name in itself.
struct Language
{
    QString code;
    QString name;
};

// English, and the languages Prokrustes has a translation for (translations/), as built in.
QList<Language> languages();

// The language the user chose (View › Language), kept in the settings; empty for the
// system's language.
QString languageSetting();
void setLanguageSetting(const QString &code);

// The language to speak: `chosen` if Prokrustes has it, else the first of the system's
// preferred languages it has, else English.
QString uiLanguage(const QString &chosen);

// Installs Prokrustes's translation for `code`, and Qt's own for its buttons and dialogs,
// on the application. Nothing for English. Returns whether Prokrustes's was found.
bool installTranslations(const QString &code);

} // namespace pk::app
