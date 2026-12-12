// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/application.h"

#include <QCoreApplication>
#include <QFile>
#include <QLibraryInfo>
#include <QLocale>
#include <QSettings>
#include <QTranslator>

#include <algorithm>

namespace bb::app {
namespace {

constexpr auto kLanguageKey = "ui/language";

QString translationFile(const QString &code)
{
    return QStringLiteral(":/bleedbuddy/i18n/bleedbuddy_%1.qm").arg(code);
}

} // namespace

QString applicationId()
{
    return QStringLiteral(BLEEDBUDDY_APP_ID);
}

QIcon applicationIcon()
{
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 64, 128, 256, 512})
        icon.addFile(QStringLiteral(":/bleedbuddy/icons/bleedbuddy-%1.png").arg(size),
                     QSize(size, size));
    return icon;
}

QList<Language> languages()
{
    const QList<Language> all = {
        {QStringLiteral("en"), QStringLiteral("English")},
        {QStringLiteral("cs"), QStringLiteral("Čeština")},
        {QStringLiteral("pl"), QStringLiteral("Polski")},
        {QStringLiteral("sk"), QStringLiteral("Slovenčina")},
    };
    QList<Language> built;
    for (const Language &language : all) {
        if (language.code == u"en" || QFile::exists(translationFile(language.code)))
            built.append(language);
    }
    return built;
}

QString languageSetting()
{
    return QSettings().value(QLatin1StringView(kLanguageKey)).toString();
}

void setLanguageSetting(const QString &code)
{
    QSettings settings;
    if (code.isEmpty())
        settings.remove(QLatin1StringView(kLanguageKey));
    else
        settings.setValue(QLatin1StringView(kLanguageKey), code);
}

QString uiLanguage(const QString &chosen)
{
    const QList<Language> known = languages();
    const auto has = [&known](const QString &code) {
        return std::any_of(known.cbegin(), known.cend(),
                           [&code](const Language &language) { return language.code == code; });
    };
    if (!chosen.isEmpty() && has(chosen))
        return chosen;
    // In the order the user prefers them, so that English before Czech stays English.
    for (const QString &name : QLocale::system().uiLanguages()) {
        const QString code = QLocale(name).name().section(u'_', 0, 0);
        if (has(code))
            return code;
    }
    return QStringLiteral("en");
}

bool installTranslations(const QString &code)
{
    if (code == u"en")
        return false;
    auto *app = QCoreApplication::instance();
    auto *own = new QTranslator(app);
    if (!own->load(translationFile(code))) {
        delete own;
        return false;
    }
    QCoreApplication::installTranslator(own);

    // Qt's catalogue: qt_<code> collects the modules where Qt installs or windeployqt
    // deploys translations, qtbase_<code> where only that one is.
    const QString folder = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
    auto *qt = new QTranslator(app);
    if (qt->load(QStringLiteral("qt_") + code, folder)
        || qt->load(QStringLiteral("qtbase_") + code, folder))
        QCoreApplication::installTranslator(qt);
    else
        delete qt;
    return true;
}

} // namespace bb::app
