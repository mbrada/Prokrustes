// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "batch/presetstore.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace bb;

namespace {

QStringList names(const std::vector<batch::StoredPreset> &presets)
{
    QStringList list;
    for (const batch::StoredPreset &preset : presets)
        list << preset.preset.name;
    return list;
}

void writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}

} // namespace

class TestPresetStore : public QObject
{
    Q_OBJECT

private slots:
    void keys_data();
    void keys();
    void builtInPresetsLayOut();
    void savesListsAndRemoves();
    void refusesBadNames();
    void reportsBrokenFiles();
    void readsAndWritesFiles();
};

void TestPresetStore::keys_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("key");
    QTest::newRow("built-in") << QStringLiteral("A4 poster 3×3") << QStringLiteral("a4-poster-3x3");
    QTest::newRow("punctuation") << QStringLiteral("  Wall: big, glossy! ")
                                 << QStringLiteral("wall-big-glossy");
    QTest::newRow("letters") << QStringLiteral("Svatba – výběr") << QStringLiteral("svatba-výběr");
    QTest::newRow("key") << QStringLiteral("a4-poster-3x3") << QStringLiteral("a4-poster-3x3");
    QTest::newRow("nothing") << QStringLiteral(" – ") << QString();
}

void TestPresetStore::keys()
{
    QFETCH(QString, name);
    QFETCH(QString, key);
    QCOMPARE(batch::presetKey(name), key);
}

void TestPresetStore::builtInPresetsLayOut()
{
    const std::vector<core::LayoutPreset> presets = batch::builtInPresets();
    QCOMPARE(presets.size(), size_t(3));
    const std::vector<core::GridImage> images(7, core::GridImage{QSizeF(3000, 2000), {}, {}});
    for (const core::LayoutPreset &preset : presets) {
        const core::Layout layout = core::presetLayout(preset, images);
        QVERIFY2(layout.isValid(), qPrintable(preset.name + QStringLiteral(": ") + layout.error));
        // Each survives a file.
        const std::optional<core::LayoutPreset> read =
            core::presetFromJson(core::presetToJson(preset));
        QVERIFY(read);
        QCOMPARE(core::presetToJson(*read), core::presetToJson(preset));
    }
    QCOMPARE(core::presetLayout(presets[0], images).sheetCount(), 9);
    QCOMPARE(core::presetLayout(presets[1], images).sheets[0].size,
             QSizeF(core::mmToPt(150.0), core::mmToPt(100.0)));
    QCOMPARE(presets[2].mode, core::LayoutMode::Contact);
}

void TestPresetStore::savesListsAndRemoves()
{
    QTemporaryDir dir;
    const batch::PresetStore store(dir.filePath(QStringLiteral("presets")));
    QCOMPARE(names(store.presets()),
             QStringList({QStringLiteral("A4 poster 3×3"), QStringLiteral("10×15 cm borderless"),
                          QStringLiteral("A4 contact sheet")}));

    core::LayoutPreset grid;
    grid.mode = core::LayoutMode::Grid;
    grid.name = QStringLiteral(" Passport 10 ");
    grid.grid.cells.cells = core::GridCells::Size;
    grid.grid.cells.cellSize = QSizeF(core::mmToPt(35.0), core::mmToPt(45.0));
    QString error;
    QVERIFY2(store.save(grid, &error), qPrintable(error));
    grid.name = QStringLiteral("Passport 9");
    QVERIFY(store.save(grid));
    QVERIFY(QFile::exists(dir.filePath(QStringLiteral("presets/passport-10.json"))));

    const std::vector<batch::StoredPreset> presets = store.presets();
    QCOMPARE(names(presets).mid(3),
             QStringList({QStringLiteral("Passport 9"), QStringLiteral("Passport 10")}));
    QVERIFY(presets[0].isBuiltIn());
    QVERIFY(!presets[3].isBuiltIn());

    const std::optional<batch::StoredPreset> found = store.find(u"PASSPORT-10");
    QVERIFY(found);
    QCOMPARE(found->preset.name, QStringLiteral("Passport 10"));
    QCOMPARE(found->preset.grid.cells.cells, core::GridCells::Size);
    QVERIFY(store.find(u"a4 poster 3x3"));
    QVERIFY(!store.find(u"passport"));

    // Saving under the same key replaces the preset.
    grid.name = QStringLiteral("passport 9");
    grid.grid.autoRotate = false;
    QVERIFY(store.save(grid));
    QCOMPARE(store.presets().size(), size_t(5));
    QVERIFY(!store.find(u"Passport 9")->preset.grid.autoRotate);

    QVERIFY(store.remove(u"passport 9"));
    QCOMPARE(names(store.presets()).mid(3), QStringList(QStringLiteral("Passport 10")));
    QVERIFY(!store.remove(u"passport 9", &error));
    QCOMPARE(error, QStringLiteral("There is no preset “passport 9”."));
    QVERIFY(!store.remove(u"A4 contact sheet", &error));
    QCOMPARE(error, QStringLiteral("“A4 contact sheet” is built in and cannot be deleted."));
}

void TestPresetStore::refusesBadNames()
{
    QTemporaryDir dir;
    const batch::PresetStore store(dir.path());
    core::LayoutPreset preset;
    QString error;
    QVERIFY(!store.save(preset, &error));
    QCOMPARE(error, QStringLiteral("A preset needs a name with a letter or a digit."));
    preset.name = QStringLiteral("a4 poster 3x3");
    QVERIFY(!store.save(preset, &error));
    QCOMPARE(error,
             QStringLiteral("“A4 poster 3×3” is the name of a built-in preset: choose another one."));
}

void TestPresetStore::reportsBrokenFiles()
{
    QTemporaryDir dir;
    writeFile(dir.filePath(QStringLiteral("broken.json")), "{\"format\": ");
    writeFile(dir.filePath(QStringLiteral("other.json")), "{\"format\": \"bleedbuddy-job\"}");
    writeFile(dir.filePath(QStringLiteral("unnamed.json")),
              R"({"format": "bleedbuddy-preset", "version": 1, "mode": "photo"})");
    const batch::PresetStore store(dir.path());
    QStringList problems;
    const std::vector<batch::StoredPreset> presets = store.presets(&problems);
    QCOMPARE(names(presets).mid(3), QStringList(QStringLiteral("unnamed")));
    QCOMPARE(problems.size(), 2);
    QVERIFY2(problems[0].contains(u"broken.json: This is not JSON"), qPrintable(problems[0]));
    QVERIFY2(problems[1].endsWith(u"other.json: This is not a BleedBuddy preset."),
             qPrintable(problems[1]));
}

void TestPresetStore::readsAndWritesFiles()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("wall.json"));
    core::LayoutPreset preset = batch::builtInPresets().front();
    preset.name = QStringLiteral("Wall");
    QString error;
    QVERIFY2(batch::writePresetFile(path, preset, &error), qPrintable(error));
    const std::optional<core::LayoutPreset> read = batch::readPresetFile(path, &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(core::presetToJson(*read), core::presetToJson(preset));

    QVERIFY(!batch::readPresetFile(dir.filePath(QStringLiteral("missing.json")), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!batch::writePresetFile(dir.filePath(QStringLiteral("no/such/folder.json")), preset,
                                    &error));
    QVERIFY(!error.isEmpty());
}

QTEST_GUILESS_MAIN(TestPresetStore)
#include "tst_presetstore.moc"
