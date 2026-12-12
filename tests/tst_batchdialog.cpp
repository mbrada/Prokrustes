// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/batchdialog.h"
#include "app/mainwindow.h"
#include "batch/presetstore.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace bb;

namespace {

std::vector<batch::BatchImage> writePhotos(const QTemporaryDir &dir, int count)
{
    std::vector<batch::BatchImage> images;
    QImage image(600, 400, QImage::Format_RGB32);
    image.fill(QColor(200, 120, 60));
    for (int i = 0; i < count; ++i) {
        const QString path = dir.filePath(QStringLiteral("photo%1.png").arg(i + 1));
        image.save(path);
        images.push_back({path, {}});
    }
    return images;
}

core::LayoutPreset posterOnTwoByTwo()
{
    core::LayoutPreset preset;
    preset.poster.sizing = core::PosterSizing::Sheets;
    preset.poster.columns = 2;
    preset.poster.rows = 2;
    return preset;
}

// Saves a picture of the widget when BB_TEST_ARTIFACTS names a folder.
void saveScreenshot(QWidget &widget, const QString &name)
{
    const QString folder = qEnvironmentVariable("BB_TEST_ARTIFACTS");
    if (folder.isEmpty())
        return;
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));
    QVERIFY(widget.grab().save(QDir(folder).filePath(name)));
}

template <typename T>
T *child(const QWidget &parent, const char *name)
{
    return parent.findChild<T *>(QLatin1StringView(name));
}

} // namespace

class TestBatchDialog : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_settingsDir;

private slots:
    void initTestCase()
    {
        QVERIFY(m_settingsDir.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("BleedBuddyTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_batchdialog"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    }
    void init() { QSettings().clear(); }

    void offersPresetsAndOutputs();
    void runsInTheBackground();
    void listsWhatWentWrong();
    void stopsWhenAsked();
    void windowOpensItForTheList();
};

void TestBatchDialog::offersPresetsAndOutputs()
{
    QTemporaryDir dir;
    const batch::PresetStore store(dir.filePath(QStringLiteral("presets")));
    app::BatchDialog dialog(writePhotos(dir, 2), posterOnTwoByTwo(), store);
    auto *preset = child<QComboBox>(dialog, "batchPreset");
    auto *output = child<QComboBox>(dialog, "batchOutput");
    QVERIFY(preset && output);
    QCOMPARE(preset->count(), 1 + static_cast<int>(batch::builtInPresets().size()));
    QCOMPARE(preset->itemText(0), QStringLiteral("Current settings (poster)"));
    QCOMPARE(preset->itemText(3), QStringLiteral("A4 contact sheet"));

    batch::BatchSpec spec = dialog.spec();
    QCOMPARE(spec.images.size(), size_t(2));
    QCOMPARE(spec.preset.poster.columns, 2);
    QCOMPARE(spec.output, batch::BatchOutput::PdfFiles);
    QCOMPARE(QFileInfo(spec.target).absoluteFilePath(), QFileInfo(dir.path()).absoluteFilePath());
    QCOMPARE(spec.nameTemplate, QStringLiteral("{name}-{mode}.pdf"));
    QVERIFY(child<QLineEdit>(dialog, "batchTemplate")->isVisibleTo(&dialog));

    preset->setCurrentIndex(3);
    output->setCurrentIndex(1);
    child<QLineEdit>(dialog, "batchFile")->setText(dir.filePath(QStringLiteral("all")));
    spec = dialog.spec();
    QCOMPARE(spec.preset.name, QStringLiteral("A4 contact sheet"));
    QCOMPARE(spec.output, batch::BatchOutput::CombinedPdf);
    QCOMPARE(spec.target, dir.filePath(QStringLiteral("all.pdf")));
    QVERIFY(!child<QLineEdit>(dialog, "batchTemplate")->isVisibleTo(&dialog));
}

void TestBatchDialog::runsInTheBackground()
{
    QTemporaryDir dir;
    const batch::PresetStore store(dir.filePath(QStringLiteral("presets")));
    app::BatchDialog dialog(writePhotos(dir, 3), posterOnTwoByTwo(), store);
    child<QLineEdit>(dialog, "batchFolder")->setText(dir.filePath(QStringLiteral("out")));
    child<QLineEdit>(dialog, "batchTemplate")->setText(QStringLiteral("{n}"));
    QSignalSpy finished(&dialog, &app::BatchDialog::batchFinished);

    // A small batch may be done before the test looks; the signal comes through the event
    // loop either way.
    dialog.start();
    QVERIFY(finished.wait(30000));
    QVERIFY(!dialog.isRunning());

    const batch::BatchReport &report = dialog.report();
    QVERIFY(report.succeeded());
    QCOMPARE(report.outputs.size(), 3);
    QCOMPARE(QFileInfo(report.outputs[2]).fileName(), QStringLiteral("3.pdf"));
    QCOMPARE(report.sheets, 3 * 4);
    auto *progress = child<QProgressBar>(dialog, "batchProgress");
    QCOMPARE(progress->value(), progress->maximum());
    // 600 px across a poster of two A4 sheets are far below 150 dpi: printed all the same,
    // and named.
    QCOMPARE(report.softImages.size(), size_t(3));
    QCOMPARE(child<QLabel>(dialog, "batchStatus")->text(),
             QStringLiteral("Done; 3 images have a low resolution."));
    const QString text = child<QPlainTextEdit>(dialog, "batchReport")->toPlainText();
    QVERIFY2(text.startsWith(QStringLiteral("Wrote 3 PDFs with 12 sheets of 3 images:")),
             qPrintable(text));
    QVERIFY2(text.contains(QRegularExpression(
                 QStringLiteral("\nLow resolution:\n  photo1.png: Prints at \\d+ dpi, below "
                                "150 dpi: it will look soft.\n"))),
             qPrintable(text));

    // The folder and the names are remembered for the next batch.
    QCOMPARE(QSettings().value(QStringLiteral("batch/template")).toString(), QStringLiteral("{n}"));
}

void TestBatchDialog::listsWhatWentWrong()
{
    QTemporaryDir dir;
    const batch::PresetStore store(dir.filePath(QStringLiteral("presets")));
    std::vector<batch::BatchImage> images = writePhotos(dir, 2);
    images.insert(images.begin() + 1, {dir.filePath(QStringLiteral("gone.jpg")), {}});
    app::BatchDialog dialog(images, posterOnTwoByTwo(), store);
    child<QComboBox>(dialog, "batchOutput")->setCurrentIndex(1);
    child<QLineEdit>(dialog, "batchFile")->setText(dir.filePath(QStringLiteral("all.pdf")));
    QSignalSpy finished(&dialog, &app::BatchDialog::batchFinished);

    dialog.start();
    QVERIFY(finished.wait(30000));
    QCOMPARE(dialog.report().outputs, QStringList(dir.filePath(QStringLiteral("all.pdf"))));
    QCOMPARE(dialog.report().sheets, 8);
    QCOMPARE(child<QLabel>(dialog, "batchStatus")->text(),
             QStringLiteral("Done, but 1 problem needs a look."));
    const QString text = child<QPlainTextEdit>(dialog, "batchReport")->toPlainText();
    QVERIFY2(text.contains(QStringLiteral("Not printed:\n  gone.jpg: ")), qPrintable(text));
    saveScreenshot(dialog, QStringLiteral("batchdialog.png"));
}

void TestBatchDialog::stopsWhenAsked()
{
    QTemporaryDir dir;
    const batch::PresetStore store(dir.filePath(QStringLiteral("presets")));
    app::BatchDialog dialog(writePhotos(dir, 30), posterOnTwoByTwo(), store);
    child<QLineEdit>(dialog, "batchFolder")->setText(dir.filePath(QStringLiteral("out")));
    QSignalSpy finished(&dialog, &app::BatchDialog::batchFinished);

    dialog.start();
    dialog.reject(); // while it runs, closing stops it and keeps the dialog open
    QVERIFY(finished.wait(30000));
    QVERIFY(dialog.report().cancelled);
    QVERIFY(dialog.report().outputs.size() < 30);
    QCOMPARE(child<QLabel>(dialog, "batchStatus")->text(), QStringLiteral("Stopped."));
}

void TestBatchDialog::windowOpensItForTheList()
{
    QTemporaryDir dir;
    app::MainWindow window;
    auto *action = window.findChild<QAction *>(QStringLiteral("batchAction"));
    QVERIFY(action);
    QVERIFY(!action->isEnabled());

    const std::vector<batch::BatchImage> photos = writePhotos(dir, 2);
    window.addImages({photos[0].path, photos[1].path});
    QTRY_VERIFY(action->isEnabled());
    window.rotate(1);
    const std::vector<batch::BatchImage> images = window.batchImages();
    QCOMPARE(images.size(), size_t(2));
    QCOMPARE(images[0].path, photos[0].path);
    QCOMPARE(images[0].adjust.quarterTurns + images[1].adjust.quarterTurns, 1);
}

QTEST_MAIN(TestBatchDialog)
#include "tst_batchdialog.moc"
