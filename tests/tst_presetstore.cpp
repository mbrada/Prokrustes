// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "batch/presetstore.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace pk;

namespace {

// The presets Prokrustes comes with.
constexpr int kBuiltIn = 11;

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
    void repeatsFillSheets_data();
    void repeatsFillSheets();
    void labelPresetsHitTheLabels_data();
    void labelPresetsHitTheLabels();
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
    QCOMPARE(presets.size(), size_t(kBuiltIn));
    const std::vector<core::GridImage> images(7,
                                              core::GridImage{QSizeF(3000, 2000), {}, {}, {}, {}});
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

    // A5 pages fill the halves of A4 at their size, printed on both sides.
    const core::LayoutPreset &booklet = presets[presets.size() - 2];
    QCOMPARE(booklet.mode, core::LayoutMode::Booklet);
    QCOMPARE(batch::presetKey(booklet.name), QStringLiteral("a5-booklet-on-a4"));
    const std::vector<core::GridImage> pages(6,
                                             core::GridImage{QSizeF(1485, 2100), {}, {}, {}, {}});
    const core::Layout layout = core::presetLayout(booklet, pages);
    QCOMPARE(layout.sheetCount(), 4);
    QCOMPARE(layout.duplex, std::optional(core::DuplexFlip::ShortEdge));
    const QRectF page = layout.sheets[0].placements[0].trim;
    QVERIFY(qAbs(page.width() - core::mmToPt(148.5)) < 0.01);
    QVERIFY(qAbs(page.height() - core::mmToPt(210.0)) < 0.01);
    QVERIFY(core::missingMarks(layout, booklet.marks, booklet.mode).cropMarks == false);

    // A6 pages fill the quarters of an upright A4 sheet folded twice.
    const core::LayoutPreset &quarto = presets.back();
    QCOMPARE(quarto.mode, core::LayoutMode::Booklet);
    QCOMPARE(quarto.booklet.folds, 2);
    QCOMPARE(batch::presetKey(quarto.name), QStringLiteral("a6-booklet-quarto-on-a4"));
    const std::vector<core::GridImage> small(6,
                                             core::GridImage{QSizeF(1050, 1480), {}, {}, {}, {}});
    const core::Layout folded = core::presetLayout(quarto, small);
    QCOMPARE(folded.sheetCount(), 2);
    QCOMPARE(folded.duplex, std::optional(core::DuplexFlip::LongEdge));
    QCOMPARE(folded.sheets[0].size, QSizeF(core::mmToPt(210.0), core::mmToPt(297.0)));
    for (const core::Placement &placement : folded.sheets[0].placements) {
        QVERIFY(qAbs(placement.trim.width() - core::mmToPt(105.0)) < 0.01);
        QVERIFY(qAbs(placement.trim.height() - core::mmToPt(148.0)) < 0.01);
    }
    QVERIFY(core::missingMarks(folded, quarto.marks, quarto.mode).cropMarks == false);
}

void TestPresetStore::repeatsFillSheets_data()
{
    QTest::addColumn<int>("preset");
    QTest::addColumn<int>("perSheet");
    QTest::addColumn<bool>("cropMarks");
    QTest::addColumn<bool>("cutLines");
    QTest::newRow("business cards") << 3 << 10 << true << false;
    QTest::newRow("ID photos") << 4 << 8 << false << true;
}

void TestPresetStore::repeatsFillSheets()
{
    QFETCH(int, preset);
    QFETCH(int, perSheet);
    QFETCH(bool, cropMarks);
    QFETCH(bool, cutLines);
    const core::LayoutPreset repeated = batch::builtInPresets().at(static_cast<size_t>(preset));
    const std::vector<core::GridImage> images(2,
                                              core::GridImage{QSizeF(1000, 1300), {}, {}, {}, {}});
    const core::Layout layout = core::presetLayout(repeated, images);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    // A sheet of each.
    QCOMPARE(layout.sheetCount(), 2);
    for (int index = 0; index < 2; ++index) {
        const core::Sheet &sheet = layout.sheets[static_cast<size_t>(index)];
        QCOMPARE(static_cast<int>(sheet.placements.size()), perSheet);
        for (const core::Placement &placement : sheet.placements)
            QCOMPARE(placement.image, index);
        // Marks on every side of the block, as far as the preset asks for them.
        QCOMPARE(sheet.cropMarks.size(), cropMarks ? size_t(2 * (3 + 6)) : size_t(0));
        QCOMPARE(!sheet.cutLines.empty(), cutLines);
    }
}

void TestPresetStore::labelPresetsHitTheLabels_data()
{
    // The first label's top-left corner and the distance to the next label across and
    // down, in mm, from the makers' templates; the label sheets come after the ID photos.
    QTest::addColumn<int>("preset");
    QTest::addColumn<int>("columns");
    QTest::addColumn<int>("rows");
    QTest::addColumn<QPointF>("first");
    QTest::addColumn<QSizeF>("pitch");
    QTest::newRow("L7160") << 5 << 3 << 7 << QPointF(7.21, 15.15) << QSizeF(66.04, 38.1);
    QTest::newRow("L7163") << 6 << 2 << 7 << QPointF(4.67, 15.15) << QSizeF(101.6, 38.1);
    QTest::newRow("3474") << 7 << 3 << 8 << QPointF(0.0, 0.0) << QSizeF(70.0, 37.125);
    QTest::newRow("5160") << 8 << 3 << 10 << QPointF(0.1875 * 25.4, 0.5 * 25.4)
                          << QSizeF(2.75 * 25.4, 25.4);
}

void TestPresetStore::labelPresetsHitTheLabels()
{
    QFETCH(int, preset);
    QFETCH(int, columns);
    QFETCH(int, rows);
    QFETCH(QPointF, first);
    QFETCH(QSizeF, pitch);
    const core::LayoutPreset sheet = batch::builtInPresets().at(static_cast<size_t>(preset));
    QVERIFY(sheet.name.startsWith(QStringLiteral("Labels ")));
    // Pictures of either shape, so that turning cells would show.
    for (const QSizeF picture : {QSizeF(3000, 2000), QSizeF(2000, 3000)}) {
        const core::Layout layout =
            core::presetLayout(sheet, {core::GridImage{picture, {}, {}, {}, {}}});
        QVERIFY2(layout.isValid(), qPrintable(layout.error));
        QCOMPARE(layout.sheetCount(), 1);
        const core::Sheet &page = layout.sheets[0];
        QVERIFY(page.size.width() < page.size.height());
        QCOMPARE(static_cast<int>(page.placements.size()), columns * rows);
        const double tolerance = core::mmToPt(0.01);
        const QRectF &a = page.placements[0].trim;
        const QRectF &b = page.placements[1].trim;
        QVERIFY(qAbs(a.left() - core::mmToPt(first.x())) < tolerance);
        QVERIFY(qAbs(a.top() - core::mmToPt(first.y())) < tolerance);
        QVERIFY(qAbs(b.left() - a.left() - core::mmToPt(pitch.width())) < tolerance);
        const QRectF &below = page.placements[static_cast<size_t>(columns)].trim;
        QVERIFY(qAbs(below.top() - a.top() - core::mmToPt(pitch.height())) < tolerance);
        QVERIFY(page.cropMarks.empty() && page.cutLines.empty());
    }
}

void TestPresetStore::savesListsAndRemoves()
{
    QTemporaryDir dir;
    const batch::PresetStore store(dir.filePath(QStringLiteral("presets")));
    QCOMPARE(names(store.presets()).mid(0, 3),
             QStringList({QStringLiteral("A4 poster 3×3"), QStringLiteral("10×15 cm borderless"),
                          QStringLiteral("A4 contact sheet")}));
    QCOMPARE(names(store.presets()).size(), kBuiltIn);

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
    QCOMPARE(names(presets).mid(kBuiltIn),
             QStringList({QStringLiteral("Passport 9"), QStringLiteral("Passport 10")}));
    QVERIFY(presets[kBuiltIn - 1].isBuiltIn());
    QVERIFY(!presets[kBuiltIn].isBuiltIn());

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
    QCOMPARE(store.presets().size(), size_t(kBuiltIn + 2));
    QVERIFY(!store.find(u"Passport 9")->preset.grid.autoRotate);

    QVERIFY(store.remove(u"passport 9"));
    QCOMPARE(names(store.presets()).mid(kBuiltIn), QStringList(QStringLiteral("Passport 10")));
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
    writeFile(dir.filePath(QStringLiteral("other.json")), "{\"format\": \"prokrustes-job\"}");
    writeFile(dir.filePath(QStringLiteral("unnamed.json")),
              R"({"format": "prokrustes-preset", "version": 1, "mode": "photo"})");
    const batch::PresetStore store(dir.path());
    QStringList problems;
    const std::vector<batch::StoredPreset> presets = store.presets(&problems);
    QCOMPARE(names(presets).mid(kBuiltIn), QStringList(QStringLiteral("unnamed")));
    QCOMPARE(problems.size(), 2);
    QVERIFY2(problems[0].contains(u"broken.json: This is not JSON"), qPrintable(problems[0]));
    QVERIFY2(problems[1].endsWith(u"other.json: This is not a Prokrustes preset."),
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
