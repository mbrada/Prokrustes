// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/application.h"
#include "app/mainwindow.h"

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QImage>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>

#include <algorithm>

using bb::app::languages;

namespace {

QStringList codes()
{
    QStringList result;
    for (const bb::app::Language &language : languages())
        result.append(language.code);
    return result;
}

// Takes the translations installTranslations() put on the application off it again.
void removeTranslations()
{
    for (QTranslator *translator : QCoreApplication::instance()->findChildren<QTranslator *>()) {
        QCoreApplication::removeTranslator(translator);
        delete translator;
    }
}

} // namespace

class TestTranslations : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_settingsDir;

private slots:
    void initTestCase()
    {
        QVERIFY(m_settingsDir.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("BleedBuddyTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_translations"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
        if (languages().size() == 1)
            QSKIP("Built without Qt Linguist, so in English only.");
    }
    void init() { QSettings().clear(); }
    void cleanup() { removeTranslations(); }

    void languagesAreBuiltIn()
    {
        QCOMPARE(codes(), (QStringList{QStringLiteral("en"), QStringLiteral("cs"),
                                       QStringLiteral("pl"), QStringLiteral("sk")}));
    }

    void everyLanguageTranslates_data()
    {
        QTest::addColumn<QString>("code");
        QTest::newRow("Czech") << QStringLiteral("cs");
        QTest::newRow("Polish") << QStringLiteral("pl");
        QTest::newRow("Slovak") << QStringLiteral("sk");
    }

    // The window, the layout code and the libraries under it all have their texts there.
    void everyLanguageTranslates()
    {
        QFETCH(QString, code);
        QTranslator translator;
        QVERIFY(translator.load(QStringLiteral(":/bleedbuddy/i18n/bleedbuddy_%1.qm").arg(code)));
        QCOMPARE(translator.language(), code);
        const std::pair<const char *, const char *> texts[] = {
            {"bb::app::MainWindow", "&File"},
            {"bb::app::MainWindow", "BleedBuddy switches to this language when it starts again."},
            {"bb::core", "The paper size must be positive."},
            {"bb::batch::PresetStore", "A4 poster 3×3"},
            {"bb::render", "ISO Coated v2 (FOGRA39)"},
        };
        for (const auto &[context, source] : texts) {
            const QString text = translator.translate(context, source);
            QVERIFY2(!text.isEmpty(), source);
        }
        QVERIFY(translator.translate("bb::app::MainWindow", "&File") != u"&File");
    }

    // The language chosen in the settings comes first; one BleedBuddy lacks does not count.
    void choosesTheLanguage()
    {
        QCOMPARE(bb::app::uiLanguage(QStringLiteral("sk")), QStringLiteral("sk"));
        QCOMPARE(bb::app::uiLanguage(QStringLiteral("en")), QStringLiteral("en"));
        QVERIFY(codes().contains(bb::app::uiLanguage(QStringLiteral("de"))));
        QVERIFY(!bb::app::installTranslations(QStringLiteral("en")));
        QVERIFY(QCoreApplication::instance()->findChildren<QTranslator *>().isEmpty());
    }

    void windowSpeaks_data() { everyLanguageTranslates_data(); }

    // With BB_TEST_ARTIFACTS, a screenshot shows whether the longer texts fit.
    void windowSpeaks()
    {
        QFETCH(QString, code);
        QVERIFY(bb::app::installTranslations(code));
        bb::app::MainWindow window;
        const QString file = window.menuBar()->actions().constFirst()->text();
        QVERIFY2(file != u"&File", qPrintable(file));
        QCOMPARE(file, QCoreApplication::translate("bb::app::MainWindow", "&File"));

        const QString artifacts = qEnvironmentVariable("BB_TEST_ARTIFACTS");
        if (artifacts.isEmpty())
            return;
        QTemporaryDir dir;
        QImage image(1600, 1200, QImage::Format_RGB32);
        image.fill(QColor(0x1d, 0x4e, 0x89));
        const QString path = dir.filePath(QStringLiteral("photo.png"));
        QVERIFY(image.save(path));
        window.resize(1100, 750);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.openImage(path));
        QTest::qWait(20);
        window.grab().save(QDir(artifacts).filePath(QStringLiteral("mainwindow-%1.png").arg(code)));
    }

    // View › Language keeps the choice for the next start and says so in that language.
    void languageMenu()
    {
        bb::app::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *menu = window.findChild<QMenu *>(QStringLiteral("languageMenu"));
        QVERIFY(menu);
        QStringList names;
        for (QAction *action : menu->actions()) {
            if (!action->isSeparator())
                names.append(action->text());
        }
        QCOMPARE(names.mid(1), (QStringList{QStringLiteral("English"), QStringLiteral("Čeština"),
                                            QStringLiteral("Polski"),
                                            QStringLiteral("Slovenčina")}));
        QVERIFY(menu->actions().constFirst()->isChecked()); // the system's language

        const auto actions = menu->actions();
        QAction *slovak = *std::find_if(actions.cbegin(), actions.cend(), [](QAction *action) {
            return action->text() == u"Slovenčina";
        });
        slovak->trigger();
        QCOMPARE(bb::app::languageSetting(), QStringLiteral("sk"));
        auto *message = window.findChild<QMessageBox *>(QStringLiteral("languageMessage"));
        QVERIFY(message);
        QTranslator slovakTexts;
        QVERIFY(slovakTexts.load(QStringLiteral(":/bleedbuddy/i18n/bleedbuddy_sk.qm")));
        QCOMPARE(message->text(),
                 slovakTexts.translate("bb::app::MainWindow",
                                       "BleedBuddy switches to this language when it starts "
                                       "again."));
        message->close();

        // Back to the system's language: the setting goes away.
        menu->actions().constFirst()->trigger();
        QVERIFY(bb::app::languageSetting().isEmpty());
        QVERIFY(!QSettings().contains(QStringLiteral("ui/language")));
    }
};

QTEST_MAIN(TestTranslations)
#include "tst_translations.moc"
