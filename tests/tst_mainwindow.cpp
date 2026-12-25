// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/application.h"
#include "app/fieldspanel.h"
#include "app/imagelist.h"
#include "app/lengthspinbox.h"
#include "app/mainwindow.h"
#include "app/modepanel.h"
#include "app/pagepreview.h"
#include "app/recentfiles.h"
#include "batch/presetstore.h"
#include "core/labels.h"
#include "core/preset.h"
#include "core/units.h"
#include "batch/jobfile.h"
#include "render/colour.h"
#include "render/drawing.h"
#include "render/imageio.h"
#include "render/pdf_boxes.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QColorSpace>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QDoubleSpinBox>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QSettings>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <algorithm>
#include <cstdlib>

namespace {

// A 4:3 photo stand-in: 1600 x 1200 px.
QString writeSamplePhoto(const QTemporaryDir &dir)
{
    QImage image(1600, 1200, QImage::Format_RGB32);
    QPainter painter(&image);
    QLinearGradient gradient(0, 0, image.width(), image.height());
    gradient.setColorAt(0.0, QColor(0x1d, 0x4e, 0x89));
    gradient.setColorAt(1.0, QColor(0xf2, 0x9e, 0x4c));
    painter.fillRect(image.rect(), gradient);
    painter.setBrush(QColor(0xfa, 0xf3, 0xdd));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QPoint(1050, 450), 260, 260);
    painter.end();

    const QString path = dir.filePath(QStringLiteral("photo.png"));
    return image.save(path) ? path : QString();
}

// Saves a screenshot when PK_TEST_ARTIFACTS names a folder.
void saveScreenshot(QWidget &window, const QString &name)
{
    const QString artifacts = qEnvironmentVariable("PK_TEST_ARTIFACTS");
    if (artifacts.isEmpty())
        return;
    QTest::qWait(20); // let pending layout requests settle first
    window.grab().save(QDir(artifacts).filePath(name));
}

template <typename T>
T *child(QObject &parent, const char *name)
{
    return parent.findChild<T *>(QString::fromLatin1(name));
}

QString summaryText(QObject &window)
{
    QLabel *summary = child<QLabel>(window, "summary");
    return summary ? summary->text() : QString();
}

// Adds `count` more photos to the window, alternately tall and wide, and waits for them.
bool addPhotos(pk::app::MainWindow &window, const QTemporaryDir &dir, int count)
{
    const QColor colours[] = {Qt::darkRed, Qt::darkGreen, Qt::darkBlue, Qt::darkMagenta};
    QStringList paths;
    for (int i = 0; i < count; ++i) {
        QImage image(i % 2 == 0 ? QSize(800, 1200) : QSize(1200, 800), QImage::Format_RGB32);
        image.fill(colours[i % 4]);
        const QString path = dir.filePath(QStringLiteral("extra-%1.png").arg(i));
        if (!image.save(path))
            return false;
        paths << path;
    }
    window.addImages(paths);
    return QTest::qWaitFor([&window] { return !window.imageList()->isLoading(); });
}

// A shown window with the 4:3 sample photo open.
struct OpenWindow
{
    QTemporaryDir dir;
    pk::app::MainWindow window;

    bool open()
    {
        const QString path = writeSamplePhoto(dir);
        window.resize(1100, 750);
        window.show();
        return !path.isEmpty() && QTest::qWaitForWindowExposed(&window) && window.openImage(path);
    }
};

} // namespace

class TestMainWindow : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_settingsDir;

private slots:
    // Settings go to a temporary folder, and every test starts without any.
    void initTestCase()
    {
        QVERIFY(m_settingsDir.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("ProkrustesTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_mainwindow"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    }
    void init() { QSettings().clear(); }

    void opensImageAndPlansPoster();
    void fitsPosterToSheets();
    void reportsUnreadableImage();
    void photoModeLaysOutOneSheet();
    void customPaperSize();
    void unitsChangeOnlyTheDisplay();
    void remembersSettings();
    void rotatesAndCropsTheImage();
    void bleedAndMarks();
    void printResolution();
    void softImages();
    void pdfColour();
    void inkCoverage();
    void softProof();
    void mirrorsTheImage();
    void everyImageHasItsOwnAdjustment();
    void editsShowInTheLayout();
    void markControlsFollowTheMode();
    void stepsThroughTheSheets();
    void choosesSheetsToPrint();
    void posterAssemblySheet();
    void gridPrintsEveryImage();
    void gridRepeatsImages();
    void gridMixesOrientations();
    void gridLaysOutLabelSheets();
    void gridPrintsBacks();
    void printsTextOnPictures();
    void numbersPiecesWithFields();
    void piecesFromADataFile();
    void dragsFieldsInThePreview();
    void keepsFieldsInPresetsAndJobs();
    void contactSheetOfTheImages();
    void bookletOfTheImages();
    void remembersBookletSettings();
    void appliesBuiltInPresets();
    void showsEveryPresetPosition();
    void savesAndDeletesPresets();
    void savesAndOpensJobs();
    void remembersOpenedFiles();
    void opensRecentFiles();
    void drawingsPrintSharp();
    void pdfPagesAreImages();
    void undoesAndRedoes();
    void undoesImagesOfTheList();
    void undoesJobsAndPresets();
    void undoKeysInTheControls();
    void applicationIcon();
    void aboutBoxShowsTheLogo();
    void imageListHasMargins();
    void tabsAreAsHighAsTheirSettings_data();
    void tabsAreAsHighAsTheirSettings();
    void everyActionHasAnIcon();
};

void TestMainWindow::opensImageAndPlansPoster()
{
    QTemporaryDir dir;
    const QString path = writeSamplePhoto(dir);
    QVERIFY(!path.isEmpty());

    pk::app::MainWindow window;
    window.resize(1100, 750);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QString error;
    QVERIFY2(window.openImage(path, &error), qPrintable(error));
    QVERIFY2(window.layout().isValid(), qPrintable(window.layout().error));
    // Default: 841 mm wide, 4:3, on A4 with 10 mm margins and overlap -> 5 x 3.
    QCOMPARE(window.layout().sheetCount(), 15);
    QVERIFY(summaryText(window).contains(QStringLiteral("5 × 3 = 15 sheets")));
    QVERIFY(!window.grab().isNull());
    saveScreenshot(window, QStringLiteral("mainwindow.png"));
}

void TestMainWindow::fitsPosterToSheets()
{
    QTemporaryDir dir;
    const QString path = writeSamplePhoto(dir);
    QVERIFY(!path.isEmpty());

    pk::app::MainWindow window;
    window.resize(1100, 750);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.openImage(path));

    auto *sizeMode = child<QComboBox>(window, "sizeMode");
    auto *posterWidth = child<QDoubleSpinBox>(window, "posterWidth");
    auto *across = child<QSpinBox>(window, "sheetsAcross");
    auto *down = child<QSpinBox>(window, "sheetsDown");
    auto *summary = child<QLabel>(window, "summary");
    QVERIFY(sizeMode && posterWidth && across && down && summary);
    QVERIFY(posterWidth->isVisibleTo(&window));
    QVERIFY(!across->isVisibleTo(&window));

    // 560 mm across needs a fourth portrait column for the last 20 mm.
    posterWidth->setValue(560.0);
    QVERIFY(summary->text().contains(QStringLiteral("4 × 2 = 8 sheets")));
    QVERIFY2(summary->text().contains(QStringLiteral("last column is only 20 mm")),
             qPrintable(summary->text()));
    saveScreenshot(window, QStringLiteral("mainwindow-thin-strip.png"));

    // Fit to 3 x 2: three portrait columns give 550 mm, the height (412.5 mm) fits two rows.
    sizeMode->setCurrentIndex(2);
    QVERIFY(!posterWidth->isVisibleTo(&window));
    QVERIFY(across->isVisibleTo(&window));
    across->setValue(3);
    down->setValue(2);
    QVERIFY2(window.layout().isValid(), qPrintable(window.layout().error));
    QVERIFY2(summary->text().contains(QStringLiteral("Poster 550 × 413 mm\n3 × 2 = 6 sheets")),
             qPrintable(summary->text()));
    QVERIFY2(!summary->text().contains(QStringLiteral("only")), qPrintable(summary->text()));
    QCOMPARE(posterWidth->value(), 550.0);
    saveScreenshot(window, QStringLiteral("mainwindow-fit.png"));

    // To "Poster height" and back to "Poster width": the fitted size stays.
    sizeMode->setCurrentIndex(1);
    QVERIFY(posterWidth->isVisibleTo(&window));
    QCOMPARE(posterWidth->value(), 412.5);
    QVERIFY2(summary->text().contains(QStringLiteral("Poster 550 × 413 mm\n3 × 2 = 6 sheets")),
             qPrintable(summary->text()));
    sizeMode->setCurrentIndex(0);
    QCOMPARE(posterWidth->value(), 550.0);
    QVERIFY(summary->text().contains(QStringLiteral("3 × 2 = 6 sheets")));
}

void TestMainWindow::reportsUnreadableImage()
{
    pk::app::MainWindow window;
    QString error;
    QVERIFY(!window.openImage(QStringLiteral("/nonexistent/photo.png"), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(window.layout().sheets.empty());
}

void TestMainWindow::photoModeLaysOutOneSheet()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *modes = child<QTabWidget>(w.window, "modes");
    auto *orientation = child<QComboBox>(w.window, "orientation");
    auto *sheet = child<QSpinBox>(w.window, "sheet");
    QVERIFY(modes && orientation && sheet);

    modes->setCurrentIndex(1);
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("photo"));
    QCOMPARE(w.window.layout().sheetCount(), 1);
    QVERIFY(!sheet->isEnabled());
    QVERIFY(orientation->itemText(0).contains(QStringLiteral("largest print")));
    // As large as fits: a 4:3 photo fills the height of landscape A4 inside 10 mm margins.
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("Photo 253 × 190 mm")),
             qPrintable(summaryText(w.window)));

    // A 10 x 15 cm print lies down for a landscape photo; 4:3 loses a strip to 3:2.
    auto *size = child<QComboBox>(w.window, "photoSize");
    QVERIFY(size);
    size->setCurrentIndex(size->findData(QStringLiteral("10x15cm")));
    const QString text = summaryText(w.window);
    QVERIFY2(text.contains(QStringLiteral("Photo 150 × 100 mm")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("11 % of the image is cut off")), qPrintable(text));
    const pk::core::Placement &placement = w.window.layout().sheets.front().placements.front();
    QCOMPARE(qRound(pk::core::ptToMm(placement.trim.width())), 150);
    saveScreenshot(w.window, QStringLiteral("mainwindow-photo.png"));

    // Back on the poster tab, the poster comes back.
    modes->setCurrentIndex(0);
    QCOMPARE(w.window.layout().sheetCount(), 15);
}

void TestMainWindow::customPaperSize()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *paper = child<QComboBox>(w.window, "paper");
    auto *width = child<pk::app::LengthSpinBox>(w.window, "paperWidth");
    auto *height = child<pk::app::LengthSpinBox>(w.window, "paperHeight");
    QVERIFY(paper && width && height);
    QVERIFY(!width->isVisibleTo(&w.window));

    paper->setCurrentIndex(paper->findData(QStringLiteral("custom")));
    QVERIFY(width->isVisibleTo(&w.window));
    width->setValue(500.0);
    height->setValue(700.0);
    const QSizeF sheet = w.window.layout().sheets.front().size;
    QCOMPARE(qRound(pk::core::ptToMm(std::min(sheet.width(), sheet.height()))), 500);
    QCOMPARE(qRound(pk::core::ptToMm(std::max(sheet.width(), sheet.height()))), 700);
}

void TestMainWindow::unitsChangeOnlyTheDisplay()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *posterWidth = child<pk::app::LengthSpinBox>(w.window, "posterWidth");
    QVERIFY(posterWidth);

    w.window.setUnit(pk::core::LengthUnit::Centimeter);
    QCOMPARE(posterWidth->suffix(), QStringLiteral(" cm"));
    QCOMPARE(posterWidth->value(), 84.1);
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("Poster 84.1 × 63.1 cm")),
             qPrintable(summaryText(w.window)));
    QCOMPARE(w.window.layout().sheetCount(), 15);

    w.window.setUnit(pk::core::LengthUnit::Millimeter);
    QCOMPARE(posterWidth->value(), 841.0);
}

void TestMainWindow::remembersSettings()
{
    {
        pk::app::MainWindow window;
        child<QComboBox>(window, "paper")->setCurrentIndex(
            child<QComboBox>(window, "paper")->findData(QStringLiteral("A3")));
        child<pk::app::LengthSpinBox>(window, "margin")->setValue(5.0);
        child<QComboBox>(window, "orientation")->setCurrentIndex(2); // landscape
        child<QComboBox>(window, "photoSize")->setCurrentIndex(
            child<QComboBox>(window, "photoSize")->findData(QStringLiteral("13x18cm")));
        child<QComboBox>(window, "photoPosition")->setCurrentIndex(1); // top left
        child<QSpinBox>(window, "sheetsAcross")->setValue(4);
        auto *dpi = child<QComboBox>(window, "printDpi");
        dpi->setCurrentIndex(dpi->findData(0)); // Custom
        child<QSpinBox>(window, "customDpi")->setValue(450);
        child<QSpinBox>(window, "minimumDpi")->setValue(120);
        auto *colour = child<QComboBox>(window, "pdfColour");
        colour->setCurrentIndex(colour->findData(QStringLiteral("fogra47")));
        auto *intent = child<QComboBox>(window, "intent");
        intent->setCurrentIndex(
            intent->findData(static_cast<int>(pk::core::RenderingIntent::Perceptual)));
        child<QCheckBox>(window, "blackPoint")->setChecked(false);
        child<QSpinBox>(window, "inkLimit")->setValue(280);
        child<QCheckBox>(window, "reduceInk")->setChecked(true);
        child<QTabWidget>(window, "modes")->setCurrentIndex(1);
        window.setUnit(pk::core::LengthUnit::Centimeter);
        window.close();
    }

    pk::app::MainWindow window;
    QCOMPARE(window.currentPanel()->key(), QStringLiteral("photo"));
    QCOMPARE(child<QComboBox>(window, "paper")->currentData().toString(), QStringLiteral("A3"));
    auto *margin = child<pk::app::LengthSpinBox>(window, "margin");
    QCOMPARE(margin->unit(), pk::core::LengthUnit::Centimeter);
    QCOMPARE(margin->points(), pk::core::mmToPt(5.0));
    QCOMPARE(child<QComboBox>(window, "orientation")->currentIndex(), 2);
    QCOMPARE(child<QComboBox>(window, "photoSize")->currentData().toString(),
             QStringLiteral("13x18cm"));
    QCOMPARE(child<QComboBox>(window, "photoPosition")->currentIndex(), 1);
    QCOMPARE(child<QSpinBox>(window, "sheetsAcross")->value(), 4);
    QCOMPARE(child<QComboBox>(window, "printDpi")->currentData().toInt(), 0);
    QCOMPARE(child<QSpinBox>(window, "customDpi")->value(), 450);
    QCOMPARE(child<QSpinBox>(window, "minimumDpi")->value(), 120);
    pk::core::ColourSettings colour;
    colour.cmyk = true;
    colour.profile = QStringLiteral("fogra47");
    colour.intent = pk::core::RenderingIntent::Perceptual;
    colour.blackPointCompensation = false;
    colour.inkLimit = 280;
    colour.reduceInk = true;
    QCOMPARE(window.colourSettings(), colour);
    QCOMPARE(child<QSpinBox>(window, "inkLimit")->value(), 280);
}

void TestMainWindow::rotatesAndCropsTheImage()
{
    OpenWindow w;
    QVERIFY(w.open());
    QVERIFY(summaryText(w.window).contains(QStringLiteral("Image 1600 × 1200 px")));

    w.window.rotate(1);
    QCOMPARE(w.window.adjust().quarterTurns, 1);
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("Image 1200 × 1600 px")),
             qPrintable(summaryText(w.window)));
    for (const pk::core::Sheet &sheet : w.window.layout().sheets)
        QCOMPARE(sheet.placements.front().quarterTurns, 1);

    pk::core::ImageAdjust adjust = w.window.adjust();
    adjust.crop = QRectF(0.0, 0.0, 1.0, 0.5);
    w.window.setAdjust(adjust);
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("Image 1200 × 800 px")),
             qPrintable(summaryText(w.window)));

    // A new image starts unadjusted.
    const QString path = writeSamplePhoto(w.dir);
    QVERIFY(w.window.openImage(path));
    QCOMPARE(w.window.adjust(), pk::core::ImageAdjust{});
}

void TestMainWindow::bleedAndMarks()
{
    OpenWindow w;
    QVERIFY(w.open());
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(1);
    auto *size = child<QComboBox>(w.window, "photoSize");
    size->setCurrentIndex(size->findData(QStringLiteral("10x15cm")));
    auto *bleed = child<pk::app::LengthSpinBox>(w.window, "bleed");
    auto *cropMarks = child<QCheckBox>(w.window, "cropMarks");
    auto *registration = child<QCheckBox>(w.window, "registrationMarks");
    QVERIFY(bleed && cropMarks && registration);

    bleed->setValue(3.0);
    registration->setChecked(true);
    const pk::core::Sheet &sheet = w.window.layout().sheets.front();
    const double b = pk::core::mmToPt(3.0);
    QCOMPARE(sheet.placements.front().bleed, QMarginsF(b, b, b, b));
    QCOMPARE(sheet.registrationMarks.size(), size_t(4));
    QCOMPARE(sheet.cropMarks.size(), size_t(8));
    QVERIFY(!summaryText(w.window).contains(QStringLiteral("left out")));

    // Filling the sheet leaves no room for marks inside the margins, and says so.
    size->setCurrentIndex(size->findData(QStringLiteral("fill")));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("crop marks are left out")),
             qPrintable(summaryText(w.window)));

    cropMarks->setChecked(false);
    registration->setChecked(false);
    QVERIFY(w.window.layout().sheets.front().cropMarks.empty());
    QVERIFY(!summaryText(w.window).contains(QStringLiteral("left out")));
}

void TestMainWindow::printResolution()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *dpi = child<QComboBox>(w.window, "printDpi");
    auto *custom = child<QSpinBox>(w.window, "customDpi");
    QVERIFY(dpi && custom);
    QCOMPARE(dpi->currentData().toInt(), pk::core::kDefaultPrintDpi);
    QVERIFY(custom->isHidden());

    // 1600 px across a 15 cm print are 271 dpi: more than 200, less than 300.
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(1);
    auto *size = child<QComboBox>(w.window, "photoSize");
    size->setCurrentIndex(size->findData(QStringLiteral("10x15cm")));
    QVERIFY2(!summaryText(w.window).contains(QStringLiteral("printed at")),
             qPrintable(summaryText(w.window)));
    dpi->setCurrentIndex(dpi->findData(200));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("271 dpi, printed at 200 dpi")),
             qPrintable(summaryText(w.window)));
    QCOMPARE(w.window.currentPreset().printDpi, 200);

    // Custom starts from the resolution chosen last and takes any other.
    dpi->setCurrentIndex(dpi->findData(0));
    QVERIFY(!custom->isHidden());
    QCOMPARE(custom->value(), 200);
    QCOMPARE(w.window.currentPreset().printDpi, 200);
    custom->setValue(250);
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("271 dpi, printed at 250 dpi")),
             qPrintable(summaryText(w.window)));
    QCOMPARE(w.window.currentPreset().printDpi, 250);

    // A preset brings its own resolution: from the list when it is there, else as Custom.
    pk::core::LayoutPreset preset = pk::batch::builtInPresets().front();
    preset.printDpi = 150;
    w.window.applyPreset(preset);
    QCOMPARE(dpi->currentData().toInt(), 150);
    QVERIFY(custom->isHidden());
    preset.printDpi = 450;
    w.window.applyPreset(preset);
    QCOMPARE(dpi->currentData().toInt(), 0);
    QVERIFY(!custom->isHidden());
    QCOMPARE(w.window.currentPreset().printDpi, 450);
    saveScreenshot(w.window, QStringLiteral("mainwindow-dpi.png"));
}

void TestMainWindow::softImages()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *minimum = child<QSpinBox>(w.window, "minimumDpi");
    QVERIFY(minimum);
    QCOMPARE(minimum->value(), pk::core::kDefaultMinimumDpi);
    auto *view = w.window.findChild<pk::app::ImageListView *>(QStringLiteral("imageList"));

    // 1600 px across a 15 cm print are 271 dpi: fine for the default 150 dpi.
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(1);
    auto *size = child<QComboBox>(w.window, "photoSize");
    size->setCurrentIndex(size->findData(QStringLiteral("10x15cm")));
    QVERIFY2(!summaryText(w.window).contains(QStringLiteral("Low resolution")),
             qPrintable(summaryText(w.window)));
    QVERIFY2(view->item(0)->text().endsWith(QStringLiteral("1600 × 1200 px, 271 dpi")),
             qPrintable(view->item(0)->text()));
    QVERIFY(!view->item(0)->toolTip().contains(QStringLiteral("Low resolution")));

    // Asking for 300 dpi makes it soft, in the summary and in the list.
    minimum->setValue(300);
    QVERIFY2(summaryText(w.window).contains(
                 QStringLiteral("Low resolution, below 300 dpi: the print will look soft.")),
             qPrintable(summaryText(w.window)));
    QVERIFY(view->item(0)->toolTip().contains(QStringLiteral("Low resolution, below 300 dpi")));
    QCOMPARE(w.window.currentPreset().minimumDpi, 300);
    // A lower print resolution is the limit instead.
    auto *dpi = child<QComboBox>(w.window, "printDpi");
    dpi->setCurrentIndex(dpi->findData(200));
    QVERIFY2(!summaryText(w.window).contains(QStringLiteral("Low resolution")),
             qPrintable(summaryText(w.window)));
    QVERIFY(!view->item(0)->toolTip().contains(QStringLiteral("Low resolution")));
    dpi->setCurrentIndex(dpi->findData(300));

    // A grid names the soft photos; the list gives each its resolution.
    QVERIFY(addPhotos(w.window, w.dir, 4));
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(2);
    const QString summary = summaryText(w.window);
    QVERIFY2(summary.contains(QStringLiteral(
                 "Low resolution, below 300 dpi, so these will look soft: photo.png, "
                 "extra-0.png, extra-1.png, … (5 in all)")),
             qPrintable(summary));
    for (int i = 0; i < 5; ++i) {
        QVERIFY2(view->item(i)->text().endsWith(QStringLiteral(" dpi")),
                 qPrintable(view->item(i)->text()));
    }
    saveScreenshot(w.window, QStringLiteral("mainwindow-soft.png"));
    minimum->setValue(100);
    QVERIFY2(!summaryText(w.window).contains(QStringLiteral("Low resolution")),
             qPrintable(summaryText(w.window)));

    // A single-image mode gives the current image alone a resolution.
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(1);
    w.window.imageList()->setCurrentIndex(2);
    QVERIFY(view->item(2)->text().endsWith(QStringLiteral(" dpi")));
    QVERIFY(view->item(0)->text().endsWith(QStringLiteral(" px")));
    // Contact sheets are an overview: no resolutions.
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(3);
    QVERIFY(view->item(2)->text().endsWith(QStringLiteral(" px")));

    // A preset brings its own minimum.
    pk::core::LayoutPreset preset = pk::batch::builtInPresets().front();
    preset.minimumDpi = 90;
    w.window.applyPreset(preset);
    QCOMPARE(minimum->value(), 90);
}

void TestMainWindow::pdfColour()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *colour = child<QComboBox>(w.window, "pdfColour");
    auto *intent = child<QComboBox>(w.window, "intent");
    auto *blackPoint = child<QCheckBox>(w.window, "blackPoint");
    QVERIFY(colour && intent && blackPoint);

    // RGB by default, so the conversion settings are off.
    QCOMPARE(w.window.colourSettings(), pk::core::ColourSettings());
    QVERIFY(!intent->isEnabled());
    QVERIFY(!blackPoint->isEnabled());

    colour->setCurrentIndex(colour->findData(QStringLiteral("fogra39")));
    QVERIFY(intent->isEnabled());
    QVERIFY(blackPoint->isEnabled());
    QCOMPARE(colour->currentText(), QStringLiteral("CMYK: ISO Coated v2 (FOGRA39)"));
    const pk::core::LayoutPreset preset = w.window.currentPreset();
    QVERIFY(preset.colour.cmyk);
    QCOMPARE(preset.colour.profile, QStringLiteral("fogra39"));
    QCOMPARE(preset.colour.intent, pk::core::RenderingIntent::RelativeColorimetric);
    QVERIFY(preset.colour.blackPointCompensation);

    // A print shop's profile joins the list, one file at a time.
    const QString profile = w.dir.filePath(QStringLiteral("shop.icc"));
    QVERIFY(QFile::copy(QStringLiteral(":/prokrustes/profiles/PSO_Uncoated_ISO12647_bas.ICC"),
                        profile));
    const int entries = colour->count();
    QString error;
    QVERIFY2(w.window.chooseProfileFile(profile, &error), qPrintable(error));
    QCOMPARE(colour->count(), entries + 1);
    QCOMPARE(colour->currentText(), QStringLiteral("CMYK: PSO Uncoated ISO12647 (basICColor)"));
    QCOMPARE(w.window.colourSettings().profile, profile);
    QVERIFY(w.window.chooseProfileFile(profile));
    QCOMPARE(colour->count(), entries + 1);

    // Anything else is refused, and the choice stays.
    QVERIFY(!w.window.chooseProfileFile(w.dir.filePath(QStringLiteral("photo.png")), &error));
    QCOMPARE(error, QStringLiteral("This is not a colour profile."));
    QCOMPARE(w.window.colourSettings().profile, profile);

    // Presets bring their colour along.
    pk::core::LayoutPreset rgb = preset;
    rgb.colour = {};
    w.window.applyPreset(rgb);
    QCOMPARE(colour->currentIndex(), 0);
    QVERIFY(!intent->isEnabled());
    pk::core::LayoutPreset press = preset;
    press.colour.profile = profile;
    press.colour.intent = pk::core::RenderingIntent::Saturation;
    w.window.applyPreset(press);
    QCOMPARE(w.window.colourSettings(), press.colour);
    QCOMPARE(intent->currentText(), QStringLiteral("Saturation"));
    // A preset whose file has gone still shows it; exporting reports the problem.
    press.colour.profile = w.dir.filePath(QStringLiteral("gone.icc"));
    w.window.applyPreset(press);
    QCOMPARE(colour->currentText(), QStringLiteral("CMYK: gone.icc"));
    QCOMPARE(w.window.colourSettings().profile, press.colour.profile);
    QCOMPARE(colour->count(), entries + 1);
    saveScreenshot(w.window, QStringLiteral("pdf-colour.png"));
}

void TestMainWindow::inkCoverage()
{
    // A CMYK photo without a profile: a band of all four inks in full, 400 %, on its left
    // third, pale blue elsewhere. It goes into a CMYK PDF unchanged.
    QTemporaryDir dir;
    QImage picture(600, 400, QImage::Format_CMYK8888);
    for (int y = 0; y < picture.height(); ++y) {
        uchar *pixel = picture.scanLine(y);
        for (int x = 0; x < picture.width(); ++x, pixel += 4) {
            const bool rich = x < 200;
            pixel[0] = static_cast<uchar>(rich ? 255 : 60);
            pixel[1] = static_cast<uchar>(rich ? 255 : 25);
            pixel[2] = static_cast<uchar>(rich ? 255 : 0);
            pixel[3] = static_cast<uchar>(rich ? 255 : 0);
        }
    }
    const QString path = dir.filePath(QStringLiteral("rich.jpg"));
    QVERIFY(picture.save(path, "jpeg"));
    pk::app::MainWindow window;
    window.resize(1100, 750);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.openImage(path));
    auto *colour = child<QComboBox>(window, "pdfColour");
    auto *limit = child<QSpinBox>(window, "inkLimit");
    auto *reduce = child<QCheckBox>(window, "reduceInk");
    auto *view = window.findChild<pk::app::ImageListView *>(QStringLiteral("imageList"));
    QVERIFY(colour && limit && reduce && view);

    // RGB PDFs have no ink to check; the limit shows the default profile's, unused.
    QVERIFY(!limit->isEnabled());
    QVERIFY(!reduce->isEnabled());
    QCOMPARE(limit->value(), 330);
    QVERIFY(!summaryText(window).contains(QStringLiteral("ink")));
    QVERIFY(!view->item(0)->text().contains(QStringLiteral("ink")));

    // A CMYK PDF names it in the summary and marks it in the list.
    colour->setCurrentIndex(colour->findData(QStringLiteral("fogra39")));
    QVERIFY(limit->isEnabled());
    QVERIFY(reduce->isEnabled());
    QVERIFY2(summaryText(window).contains(QStringLiteral(
                 "More ink than the limit of 330 %, which may smear or set off in print: "
                 "rich.jpg (400 %)")),
             qPrintable(summaryText(window)));
    QVERIFY2(view->item(0)->text().endsWith(QStringLiteral(" dpi\nInk 400 %, over 330 %")),
             qPrintable(view->item(0)->text()));
    QVERIFY(view->item(0)->toolTip().contains(
        QStringLiteral("Ink up to 400 %, over the limit of 330 %: it may smear or set off in "
                       "print.")));
    QVERIFY(limit->toolTip().contains(QStringLiteral("ISO Coated v2 (FOGRA39) allows 330 %")));
    QCOMPARE(window.colourSettings().inkLimit, 0);
    saveScreenshot(window, QStringLiteral("ink-coverage.png"));

    // The limit follows the profile until it is set.
    colour->setCurrentIndex(colour->findData(QStringLiteral("fogra47")));
    QCOMPARE(limit->value(), 300);
    QVERIFY(summaryText(window).contains(QStringLiteral("More ink than the limit of 300 %")));
    limit->setValue(400);
    QCOMPARE(window.colourSettings().inkLimit, 400);
    QVERIFY2(!summaryText(window).contains(QStringLiteral("ink")), qPrintable(summaryText(window)));
    QVERIFY(!view->item(0)->text().contains(QStringLiteral("ink")));
    colour->setCurrentIndex(colour->findData(QStringLiteral("fogra39")));
    QCOMPARE(limit->value(), 400);
    limit->setValue(330); // the profile's own again
    QCOMPARE(window.colourSettings().inkLimit, 0);

    // Reducing the ink: the summary says which pictures, and the list has no warning.
    reduce->setChecked(true);
    QVERIFY(window.colourSettings().reduceInk);
    QVERIFY2(summaryText(window).contains(
                 QStringLiteral("Ink reduced to the limit of 330 %: rich.jpg (400 %)")),
             qPrintable(summaryText(window)));
    QVERIFY(view->item(0)->toolTip().contains(
        QStringLiteral("Ink up to 400 %, over the limit of 330 %: the PDF gets it reduced to "
                       "the limit.")));
    QVERIFY(view->item(0)->text().endsWith(QStringLiteral("Ink 400 %, reduced to 330 %")));
    QVERIFY(window.currentPreset().colour.reduceInk);
    reduce->setChecked(false);

    // Lighter, it keeps within the limit.
    pk::core::ImageAdjust lighter;
    lighter.tones.brightness = 50;
    window.setAdjust(lighter);
    QVERIFY2(!summaryText(window).contains(QStringLiteral("ink")), qPrintable(summaryText(window)));
    window.setAdjust({});
    QVERIFY(summaryText(window).contains(QStringLiteral("More ink than the limit")));

    // A CMYK photo with a profile of another press is converted, so it keeps within it.
    picture.setColorSpace(
        QColorSpace::fromIccProfile(pk::render::builtInProfiles().at(1).icc));
    const QString tagged = dir.filePath(QStringLiteral("tagged.jpg"));
    QVERIFY(picture.save(tagged, "jpeg"));
    QVERIFY(window.openImage(tagged));
    QVERIFY2(!summaryText(window).contains(QStringLiteral("ink")), qPrintable(summaryText(window)));

    // Up to three names in the summary, with their ink.
    QCOMPARE(pk::app::inkNote({QStringLiteral("a.jpg"), QStringLiteral("b.jpg"),
                               QStringLiteral("c.jpg"), QStringLiteral("d.jpg"),
                               QStringLiteral("e.jpg")},
                              {400.0, 250.0, 331.0, 360.4, 345.0}, 330, false),
             QStringLiteral("\nMore ink than the limit of 330 %, which may smear or set off in "
                            "print: a.jpg (400 %), c.jpg (331 %), d.jpg (360 %), … (4 in all)"));
    QVERIFY(pk::app::inkNote({QStringLiteral("a.jpg")}, {330.0}, 330, true).isEmpty());
    // Drawings a CMYK PDF keeps as vectors have an ink nothing can measure.
    QVERIFY(pk::app::vectorInkNote({}).isEmpty());
    QCOMPARE(pk::app::vectorInkNote({QStringLiteral("cards.pdf, page 2")}),
             QStringLiteral("\nInk not checked in these, which stay vectors: cards.pdf, page 2"));

    // Back to RGB: nothing to check.
    QVERIFY(window.openImage(path));
    QVERIFY(summaryText(window).contains(QStringLiteral("More ink than the limit")));
    colour->setCurrentIndex(0);
    QVERIFY(!summaryText(window).contains(QStringLiteral("ink")));
    QVERIFY(!view->item(0)->text().contains(QStringLiteral("ink")));
}

void TestMainWindow::softProof()
{
    // Pure screen blue, which no press can print.
    QTemporaryDir dir;
    QImage blue(600, 400, QImage::Format_RGB32);
    blue.fill(QColor(0, 0, 255));
    const QString path = dir.filePath(QStringLiteral("blue.png"));
    QVERIFY(blue.save(path));
    pk::app::MainWindow window;
    window.resize(1100, 750);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.openImage(path));

    auto *preview = window.findChild<pk::app::PagePreview *>();
    auto *softProof = child<QAction>(window, "softProofAction");
    auto *gamutWarning = child<QAction>(window, "gamutWarningAction");
    QVERIFY(preview && softProof && gamutWarning);
    const auto count = [preview](QRgb colour) {
        const QImage shot = preview->grab().toImage().convertToFormat(QImage::Format_RGB32);
        int n = 0;
        for (int y = 0; y < shot.height(); ++y) {
            for (int x = 0; x < shot.width(); ++x)
                n += shot.pixel(x, y) == colour;
        }
        return n;
    };
    const int screenBlue = count(qRgb(0, 0, 255));
    QVERIFY(screenBlue > 1000);

    // Only CMYK has a press to proof for.
    QVERIFY(!softProof->isEnabled());
    QVERIFY(!gamutWarning->isEnabled());
    auto *colour = child<QComboBox>(window, "pdfColour");
    colour->setCurrentIndex(colour->findData(QStringLiteral("fogra39")));
    QVERIFY(softProof->isEnabled());
    QVERIFY(!gamutWarning->isEnabled());

    auto *label = child<QLabel>(window, "proofLabel");
    QVERIFY(label->isHidden());
    softProof->setChecked(true);
    QVERIFY(gamutWarning->isEnabled());
    QVERIFY(!label->isHidden());
    QCOMPARE(label->text(), QStringLiteral("Soft proof: ISO Coated v2 (FOGRA39)"));
    QCOMPARE(count(qRgb(0, 0, 255)), 0); // duller, as the press prints it
    gamutWarning->setChecked(true);
    QVERIFY(count(pk::render::kGamutWarningColour) >= screenBlue);
    saveScreenshot(window, QStringLiteral("soft-proof.png"));

    // Back to RGB: the screen colours again.
    colour->setCurrentIndex(0);
    QVERIFY(!softProof->isEnabled());
    QVERIFY(label->isHidden());
    QCOMPARE(count(qRgb(0, 0, 255)), screenBlue);
}

void TestMainWindow::everyImageHasItsOwnAdjustment()
{
    OpenWindow w;
    QVERIFY(w.open());
    QImage tall(600, 900, QImage::Format_RGB32);
    tall.fill(Qt::darkGreen);
    const QString tallPath = w.dir.filePath(QStringLiteral("tall.png"));
    QVERIFY(tall.save(tallPath));

    // Added images are read in the background; the first of them becomes current.
    w.window.addImages({tallPath});
    pk::app::ImageList *list = w.window.imageList();
    QCOMPARE(list->count(), 2);
    QCOMPARE(list->currentIndex(), 1);
    QTRY_VERIFY(!list->isLoading());
    QTRY_VERIFY2(summaryText(w.window).contains(QStringLiteral("Image 600 × 900 px")),
                 qPrintable(summaryText(w.window)));
    QCOMPARE(w.window.windowTitle(), QStringLiteral("tall.png — Prokrustes"));

    w.window.rotate(1);
    QCOMPARE(list->entry(1)->adjust.quarterTurns, 1);
    QCOMPARE(list->entry(0)->adjust.quarterTurns, 0);
    QVERIFY(summaryText(w.window).contains(QStringLiteral("Image 900 × 600 px")));

    list->setCurrentIndex(0);
    QCOMPARE(w.window.adjust(), pk::core::ImageAdjust{});
    QVERIFY(summaryText(w.window).contains(QStringLiteral("Image 1600 × 1200 px")));
    saveScreenshot(w.window, QStringLiteral("mainwindow-images.png"));

    // Opening an image replaces the list.
    QVERIFY(w.window.openImage(tallPath));
    QCOMPARE(list->count(), 1);
    list->clear();
    QVERIFY(w.window.layout().sheets.empty());
}

// Straightening keeps fewer pixels, which the summary counts, and the preview shows the
// tones.
void TestMainWindow::editsShowInTheLayout()
{
    OpenWindow w;
    QVERIFY(w.open());
    QVERIFY(child<QAction>(w.window, "editImageAction"));
    auto *preview = w.window.findChild<pk::app::PagePreview *>();
    QVERIFY(preview);
    const auto blackPixels = [preview] {
        const QImage shot = preview->grab().toImage().convertToFormat(QImage::Format_RGB32);
        int n = 0;
        for (int y = 0; y < shot.height(); ++y) {
            for (int x = 0; x < shot.width(); ++x)
                n += shot.pixel(x, y) == qRgb(0, 0, 0);
        }
        return n;
    };
    const int before = blackPixels();
    pk::core::ImageAdjust adjust;
    adjust.tones.brightness = -100;
    w.window.setAdjust(adjust);
    QTRY_VERIFY(blackPixels() > before + 1000);

    QVERIFY(summaryText(w.window).contains(QStringLiteral("Image 1600 × 1200 px")));
    adjust = {};
    adjust.straighten = 10.0;
    w.window.setAdjust(adjust);
    QTRY_VERIFY2(summaryText(w.window).contains(QStringLiteral("Image 1309 × 982 px")),
                 qPrintable(summaryText(w.window)));
    saveScreenshot(w.window, QStringLiteral("mainwindow-straightened.png"));
}

void TestMainWindow::markControlsFollowTheMode()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *modes = child<QTabWidget>(w.window, "modes");
    auto *registration = child<QCheckBox>(w.window, "registrationMarks");
    auto *cutLines = child<QCheckBox>(w.window, "cutLines");
    QVERIFY(modes && registration && cutLines);

    // Posters line their sheets up with guides: no registration marks, no cut lines.
    registration->setChecked(true);
    cutLines->setChecked(true);
    QVERIFY(!registration->isEnabled());
    QVERIFY(!cutLines->isEnabled());
    for (const pk::core::Sheet &sheet : w.window.layout().sheets)
        QVERIFY(sheet.registrationMarks.empty() && sheet.cutLines.empty());

    modes->setCurrentIndex(1);
    QVERIFY(registration->isEnabled());
    QVERIFY(cutLines->isEnabled());
    const pk::core::Sheet &sheet = w.window.layout().sheets.front();
    QCOMPARE(sheet.cutLines.size(), size_t(4));
}

void TestMainWindow::stepsThroughTheSheets()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *sheet = child<QSpinBox>(w.window, "sheet");
    auto *count = child<QLabel>(w.window, "sheetCount");
    auto *preview = w.window.findChild<pk::app::PagePreview *>();
    QAction *previous = nullptr;
    QAction *next = nullptr;
    for (QAction *action : w.window.findChildren<QAction *>()) {
        if (action->shortcut() == QKeySequence(QKeySequence::MoveToPreviousPage))
            previous = action;
        if (action->shortcut() == QKeySequence(QKeySequence::MoveToNextPage))
            next = action;
    }
    QVERIFY(sheet && count && preview && previous && next);

    // The default poster has 15 sheets.
    QCOMPARE(count->text(), QStringLiteral("of 15"));
    QVERIFY(!previous->isEnabled());
    next->trigger();
    next->trigger();
    QCOMPARE(sheet->value(), 3);
    QCOMPARE(preview->sheet(), 2);
    QVERIFY(previous->isEnabled());
    previous->trigger();
    QCOMPARE(preview->sheet(), 1);
    sheet->setValue(15);
    QVERIFY(!next->isEnabled());
    QCOMPARE(preview->sheet(), 14);

    // One sheet: nothing to step through.
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(1);
    QCOMPARE(count->text(), QStringLiteral("of 1"));
    QVERIFY(!next->isEnabled() && !previous->isEnabled() && !sheet->isEnabled());
}

void TestMainWindow::choosesSheetsToPrint()
{
    OpenWindow w;
    QVERIFY(w.open());
    w.window.applyPreset(pk::batch::builtInPresets().front()); // A4 poster 3 × 3
    QCOMPARE(w.window.layout().sheetCount(), 9);
    auto *range = child<QLineEdit>(w.window, "sheetRange");
    QVERIFY(range);
    auto *exportAction = child<QAction>(w.window, "exportAction");
    QVERIFY(exportAction);

    // Empty: every sheet.
    QCOMPARE(w.window.chosenSheets(w.window.layout())->sheetCount(), 9);
    QVERIFY(!summaryText(w.window).contains(QStringLiteral("only")));

    // Numbers and the names printed on poster sheets.
    range->setText(QStringLiteral("B3, 1"));
    std::optional<pk::core::Layout> chosen = w.window.chosenSheets(w.window.layout());
    QVERIFY(chosen);
    QCOMPARE(chosen->sheetCount(), 2);
    QCOMPARE(chosen->sheets[0].name, QStringLiteral("A1"));
    QCOMPARE(chosen->sheets[1].name, QStringLiteral("B3"));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("Export and print sheets 1, 6 only, of 9.")),
             qPrintable(summaryText(w.window)));
    QVERIFY(exportAction->isEnabled());
    // The preview still shows them all.
    QCOMPARE(w.window.layout().sheetCount(), 9);

    // A sheet the poster does not have: nothing to export until it is fixed.
    range->setText(QStringLiteral("12"));
    QString error;
    QVERIFY(!w.window.chosenSheets(w.window.layout(), &error));
    QCOMPARE(error, QStringLiteral("There is no sheet 12: the layout has 9 sheets."));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("Sheets to print: There is no sheet 12")),
             qPrintable(summaryText(w.window)));
    QVERIFY(!exportAction->isEnabled());
    saveScreenshot(w.window, QStringLiteral("mainwindow-sheet-range.png"));

    // A larger poster has it.
    child<QSpinBox>(w.window, "sheetsAcross")->setValue(4);
    child<QSpinBox>(w.window, "sheetsDown")->setValue(4);
    QVERIFY(w.window.layout().sheetCount() >= 12);
    QVERIFY(exportAction->isEnabled());
    range->clear();
    QVERIFY(exportAction->isEnabled());
    QVERIFY(!summaryText(w.window).contains(QStringLiteral("Sheets to print")));
}

void TestMainWindow::posterAssemblySheet()
{
    OpenWindow w;
    QVERIFY(w.open());
    w.window.applyPreset(pk::batch::builtInPresets().front()); // A4 poster 3 × 3
    QCOMPARE(w.window.layout().sheetCount(), 9);
    auto *assembly = child<QCheckBox>(w.window, "assemblySheet");
    QVERIFY(assembly);
    QVERIFY(!assembly->isChecked());

    assembly->setChecked(true);
    QCOMPARE(w.window.layout().sheetCount(), 10);
    QCOMPARE(w.window.layout().sheets.back().labels.size(), size_t(10));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("An assembly sheet comes last.")),
             qPrintable(summaryText(w.window)));
    // The overview has no piece to cut, so it lacks no crop marks.
    QVERIFY2(!summaryText(w.window).contains(QStringLiteral("crop marks are left out")),
             qPrintable(summaryText(w.window)));
    QVERIFY(w.window.currentPreset().poster.assemblySheet);
    child<QSpinBox>(w.window, "sheet")->setValue(10);
    saveScreenshot(w.window, QStringLiteral("mainwindow-assembly.png"));

    // It goes with the preset, and the print field can pick it alone.
    child<QLineEdit>(w.window, "sheetRange")->setText(QStringLiteral("10"));
    QCOMPARE(w.window.chosenSheets(w.window.layout())->sheetCount(), 1);
    pk::core::LayoutPreset preset = pk::batch::builtInPresets().front();
    w.window.applyPreset(preset);
    QVERIFY(!assembly->isChecked());
    QCOMPARE(w.window.layout().sheetCount(), 9);
    preset.poster.assemblySheet = true;
    w.window.applyPreset(preset);
    QVERIFY(assembly->isChecked());
}

void TestMainWindow::gridPrintsEveryImage()
{
    OpenWindow w;
    QVERIFY(w.open());
    QVERIFY(addPhotos(w.window, w.dir, 4));
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(2);
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("grid"));

    // Two by two cells share the sheet: five photos need two sheets.
    const pk::core::Layout &layout = w.window.layout();
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(layout.sheets[0].placements.size(), size_t(4));
    QCOMPARE(layout.sheets[1].placements[0].image, 4);
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("5 photos on 2 sheets")),
             qPrintable(summaryText(w.window)));
    // The cells fill the sheet inside the margins: no room for marks, and it says so.
    QVERIFY(summaryText(w.window).contains(QStringLiteral("try cut lines")));
    QVERIFY(child<QCheckBox>(w.window, "cutLines")->isEnabled());

    // 9 x 13 cm cells: four on A4.
    auto *cells = child<QComboBox>(w.window, "gridCells");
    cells->setCurrentIndex(cells->findData(QStringLiteral("9x13cm")));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("Cells 90 × 130 mm, 2 × 2")),
             qPrintable(summaryText(w.window)));
    QVERIFY(!w.window.layout().sheets[0].cropMarks.empty());
    // Wide photos turn to lie like the tall cells.
    QCOMPARE(w.window.layout().sheets[0].placements[0].quarterTurns, 1);
    QCOMPARE(w.window.layout().sheets[0].placements[1].quarterTurns, 0);
    child<QCheckBox>(w.window, "gridAutoRotate")->setChecked(false);
    QCOMPARE(w.window.layout().sheets[0].placements[0].quarterTurns, 0);
    child<QCheckBox>(w.window, "gridAutoRotate")->setChecked(true);
    saveScreenshot(w.window, QStringLiteral("mainwindow-grid.png"));

    // Removing an image takes its cell away.
    w.window.imageList()->setCurrentIndex(0);
    auto *view = w.window.findChild<pk::app::ImageListView *>(QStringLiteral("imageList"));
    view->clearSelection();
    view->item(0)->setSelected(true);
    w.window.imageList()->removeSelected();
    QCOMPARE(w.window.layout().sheetCount(), 1);
}

void TestMainWindow::gridRepeatsImages()
{
    OpenWindow w;
    QVERIFY(w.open());
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(2);

    // Four copies of the one photo fill the two by two cells.
    auto *copies = child<QSpinBox>(w.window, "gridCopies");
    copies->setValue(4);
    QCOMPARE(w.window.layout().sheetCount(), 1);
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(4));
    QCOMPARE(w.window.layout().sheets[0].placements[3].image, 0);
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("1 photo, 4 copies each, on 1 sheet")),
             qPrintable(summaryText(w.window)));
    QCOMPARE(w.window.currentPreset().grid.copies, 4);
    QVERIFY(addPhotos(w.window, w.dir, 1));
    QCOMPARE(w.window.layout().sheetCount(), 2);
    QCOMPARE(w.window.layout().sheets[1].placements[0].image, 1);

    // A sheet of each, whatever the number of cells.
    auto *fill = child<QCheckBox>(w.window, "gridFillSheets");
    fill->setChecked(true);
    QVERIFY(!copies->isEnabled());
    QCOMPARE(w.window.currentPreset().grid.copies, pk::core::kFillSheet);
    child<QSpinBox>(w.window, "gridColumns")->setValue(3);
    QCOMPARE(w.window.layout().sheetCount(), 2);
    QCOMPARE(w.window.layout().sheets[1].placements.size(), size_t(6));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("2 photos, 6 copies each, on 2 sheets")),
             qPrintable(summaryText(w.window)));

    // A label sheet: the gaps between columns and between rows differ.
    const std::vector<pk::core::LayoutPreset> presets = pk::batch::builtInPresets();
    const auto labels = std::find_if(presets.begin(), presets.end(), [](const auto &preset) {
        return preset.name.contains(QStringLiteral("L7160"));
    });
    QVERIFY(labels != presets.end());
    fill->setChecked(false);
    w.window.applyPreset(*labels);
    QVERIFY(fill->isChecked());
    QCOMPARE(child<pk::app::LengthSpinBox>(w.window, "gridGap")->points(),
             pk::core::mmToPt(2.54));
    QCOMPARE(child<pk::app::LengthSpinBox>(w.window, "gridRowGap")->points(), 0.0);
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(21));
    saveScreenshot(w.window, QStringLiteral("mainwindow-labels.png"));

    // One copy again: the grid goes back to one cell per photo.
    fill->setChecked(false);
    copies->setValue(1);
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(2));
}

void TestMainWindow::gridLaysOutLabelSheets()
{
    using pk::app::LengthSpinBox;
    using pk::core::mmToPt;
    OpenWindow w;
    QVERIFY(w.open());
    QUndoStack *history = w.window.undoStack();
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(2);
    auto *sheets = child<QComboBox>(w.window, "gridLabelSheet");
    auto *cells = child<QComboBox>(w.window, "gridCells");
    auto *paper = child<QComboBox>(w.window, "paper");
    // A fresh grid lays out no label sheet.
    QCOMPARE(sheets->currentIndex(), -1);
    QCOMPARE(sheets->placeholderText(), QStringLiteral("None"));
    QCOMPARE(sheets->count(), static_cast<int>(pk::core::labelSheets().size()) + 1);

    // Choosing one sets the paper, the margin, the cells and the marks.
    const pk::core::LabelSheet *l7160 = pk::core::findLabelSheet(u"L7160");
    int index = sheets->findData(l7160->key());
    QVERIFY(index >= 0);
    QCOMPARE(sheets->itemText(index), pk::core::labelSheetName(*l7160));
    child<QComboBox>(w.window, "orientation")->setCurrentIndex(2);
    child<LengthSpinBox>(w.window, "bleed")->setPoints(mmToPt(3.0));
    sheets->setCurrentIndex(index);
    emit sheets->activated(index);
    QCOMPARE(history->undoText(),
             QStringLiteral("Label sheet “%1”").arg(pk::core::labelSheetName(*l7160)));
    QCOMPARE(sheets->currentIndex(), index);
    QCOMPARE(paper->currentData().toString(), QStringLiteral("A4"));
    QCOMPARE(child<QComboBox>(w.window, "orientation")->currentIndex(), 1);
    QVERIFY(qAbs(child<LengthSpinBox>(w.window, "margin")->points() - mmToPt(7.21)) < 0.01);
    QCOMPARE(child<LengthSpinBox>(w.window, "bleed")->points(), 0.0);
    QVERIFY(!child<QCheckBox>(w.window, "cropMarks")->isChecked());
    QVERIFY(!child<QCheckBox>(w.window, "cutLines")->isChecked());
    QCOMPARE(cells->currentData().toString(), QStringLiteral("placed"));
    QCOMPARE(child<QSpinBox>(w.window, "gridColumns")->value(), 3);
    QCOMPARE(child<QSpinBox>(w.window, "gridRows")->value(), 7);
    QVERIFY(child<LengthSpinBox>(w.window, "gridFirstLeft")->isVisibleTo(&w.window));
    QVERIFY(qAbs(child<LengthSpinBox>(w.window, "gridFirstTop")->points() - mmToPt(15.15))
            < 0.01);
    QVERIFY(!child<QCheckBox>(w.window, "gridAutoRotate")->isChecked());
    QVERIFY(!child<QCheckBox>(w.window, "gridMixed")->isEnabled());
    // The photo goes on the first label.
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(1));
    const QRectF first = w.window.layout().sheets[0].placements[0].trim;
    QVERIFY(qAbs(first.left() - mmToPt(7.21)) < 0.01 && qAbs(first.top() - mmToPt(15.15)) < 0.01);

    // What goes on the labels leaves the sheet as it is.
    child<QCheckBox>(w.window, "gridFillSheets")->setChecked(true);
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(21));
    QCOMPARE(sheets->currentIndex(), index);
    QTRY_COMPARE(history->undoText(), QStringLiteral("A sheet of each"));
    saveScreenshot(w.window, QStringLiteral("mainwindow-label-sheet.png"));
    // Moving the labels does not: no listed sheet has them there.
    child<LengthSpinBox>(w.window, "gridFirstTop")->setPoints(mmToPt(16.0));
    QCOMPARE(sheets->currentIndex(), -1);
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(21));
    w.window.undo();
    QCOMPARE(sheets->currentIndex(), index);
    // Into the margin, which is as wide as the paper beside the labels, they do not fit.
    child<LengthSpinBox>(w.window, "gridFirstLeft")->setPoints(mmToPt(8.0));
    QCOMPARE(w.window.layout().sheetCount(), 0);
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("narrower margins")),
             qPrintable(summaryText(w.window)));
    w.window.undo();
    QCOMPARE(sheets->currentIndex(), index);
    child<LengthSpinBox>(w.window, "gridGap")->setPoints(mmToPt(3.0));
    QCOMPARE(sheets->currentIndex(), -1);
    w.window.undo();
    QCOMPARE(sheets->currentIndex(), index);

    // Another sheet on other paper, and the label presets, which show their sheets.
    const pk::core::LabelSheet *us = pk::core::findLabelSheet(u"5160");
    index = sheets->findData(us->key());
    sheets->setCurrentIndex(index);
    emit sheets->activated(index);
    QCOMPARE(paper->currentData().toString(), QStringLiteral("Letter"));
    QVERIFY(qAbs(child<LengthSpinBox>(w.window, "margin")->points() - 0.1875 * 72.0) < 0.01);
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(30));
    const std::vector<pk::core::LayoutPreset> presets = pk::batch::builtInPresets();
    const auto l7163 = std::find_if(presets.begin(), presets.end(), [](const auto &preset) {
        return preset.name.contains(QStringLiteral("L7163"));
    });
    QVERIFY(l7163 != presets.end());
    w.window.applyPreset(*l7163);
    QCOMPARE(sheets->currentData().toString(), pk::core::findLabelSheet(u"L7163")->key());
    // Undone step by step, back to the fresh grid.
    w.window.undo();
    QCOMPARE(sheets->currentData().toString(), us->key());
    w.window.undo();
    QCOMPARE(sheets->currentData().toString(), l7160->key());
    QVERIFY(child<QCheckBox>(w.window, "gridFillSheets")->isChecked());
    w.window.undo();
    w.window.undo();
    QCOMPARE(sheets->currentIndex(), -1);
    QCOMPARE(paper->currentData().toString(), QStringLiteral("A4"));
    QCOMPARE(cells->currentData().toString(), QStringLiteral("count"));
    QCOMPARE(child<QComboBox>(w.window, "orientation")->currentIndex(), 2);
}

void TestMainWindow::gridMixesOrientations()
{
    OpenWindow w;
    QVERIFY(w.open());
    QVERIFY(addPhotos(w.window, w.dir, 3));
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(2);
    child<pk::app::LengthSpinBox>(w.window, "margin")->setPoints(pk::core::mmToPt(5.0));
    auto *cells = child<QComboBox>(w.window, "gridCells");
    auto *mixed = child<QCheckBox>(w.window, "gridMixed");
    // Columns and rows share the sheet evenly: there is nothing to mix.
    QVERIFY(!mixed->isEnabled());

    // Two 10 x 15 cm cells fit on A4 one way; a third fits across below them.
    cells->setCurrentIndex(cells->findData(QStringLiteral("10x15cm")));
    QVERIFY(mixed->isEnabled());
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(2));
    mixed->setChecked(true);
    QCOMPARE(w.window.layout().sheetCount(), 2);
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(3));
    QVERIFY2(summaryText(w.window).contains(
                 QStringLiteral("Cells 100 × 150 mm, 2 × 1 and 1 × 1 turned on a portrait sheet")),
             qPrintable(summaryText(w.window)));
    QVERIFY(w.window.currentPreset().grid.mixedOrientation);
    saveScreenshot(w.window, QStringLiteral("mainwindow-mixed.png"));

    // Photos that keep their orientation leave nothing to mix either.
    child<QCheckBox>(w.window, "gridAutoRotate")->setChecked(false);
    QVERIFY(!mixed->isEnabled());
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(2));
    child<QCheckBox>(w.window, "gridAutoRotate")->setChecked(true);

    // A preset brings it back.
    pk::core::LayoutPreset preset = w.window.currentPreset();
    mixed->setChecked(false);
    w.window.applyPreset(preset);
    QVERIFY(mixed->isChecked());
    QCOMPARE(w.window.layout().sheets[0].placements.size(), size_t(3));
}

void TestMainWindow::gridPrintsBacks()
{
    OpenWindow w;
    QVERIFY(w.open());
    QVERIFY(addPhotos(w.window, w.dir, 1));
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(2);
    auto *cells = child<QComboBox>(w.window, "gridCells");
    cells->setCurrentIndex(cells->findData(QStringLiteral("85x55mm")));
    child<QCheckBox>(w.window, "gridFillSheets")->setChecked(true);
    auto *backs = child<QComboBox>(w.window, "gridBacks");
    auto *flip = child<QComboBox>(w.window, "gridFlip");
    // The edge and the offset matter only with backs.
    QVERIFY(!flip->isVisibleTo(&w.window));
    QVERIFY(!child<pk::app::LengthSpinBox>(w.window, "gridBackRight")->isVisibleTo(&w.window));

    // The second image on the back of every card of the first.
    backs->setCurrentIndex(backs->findData(QStringLiteral("last")));
    QVERIFY(flip->isVisibleTo(&w.window));
    pk::core::Layout layout = w.window.layout();
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(layout.duplex, std::optional(pk::core::DuplexFlip::LongEdge));
    QVERIFY(!layout.sheets[0].back);
    QVERIFY(layout.sheets[1].back);
    QCOMPARE(layout.sheets[1].placements.size(), size_t(10));
    QCOMPARE(layout.sheets[1].placements[0].image, 1);
    QVERIFY2(summaryText(w.window).contains(
                 QStringLiteral("1 photo, 10 copies each, on 1 sheet, backs on the other side")),
             qPrintable(summaryText(w.window)));
    auto *view = w.window.findChild<pk::app::ImageListView *>(QStringLiteral("imageList"));
    QVERIFY(view->item(1)->text().section(u'\n', 0, 0).endsWith(QStringLiteral(" (back)")));
    QVERIFY(!view->item(0)->text().contains(QStringLiteral("(back)")));
    // The bar under the preview says which side it shows.
    auto *sheetCount = child<QLabel>(w.window, "sheetCount");
    QCOMPARE(sheetCount->text(), QStringLiteral("of 2"));
    child<QSpinBox>(w.window, "sheet")->setValue(2);
    QCOMPARE(sheetCount->text(), QStringLiteral("of 2, the back"));
    saveScreenshot(w.window, QStringLiteral("mainwindow-backs.png"));

    // The short edge, and backs moved half a millimetre right.
    flip->setCurrentIndex(flip->findData(QStringLiteral("short-edge")));
    child<pk::app::LengthSpinBox>(w.window, "gridBackRight")->setPoints(pk::core::mmToPt(0.5));
    layout = w.window.layout();
    QCOMPARE(layout.duplex, std::optional(pk::core::DuplexFlip::ShortEdge));
    // Upside down, and a quarter more for the upright picture to lie across.
    QCOMPARE(layout.sheets[1].placements[0].quarterTurns, 3);
    const pk::core::BackSettings settings = w.window.currentPreset().grid.backs;
    QCOMPARE(settings.images, pk::core::BackImages::Last);
    QCOMPARE(settings.flip, pk::core::DuplexFlip::ShortEdge);
    QCOMPARE(settings.offset, QPointF(pk::core::mmToPt(0.5), 0.0));

    // A front without its back says so.
    auto *range = child<QLineEdit>(w.window, "sheetRange");
    range->setText(QStringLiteral("1"));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("Sheet 1 goes without its other side")),
             qPrintable(summaryText(w.window)));
    range->clear();

    // In pairs, the second image is the first one's back.
    backs->setCurrentIndex(backs->findData(QStringLiteral("pairs")));
    QCOMPARE(w.window.layout().sheetCount(), 2);
    QVERIFY(view->item(1)->text().section(u'\n', 0, 0).endsWith(QStringLiteral(" (back)")));
    QVERIFY(addPhotos(w.window, w.dir, 1));
    QCOMPARE(w.window.layout().sheetCount(), 4);
    QVERIFY2(summaryText(w.window).contains(
                 QStringLiteral("The last photo has no back: add its back after it.")),
             qPrintable(summaryText(w.window)));

    // One side again: every image a front.
    const pk::core::LayoutPreset preset = w.window.currentPreset();
    backs->setCurrentIndex(backs->findData(QStringLiteral("none")));
    QVERIFY(!w.window.layout().duplex);
    QCOMPARE(w.window.layout().sheetCount(), 3);
    QVERIFY(!view->item(1)->text().contains(QStringLiteral("(back)")));

    // A preset brings the backs back.
    w.window.applyPreset(preset);
    QCOMPARE(backs->currentData().toString(), QStringLiteral("pairs"));
    QCOMPARE(flip->currentData().toString(), QStringLiteral("short-edge"));
    QCOMPARE(w.window.layout().sheetCount(), 4);

    // The last image alone is the back of nothing.
    backs->setCurrentIndex(backs->findData(QStringLiteral("last")));
    w.window.imageList()->clear();
    QVERIFY(addPhotos(w.window, w.dir, 1));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("add the fronts before it")),
             qPrintable(summaryText(w.window)));
    QVERIFY(!child<QAction>(w.window, "exportAction")->isEnabled());
}

// The words of the text on the pictures of every sheet of the window's layout.
void TestMainWindow::showsEveryPresetPosition()
{
    pk::app::MainWindow window;
    pk::core::LayoutPreset preset;
    preset.mode = pk::core::LayoutMode::Photo;
    preset.photo.alignment = Qt::AlignBottom | Qt::AlignRight;
    preset.text.caption.content = pk::core::CaptionContent::FileName;
    preset.text.caption.alignment = Qt::AlignVCenter | Qt::AlignLeft;
    window.applyPreset(preset);
    // Every position a preset file or the command line can give shows as it is, rather than
    // leaving the one shown before.
    QCOMPARE(child<QComboBox>(window, "photoPosition")->currentText(),
             QStringLiteral("Bottom right"));
    QCOMPARE(child<QComboBox>(window, "captionPosition")->currentText(),
             QStringLiteral("Middle left"));
    QCOMPARE(window.currentPreset().photo.alignment, preset.photo.alignment);
    QCOMPARE(window.currentPreset().text.caption.alignment, preset.text.caption.alignment);
}

QStringList pictureTexts(const pk::app::MainWindow &window)
{
    QStringList words;
    for (const pk::core::Sheet &sheet : window.layout().sheets) {
        for (const pk::core::PictureText &text : sheet.texts)
            words << text.text;
    }
    return words;
}

void TestMainWindow::printsTextOnPictures()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *caption = child<QComboBox>(w.window, "caption");
    auto *captionText = child<QLineEdit>(w.window, "captionText");
    auto *position = child<QComboBox>(w.window, "captionPosition");
    auto *watermark = child<QLineEdit>(w.window, "watermark");
    auto *opacity = child<QSpinBox>(w.window, "watermarkOpacity");
    QVERIFY(caption && captionText && position && watermark && opacity);
    // Posters print no text; the rest stays hidden until there is some.
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("poster"));
    QVERIFY(!caption->isEnabled());
    QVERIFY(!watermark->isEnabled());
    QVERIFY(!position->isVisibleTo(&w.window));
    QVERIFY(!opacity->isVisibleTo(&w.window));

    child<QTabWidget>(w.window, "modes")->setCurrentIndex(1);
    QVERIFY(caption->isEnabled());
    caption->setCurrentIndex(caption->findData(QStringLiteral("name")));
    QVERIFY(position->isVisibleTo(&w.window));
    QVERIFY(!captionText->isVisibleTo(&w.window));
    QCOMPARE(pictureTexts(w.window), QStringList{QStringLiteral("photo.png")});
    QCOMPARE(w.window.layout().sheets[0].texts[0].alignment, Qt::AlignRight | Qt::AlignVCenter);

    // A PNG of the program's own says nothing of the day it was taken.
    caption->setCurrentIndex(caption->findData(QStringLiteral("date")));
    QVERIFY(pictureTexts(w.window).isEmpty());
    QVERIFY2(
        summaryText(w.window).contains(QStringLiteral("1 photo has no date taken in its file")),
        qPrintable(summaryText(w.window)));

    caption->setCurrentIndex(caption->findData(QStringLiteral("text")));
    QVERIFY(captionText->isVisibleTo(&w.window));
    captionText->setText(QStringLiteral("© 2026 Jan"));
    position->setCurrentIndex(position->findData(QStringLiteral("top-left")));
    watermark->setText(QStringLiteral("PROOF"));
    QVERIFY(opacity->isVisibleTo(&w.window));
    // The changes so far are one step, named after the first control; then one of its own.
    QTRY_COMPARE(w.window.undoStack()->undoText(), QStringLiteral("Mode"));
    opacity->setValue(50);
    QCOMPARE(pictureTexts(w.window), QStringList({"PROOF", "© 2026 Jan"}));
    QCOMPARE(w.window.layout().sheets[0].texts[0].opacity, 0.5);
    QTRY_COMPARE(w.window.undoStack()->undoText(), QStringLiteral("Opacity"));
    const pk::core::TextSettings text = w.window.currentPreset().text;
    QCOMPARE(text.caption.content, pk::core::CaptionContent::Text);
    QCOMPARE(text.caption.text, QStringLiteral("© 2026 Jan"));
    QCOMPARE(text.caption.alignment, Qt::AlignTop | Qt::AlignLeft);
    QCOMPARE(text.watermark.text, QStringLiteral("PROOF"));
    QCOMPARE(text.watermark.opacity, 50);
    saveScreenshot(w.window, QStringLiteral("mainwindow-text.png"));

    // Contact sheets have captions of their own: the watermark alone.
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(3);
    QVERIFY(!caption->isEnabled());
    QVERIFY(watermark->isEnabled());
    QCOMPARE(pictureTexts(w.window), QStringList{QStringLiteral("PROOF")});
    QVERIFY(!w.window.currentPreset().text.caption.isOn());

    // A preset brings its text, and the settings keep it for the next run.
    pk::core::LayoutPreset grid;
    grid.mode = pk::core::LayoutMode::Grid;
    grid.text.caption.content = pk::core::CaptionContent::FileName;
    grid.text.watermark.text = QStringLiteral("NÁHLED");
    w.window.applyPreset(grid);
    QCOMPARE(caption->currentData().toString(), QStringLiteral("name"));
    QCOMPARE(watermark->text(), QStringLiteral("NÁHLED"));
    QCOMPARE(pictureTexts(w.window), QStringList({"NÁHLED", "photo.png"}));
    w.window.close(); // saves the settings
    pk::app::MainWindow next;
    QCOMPARE(child<QLineEdit>(next, "watermark")->text(), QStringLiteral("NÁHLED"));
    QCOMPARE(child<QComboBox>(next, "caption")->currentData().toString(), QStringLiteral("name"));
}

void TestMainWindow::contactSheetOfTheImages()
{
    OpenWindow w;
    QVERIFY(w.open());
    QVERIFY(addPhotos(w.window, w.dir, 2));
    child<QTabWidget>(w.window, "modes")->setCurrentIndex(3);
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("contact"));

    // An overview is not cut: no bleed and no marks.
    for (const char *name : {"cropMarks", "registrationMarks", "cutLines"})
        QVERIFY(!child<QCheckBox>(w.window, name)->isEnabled());
    QVERIFY(!child<pk::app::LengthSpinBox>(w.window, "bleed")->isEnabled());

    const pk::core::Sheet &sheet = w.window.layout().sheets.front();
    QCOMPARE(sheet.placements.size(), size_t(3));
    QVERIFY(sheet.cropMarks.empty());
    QStringList texts;
    for (const pk::core::SheetLabel &label : sheet.labels)
        texts << label.text;
    // The folder's name heads the sheet, the file names stand under the photos.
    QCOMPARE(texts.value(0), QDir(w.dir.path()).dirName());
    QVERIFY(texts.contains(QStringLiteral("Page 1 of 1")));
    QVERIFY(texts.contains(QStringLiteral("photo.png\n1600 × 1200 px")));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("4 × 5 photos per")),
             qPrintable(summaryText(w.window)));
    saveScreenshot(w.window, QStringLiteral("mainwindow-contact.png"));

    child<QLineEdit>(w.window, "contactTitle")->setText(QStringLiteral("Holidays"));
    QCOMPARE(w.window.layout().sheets.front().labels.front().text, QStringLiteral("Holidays"));
    child<QCheckBox>(w.window, "contactCaptions")->setChecked(false);
    QCOMPARE(w.window.layout().sheets.front().labels.size(), size_t(2));
}

void TestMainWindow::bookletOfTheImages()
{
    OpenWindow w;
    QVERIFY(w.open());
    QVERIFY(addPhotos(w.window, w.dir, 4));
    auto *modes = child<QTabWidget>(w.window, "modes");
    QCOMPARE(modes->count(), 5);
    QCOMPARE(modes->tabText(4), QStringLiteral("Booklet"));
    modes->setCurrentWidget(child<QWidget>(w.window, "bookletPanel"));
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("booklet"));
    QVERIFY(w.window.currentPanel()->usesAllImages());
    QUndoStack *history = w.window.undoStack();
    QTRY_COMPARE(history->undoText(), QStringLiteral("Mode"));

    // Trimmed folded and stitched: no cut lines across the sheets.
    QVERIFY(child<QCheckBox>(w.window, "cropMarks")->isEnabled());
    QVERIFY(child<QCheckBox>(w.window, "registrationMarks")->isEnabled());
    QVERIFY(!child<QCheckBox>(w.window, "cutLines")->isEnabled());
    QVERIFY(child<pk::app::LengthSpinBox>(w.window, "bleed")->isEnabled());

    // Five pages and three blanks before the last on two sheets, each followed by its back.
    pk::core::Layout layout = w.window.layout();
    QCOMPARE(layout.sheetCount(), 4);
    QCOMPARE(layout.duplex, std::optional(pk::core::DuplexFlip::ShortEdge));
    QVERIFY(layout.sheets[1].back);
    QCOMPARE(layout.sheets[0].placements.size(), size_t(2));
    QCOMPARE(layout.sheets[0].placements[0].image, 4); // the back cover
    QCOMPARE(layout.sheets[0].placements[1].image, 0); // the front cover
    QString summary = summaryText(w.window);
    QVERIFY2(summary.contains(QStringLiteral("two on each side of a landscape sheet")),
             qPrintable(summary));
    QVERIFY2(summary.contains(QStringLiteral("8 pages on 2 sheets, both sides turned on the "
                                             "short edge; 3 blank pages before the last")),
             qPrintable(summary));
    // The sample is 4:3, the photos after it 2:3 and 3:2.
    QVERIFY2(summary.contains(QStringLiteral("4 pages have another shape than the first")),
             qPrintable(summary));
    QVERIFY(!summary.contains(QStringLiteral("crop marks")));
    auto *sheetCount = child<QLabel>(w.window, "sheetCount");
    QCOMPARE(sheetCount->text(), QStringLiteral("of 4"));
    child<QSpinBox>(w.window, "sheet")->setValue(2);
    QCOMPARE(sheetCount->text(), QStringLiteral("of 4, the back"));
    saveScreenshot(w.window, QStringLiteral("mainwindow-booklet.png"));

    // Creep for paper 0.2 mm thick: the inner sheet's pages move toward the fold.
    auto *thickness = child<QDoubleSpinBox>(w.window, "bookletThickness");
    QCOMPARE(thickness->text(), QStringLiteral("None"));
    thickness->setValue(0.2);
    QTRY_COMPARE(history->undoText(), QStringLiteral("Paper thickness"));
    summary = summaryText(w.window);
    QVERIFY2(summary.contains(QStringLiteral("For creep, the pages of the innermost sheets move "
                                             "0.20 mm toward the fold.")),
             qPrintable(summary));
    QVERIFY(std::abs(w.window.currentPreset().booklet.paperThickness - pk::core::mmToPt(0.2))
            < 1e-9);

    // Signatures of one sheet each, which no creep reaches.
    auto *binding = child<QComboBox>(w.window, "bookletBinding");
    auto *sheets = child<QSpinBox>(w.window, "bookletSheets");
    QVERIFY(!sheets->isVisibleTo(&w.window));
    binding->setCurrentIndex(binding->findData(QStringLiteral("signatures")));
    QVERIFY(sheets->isVisibleTo(&w.window));
    QTRY_COMPARE(history->undoText(), QStringLiteral("Binding"));
    sheets->setValue(1);
    QTRY_COMPARE(history->undoText(), QStringLiteral("Sheets per signature"));
    summary = summaryText(w.window);
    QVERIFY2(summary.contains(QStringLiteral("8 pages on 2 sheets, 2 signatures")),
             qPrintable(summary));
    QVERIFY(!summary.contains(QStringLiteral("creep")));
    const pk::core::BookletSettings booklet = w.window.currentPreset().booklet;
    QCOMPARE(booklet.binding, pk::core::Binding::Signatures);
    QCOMPARE(booklet.sheetsPerSignature, 1);

    // Each change was a step of its own, named after its control.
    w.window.undo();
    QCOMPARE(sheets->value(), pk::core::kDefaultSheetsPerSignature);
    QCOMPARE(history->undoText(), QStringLiteral("Binding"));
    w.window.undo();
    QCOMPARE(binding->currentData().toString(), QStringLiteral("saddle"));
    QCOMPARE(history->undoText(), QStringLiteral("Paper thickness"));

    // Folded twice: four pages to each side of one sheet, upside down in the top row.
    auto *folds = child<QComboBox>(w.window, "bookletFolds");
    QCOMPARE(folds->currentData().toInt(), 1);
    folds->setCurrentIndex(folds->findData(2));
    QTRY_COMPARE(history->undoText(), QStringLiteral("Folds"));
    summary = summaryText(w.window);
    QVERIFY2(summary.contains(QStringLiteral("four on each side of a landscape sheet folded "
                                             "twice")),
             qPrintable(summary));
    QVERIFY2(summary.contains(QStringLiteral("8 pages on 1 sheet, both sides turned on the "
                                             "short edge; 3 blank pages before the last")),
             qPrintable(summary));
    QVERIFY2(summary.contains(QStringLiteral("the head is cut open")), qPrintable(summary));
    layout = w.window.layout();
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(w.window.currentPreset().booklet.folds, 2);
    const double middle = layout.sheets[0].size.width() / 2.0;
    const auto coverOf = [](const pk::core::Layout &sheets) {
        for (const pk::core::Placement &placement : sheets.sheets[0].placements) {
            if (placement.image == 0)
                return placement;
        }
        return pk::core::Placement{-1, {}, {}, {}, 0, 0.0};
    };
    QVERIFY(coverOf(layout).trim.left() >= middle - 1e-6);

    // Bound at the right: the front cover left of the spine.
    auto *edge = child<QComboBox>(w.window, "bookletEdge");
    edge->setCurrentIndex(edge->findData(QStringLiteral("right")));
    QTRY_COMPARE(history->undoText(), QStringLiteral("Bound at"));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("1 sheet, bound at the right, both")),
             qPrintable(summaryText(w.window)));
    QCOMPARE(w.window.currentPreset().booklet.edge, pk::core::BindingEdge::Right);
    QVERIFY(coverOf(w.window.layout()).trim.right() <= middle + 1e-6);

    // A6 pages, turned to the pages lying across, fill the quarters: no room for the margins.
    auto *pageSize = child<QComboBox>(w.window, "bookletPageSize");
    auto *pageWidth = child<pk::app::LengthSpinBox>(w.window, "bookletPageWidth");
    auto *pageHeight = child<pk::app::LengthSpinBox>(w.window, "bookletPageHeight");
    QCOMPARE(pageSize->currentData().toString(), QStringLiteral("auto"));
    QVERIFY(!pageWidth->isVisibleTo(&w.window));
    pageSize->setCurrentIndex(pageSize->findData(QStringLiteral("A6")));
    QTRY_COMPARE(history->undoText(), QStringLiteral("Page size"));
    QCOMPARE(summaryText(w.window),
             QStringLiteral("The pages do not fit inside the margins of the folded sheet."));
    // A size of one's own.
    pageSize->setCurrentIndex(pageSize->findData(QStringLiteral("custom")));
    QVERIFY(pageWidth->isVisibleTo(&w.window));
    QVERIFY(pageHeight->isVisibleTo(&w.window));
    QCoreApplication::processEvents(); // a step of its own
    pageWidth->setPoints(pk::core::mmToPt(120.0));
    QTRY_COMPARE(history->undoText(), QStringLiteral("Width"));
    pageHeight->setPoints(pk::core::mmToPt(80.0));
    summary = summaryText(w.window);
    QVERIFY2(summary.startsWith(QStringLiteral("Pages 120 × 80 mm, four on each side")),
             qPrintable(summary));
    QVERIFY2(summary.contains(QStringLiteral("another shape than the page size")),
             qPrintable(summary));
    QCOMPARE(w.window.currentPreset().booklet.pageSize,
             QSizeF(pk::core::mmToPt(120.0), pk::core::mmToPt(80.0)));
    saveScreenshot(w.window, QStringLiteral("mainwindow-booklet-quarto.png"));

    // Presets bring the booklet's settings along.
    pk::core::LayoutPreset preset = pk::batch::builtInPresets().back();
    QCOMPARE(preset.mode, pk::core::LayoutMode::Booklet);
    preset.booklet.binding = pk::core::Binding::Signatures;
    preset.booklet.sheetsPerSignature = 3;
    w.window.applyPreset(preset);
    QCOMPARE(binding->currentData().toString(), QStringLiteral("signatures"));
    QCOMPARE(sheets->value(), 3);
    QCOMPARE(thickness->value(), 0.0);
    QCOMPARE(folds->currentData().toInt(), 2);
    QCOMPARE(edge->currentData().toString(), QStringLiteral("left"));
    QCOMPARE(pageSize->currentData().toString(), QStringLiteral("auto"));
    QVERIFY(!child<QCheckBox>(w.window, "cropMarks")->isChecked());
    // A preset's page size shows as one of the list, either way round, or as its own.
    preset.booklet.pageSize = QSizeF(pk::core::mmToPt(148.0), pk::core::mmToPt(105.0));
    w.window.applyPreset(preset);
    QCOMPARE(pageSize->currentData().toString(), QStringLiteral("A6"));
    preset.booklet.pageSize = QSizeF(pk::core::mmToPt(90.0), pk::core::mmToPt(130.0));
    w.window.applyPreset(preset);
    QCOMPARE(pageSize->currentData().toString(), QStringLiteral("custom"));
    QVERIFY(std::abs(pageWidth->points() - pk::core::mmToPt(90.0)) < 1e-9);
}

void TestMainWindow::remembersBookletSettings()
{
    {
        pk::app::MainWindow window;
        auto *binding = child<QComboBox>(window, "bookletBinding");
        binding->setCurrentIndex(binding->findData(QStringLiteral("signatures")));
        child<QSpinBox>(window, "bookletSheets")->setValue(6);
        child<QDoubleSpinBox>(window, "bookletThickness")->setValue(0.12);
        auto *folds = child<QComboBox>(window, "bookletFolds");
        folds->setCurrentIndex(folds->findData(3));
        auto *edge = child<QComboBox>(window, "bookletEdge");
        edge->setCurrentIndex(edge->findData(QStringLiteral("right")));
        auto *pageSize = child<QComboBox>(window, "bookletPageSize");
        pageSize->setCurrentIndex(pageSize->findData(QStringLiteral("custom")));
        child<pk::app::LengthSpinBox>(window, "bookletPageWidth")
            ->setPoints(pk::core::mmToPt(66.0));
        child<QTabWidget>(window, "modes")->setCurrentIndex(4);
        window.close();
    }
    pk::app::MainWindow window;
    QCOMPARE(window.currentPanel()->key(), QStringLiteral("booklet"));
    QCOMPARE(child<QComboBox>(window, "bookletBinding")->currentData().toString(),
             QStringLiteral("signatures"));
    QCOMPARE(child<QSpinBox>(window, "bookletSheets")->value(), 6);
    QCOMPARE(child<QDoubleSpinBox>(window, "bookletThickness")->value(), 0.12);
    QCOMPARE(child<QComboBox>(window, "bookletFolds")->currentData().toInt(), 3);
    QCOMPARE(child<QComboBox>(window, "bookletEdge")->currentData().toString(),
             QStringLiteral("right"));
    QCOMPARE(child<QComboBox>(window, "bookletPageSize")->currentData().toString(),
             QStringLiteral("custom"));
    QVERIFY(std::abs(child<pk::app::LengthSpinBox>(window, "bookletPageWidth")->points()
                     - pk::core::mmToPt(66.0))
            < 1e-9);
}

namespace {

// The preset as a file keeps it, without the marks: the window shows only some of them.
QJsonObject withoutMarks(const pk::core::LayoutPreset &preset)
{
    QJsonObject json = pk::core::presetToJson(preset);
    json.remove(QStringLiteral("marks"));
    json.remove(QStringLiteral("name"));
    return json;
}

// The "Delete Preset" submenu.
QMenu *deleteMenu(QMenu *menu)
{
    for (QAction *action : menu->actions()) {
        if (action->menu())
            return action->menu();
    }
    return nullptr;
}

QAction *menuAction(QMenu *menu, const QString &text)
{
    for (QAction *action : menu->actions()) {
        if (action->text() == text)
            return action;
    }
    return nullptr;
}

} // namespace

void TestMainWindow::appliesBuiltInPresets()
{
    QTemporaryDir dir;
    const QString path = writeSamplePhoto(dir);
    pk::app::MainWindow window;
    window.setPresetFolder(dir.filePath(QStringLiteral("presets")));
    QVERIFY(window.openImage(path));

    for (const pk::core::LayoutPreset &preset : pk::batch::builtInPresets()) {
        window.applyPreset(preset);
        QCOMPARE(window.currentPanel()->key(), pk::core::modeKey(preset.mode));
        QCOMPARE(withoutMarks(window.currentPreset()), withoutMarks(preset));
        QVERIFY2(window.layout().isValid(), qPrintable(window.layout().error));
    }
    // The last, an A6 booklet folded twice: one page, the front cover, and seven blanks on
    // a sheet and its back.
    QCOMPARE(window.layout().sheetCount(), 2);

    // A custom paper size, and one margin for all sides.
    pk::core::LayoutPreset poster;
    poster.paperSize = QSizeF(pk::core::mmToPt(300.0), pk::core::mmToPt(400.0));
    poster.margins = QMarginsF(pk::core::mmToPt(5.0), pk::core::mmToPt(8.0),
                               pk::core::mmToPt(5.0), pk::core::mmToPt(5.0));
    poster.poster.sizing = pk::core::PosterSizing::Height;
    poster.poster.length = pk::core::mmToPt(600.0);
    poster.marks.cropMarks = false;
    window.applyPreset(poster);
    QCOMPARE(child<QComboBox>(window, "paper")->currentData().toString(),
             QStringLiteral("custom"));
    QCOMPARE(child<QDoubleSpinBox>(window, "paperWidth")->value(), 300.0);
    QCOMPARE(child<QDoubleSpinBox>(window, "margin")->value(), 8.0);
    QVERIFY(!child<QCheckBox>(window, "cropMarks")->isChecked());
    const pk::core::LayoutPreset shown = window.currentPreset();
    QCOMPARE(shown.poster.sizing, pk::core::PosterSizing::Height);
    QVERIFY(std::abs(shown.poster.length - pk::core::mmToPt(600.0)) < 0.01);
    QVERIFY(std::abs(window.layout().sheets.front().size.height()
                     - std::max(poster.paperSize.width(), poster.paperSize.height()))
                < 0.01
            || std::abs(window.layout().sheets.front().size.width()
                        - std::max(poster.paperSize.width(), poster.paperSize.height()))
                   < 0.01);
}

void TestMainWindow::savesAndDeletesPresets()
{
    QTemporaryDir dir;
    const QString path = writeSamplePhoto(dir);
    pk::app::MainWindow window;
    window.setPresetFolder(dir.filePath(QStringLiteral("presets")));
    QVERIFY(window.openImage(path));
    QMenu *menu = window.presetMenu();
    QVERIFY(menuAction(menu, QStringLiteral("A4 poster 3×3")));
    QVERIFY(deleteMenu(menu) && !deleteMenu(menu)->isEnabled());

    window.applyPreset(pk::batch::builtInPresets().front());
    child<QSpinBox>(window, "sheetsAcross")->setValue(4);
    child<QSpinBox>(window, "sheetsDown")->setValue(1);
    const int sheets = window.layout().sheetCount();
    QString error;
    QVERIFY2(window.savePreset(QStringLiteral(" Wall & door "), &error), qPrintable(error));
    QVERIFY(!window.savePreset(QStringLiteral("A4 contact sheet"), &error));
    QVERIFY(error.contains(QStringLiteral("built-in")));

    emit menu->aboutToShow();
    QAction *wall = menuAction(menu, QStringLiteral("Wall && door"));
    QVERIFY(wall);
    QVERIFY(deleteMenu(menu)->isEnabled());
    QVERIFY(menuAction(deleteMenu(menu), QStringLiteral("Wall && door")));

    // Another mode, then the preset brings the poster back.
    child<QTabWidget>(window, "modes")->setCurrentIndex(1);
    wall->trigger();
    QCOMPARE(window.currentPanel()->key(), QStringLiteral("poster"));
    QCOMPARE(child<QSpinBox>(window, "sheetsAcross")->value(), 4);
    QCOMPARE(child<QSpinBox>(window, "sheetsDown")->value(), 1);
    QCOMPARE(window.layout().sheetCount(), sheets);
    QVERIFY(sheets != 9); // not what the built-in preset gives

    QVERIFY2(window.deletePreset(QStringLiteral("wall-door"), &error), qPrintable(error));
    emit menu->aboutToShow();
    QVERIFY(!menuAction(menu, QStringLiteral("Wall && door")));
}

void TestMainWindow::savesAndOpensJobs()
{
    QTemporaryDir dir;
    const QString first = writeSamplePhoto(dir);
    QVERIFY(QFile::copy(first, dir.filePath(QStringLiteral("second.png"))));
    const QString jobPath = dir.filePath(QStringLiteral("holiday.pkjob"));
    {
        pk::app::MainWindow window;
        window.addImages({first, dir.filePath(QStringLiteral("second.png"))});
        QTRY_VERIFY(!window.imageList()->isLoading());
        window.imageList()->setCurrentIndex(1);
        window.rotate(1);
        pk::core::LayoutPreset contact = pk::batch::builtInPresets()[2];
        contact.contact.title = QStringLiteral("Holiday");
        window.applyPreset(contact);
        QString error;
        QVERIFY2(window.saveJob(jobPath, &error), qPrintable(error));
    }

    pk::app::MainWindow window;
    QString error;
    QVERIFY(!window.openJob(dir.filePath(QStringLiteral("missing.pkjob")), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY2(window.openJob(jobPath, &error), qPrintable(error));
    QCOMPARE(window.imageList()->count(), 2);
    QTRY_VERIFY(!window.imageList()->isLoading());
    QCOMPARE(window.imageList()->entry(0)->adjust.quarterTurns, 0);
    QCOMPARE(window.imageList()->entry(1)->adjust.quarterTurns, 1);
    QCOMPARE(window.currentPanel()->key(), QStringLiteral("contact"));
    QCOMPARE(child<QLineEdit>(window, "contactTitle")->text(), QStringLiteral("Holiday"));
    QVERIFY2(window.layout().isValid(), qPrintable(window.layout().error));
    QCOMPARE(window.layout().sheets.front().placements.size(), size_t(2));
}

void TestMainWindow::remembersOpenedFiles()
{
    using pk::app::RecentKind;
    using pk::app::recentFiles;
    QTemporaryDir dir;
    const QString photo = writeSamplePhoto(dir);
    const QString second = dir.filePath(QStringLiteral("second.png"));
    QVERIFY(QFile::copy(photo, second));
    const QString jobPath = dir.filePath(QStringLiteral("holiday.pkjob"));

    pk::app::MainWindow window;
    QVERIFY(recentFiles(RecentKind::Images).isEmpty());
    QVERIFY(window.openImage(photo));
    window.addImages({second});
    QCOMPARE(recentFiles(RecentKind::Images), (QStringList{second, photo}));
    // Opened again, a file moves to the top; one that cannot be opened is not remembered.
    QVERIFY(window.openImage(photo));
    QVERIFY(!window.openImage(dir.filePath(QStringLiteral("missing.png"))));
    QCOMPARE(recentFiles(RecentKind::Images), (QStringList{photo, second}));

    // A job is remembered itself, not its images.
    QVERIFY(window.saveJob(jobPath));
    pk::app::forgetFile(RecentKind::Images, photo);
    QVERIFY(window.openJob(jobPath));
    QCOMPARE(recentFiles(RecentKind::Jobs), QStringList{jobPath});
    QCOMPARE(recentFiles(RecentKind::Images), QStringList{second});

    // The pages of a PDF are one file; a relative path becomes absolute.
    const QString pdf = dir.filePath(QStringLiteral("pages.pdf"));
    QVERIFY(QFile::copy(photo, pdf));
    pk::app::rememberFiles(RecentKind::Images, {pdf + QStringLiteral("#page=1"),
                                                pdf + QStringLiteral("#page=2"),
                                                QDir::current().relativeFilePath(photo)});
    QCOMPARE(recentFiles(RecentKind::Images), (QStringList{pdf, photo, second}));

    // Many images at once: the first of them stay, and the job too.
    QVERIFY(addPhotos(window, dir, pk::app::kMaxRecentFiles + 2));
    QCOMPARE(recentFiles(RecentKind::Images).size(), pk::app::kMaxRecentFiles);
    QCOMPARE(recentFiles(RecentKind::Images).constFirst(),
             dir.filePath(QStringLiteral("extra-0.png")));
    QCOMPARE(recentFiles(RecentKind::Jobs), QStringList{jobPath});
}

void TestMainWindow::opensRecentFiles()
{
    using pk::app::RecentKind;
    using pk::app::recentFiles;
    QTemporaryDir dir;
    const QString photo = writeSamplePhoto(dir);
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("other")));
    const QString namesake = dir.filePath(QStringLiteral("other/photo.png"));
    const QString lone = dir.filePath(QStringLiteral("a & b.png"));
    QVERIFY(QFile::copy(photo, namesake) && QFile::copy(photo, lone));
    const QString jobPath = dir.filePath(QStringLiteral("holiday.pkjob"));

    pk::app::MainWindow window;
    QMenu *fileMenu = window.menuBar()->actions().constFirst()->menu();
    auto *recent = child<QMenu>(window, "recentMenu");
    QVERIFY(fileMenu && recent);
    QVERIFY(!recent->isEnabled());
    const auto entry = [&](const QString &path) -> QAction * {
        emit fileMenu->aboutToShow(); // the menu fills itself then
        for (QAction *action : recent->actions()) {
            if (action->data().toString() == path)
                return action;
        }
        return nullptr;
    };

    window.addImages({photo, namesake, lone});
    QVERIFY(window.saveJob(jobPath));
    QVERIFY(window.openJob(jobPath));
    QTRY_VERIFY(!window.imageList()->isLoading());
    QVERIFY(entry(photo) && entry(namesake) && entry(jobPath));
    QVERIFY(recent->isEnabled());
    // Files of the same name show their folders, and & is no shortcut.
    QCOMPARE(entry(lone)->text(), QStringLiteral("a && b.png"));
    QCOMPARE(entry(photo)->text(),
             QStringLiteral("photo.png (%1)").arg(QDir::toNativeSeparators(dir.path())));
    QCOMPARE(entry(photo)->toolTip(), QDir::toNativeSeparators(photo));

    // An image takes the place of those in the list, a job brings its own back.
    entry(namesake)->trigger();
    QCOMPARE(window.imageList()->paths(), QStringList{namesake});
    QCOMPARE(recentFiles(RecentKind::Images).constFirst(), namesake);
    entry(jobPath)->trigger();
    QCOMPARE(window.imageList()->count(), 3);

    // A file that is gone says so and leaves the menu; the list of images stays.
    // Windows does not remove a file while the list reads it.
    QTRY_VERIFY(!window.imageList()->isLoading());
    QTRY_VERIFY(QFile::remove(lone) || !QFile::exists(lone));
    QString message;
    QTimer::singleShot(0, &window, [&message] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            message = box->text();
            box->accept();
        }
    });
    entry(lone)->trigger();
    QVERIFY2(message.contains(QStringLiteral("a & b.png")), qPrintable(message));
    QCOMPARE(window.imageList()->count(), 3);
    QVERIFY(!entry(lone));

    child<QAction>(window, "clearRecentAction")->trigger();
    QVERIFY(!entry(photo) && !entry(jobPath));
    QVERIFY(!recent->isEnabled());
}

namespace {

// Writes `text` into the file `name` in `dir`; its path, or empty when it cannot.
QString writeText(const QTemporaryDir &dir, const QString &name, const QByteArray &text)
{
    QFile file(dir.filePath(name));
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size())
        return QString();
    return file.fileName();
}

// The window's mode tabs: 0 poster, 1 photo, 2 grid, 3 contact sheet.
void showMode(pk::app::MainWindow &window, int index)
{
    child<QTabWidget>(window, "modes")->setCurrentIndex(index);
}

// Business cards of 85 × 55 mm on A4, ten to a sheet.
pk::core::LayoutPreset cardPreset()
{
    pk::core::LayoutPreset preset;
    preset.mode = pk::core::LayoutMode::Grid;
    preset.margins = QMarginsF(pk::core::mmToPt(5), pk::core::mmToPt(5), pk::core::mmToPt(5),
                               pk::core::mmToPt(5));
    preset.grid.cells.cells = pk::core::GridCells::Size;
    preset.grid.cells.cellSize = QSizeF(pk::core::mmToPt(85), pk::core::mmToPt(55));
    return preset;
}

} // namespace

void TestMainWindow::numbersPiecesWithFields()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *fields = child<pk::app::FieldsPanel>(w.window, "fields");
    auto *add = child<QPushButton>(w.window, "addField");
    auto *text = child<QLineEdit>(w.window, "fieldText");
    auto *list = child<QListWidget>(w.window, "fieldList");
    auto *size = child<QDoubleSpinBox>(w.window, "fieldSize");
    QVERIFY(fields && add && text && list && size);
    // Posters and contact sheets print no fields.
    QVERIFY(!fields->isEnabled());
    showMode(w.window, 3);
    QVERIFY(!fields->isEnabled());

    // Ten numbered tickets of one picture.
    w.window.applyPreset(cardPreset());
    QVERIFY(fields->isEnabled());
    child<QCheckBox>(w.window, "gridFillSheets")->setChecked(true);
    QVERIFY(!text->isEnabled()); // no field chosen yet
    add->click();
    QCOMPARE(list->count(), 1);
    QVERIFY(text->isEnabled());
    text->setText(QStringLiteral("No. {n:000}"));
    QCOMPARE(list->item(0)->text(), QStringLiteral("No. {n:000}"));
    child<QSpinBox>(w.window, "numberStart")->setValue(41);
    QTRY_COMPARE(w.window.undoStack()->undoText(), QStringLiteral("A sheet of each"));
    size->setValue(9.5);
    QStringList numbers = pictureTexts(w.window);
    QCOMPARE(numbers.size(), 10);
    QCOMPARE(numbers.first(), QStringLiteral("No. 041"));
    QCOMPARE(numbers.last(), QStringLiteral("No. 050"));
    QCOMPARE(w.window.layout().sheets[0].texts[0].fontSize, 9.5);
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("Numbered 41 to 50.")),
             qPrintable(summaryText(w.window)));
    // The settings are steps of the undo history, named after their controls.
    QTRY_COMPARE(w.window.undoStack()->undoText(), QStringLiteral("Size"));
    w.window.undo();
    QCOMPARE(w.window.layout().sheets[0].texts[0].fontSize, pk::core::kDefaultFieldSize);
    QCOMPARE(size->value(), pk::core::kDefaultFieldSize);
    w.window.redo();
    QCOMPARE(size->value(), 9.5);

    // A second field, and the first one removed again.
    add->click();
    QCOMPARE(list->count(), 2);
    QCOMPARE(fields->currentField(), 1);
    text->setText(QStringLiteral("Admit one"));
    QCOMPARE(pictureTexts(w.window).size(), 20);
    QTRY_COMPARE(w.window.undoStack()->undoText(), QStringLiteral("Fields"));
    const int steps = w.window.undoStack()->count();
    list->setCurrentRow(0);
    child<QPushButton>(w.window, "removeField")->click();
    QCOMPARE(list->count(), 1);
    QCOMPARE(pictureTexts(w.window).first(), QStringLiteral("Admit one"));
    QTRY_COMPARE(w.window.undoStack()->count(), steps + 1);
    QCOMPARE(w.window.undoStack()->undoText(), QStringLiteral("Fields"));
    w.window.undo();
    QCOMPARE(list->count(), 2);
    QCOMPARE(pictureTexts(w.window).first(), QStringLiteral("No. 041"));

    // The current preset keeps them, and the settings keep them for the next run.
    const pk::core::FieldSettings kept = w.window.currentPreset().fields;
    QCOMPARE(kept.fields.size(), size_t(2));
    QCOMPARE(kept.numbering.start, 41);
    QCOMPARE(w.window.jobSettings().value(QStringLiteral("data/field1/text")).toString(),
             QStringLiteral("No. {n:000}"));
    w.window.close();
    pk::app::MainWindow next;
    QCOMPARE(next.fieldsPanel()->fieldSettings(), kept);
    saveScreenshot(w.window, QStringLiteral("mainwindow-fields.png"));
}

void TestMainWindow::piecesFromADataFile()
{
    OpenWindow w;
    QVERIFY(w.open());
    QVERIFY(QDir(w.dir.path()).mkdir(QStringLiteral("photos")));
    QImage portrait(600, 900, QImage::Format_RGB32);
    portrait.fill(Qt::darkGreen);
    QVERIFY(portrait.save(w.dir.filePath(QStringLiteral("photos/ada.png"))));
    const QString csv = writeText(w.dir, QStringLiteral("guests.csv"),
                                  "Name;Photo\nAda;photos/ada.png\nAlan;\nGrace;gone.png\n");
    w.window.applyPreset(cardPreset());
    auto *fields = w.window.fieldsPanel();
    fields->addField();
    child<QLineEdit>(w.window, "fieldText")->setText(QStringLiteral("{Name} {Title}"));
    child<QSpinBox>(w.window, "gridCopies")->setValue(5);

    // Each row is a card; the copies have no say.
    w.window.setDataFile(csv);
    QCOMPARE(child<QLineEdit>(w.window, "dataFile")->text(), QStringLiteral("guests.csv"));
    QCOMPARE(w.window.layout().sheets.front().placements.size(), size_t(3));
    QCOMPARE(pictureTexts(w.window),
             (QStringList{"Ada {Title}", "Alan {Title}", "Grace {Title}"}));
    QVERIFY(!child<QSpinBox>(w.window, "gridCopies")->isEnabled());
    QString summary = summaryText(w.window);
    QVERIFY2(summary.contains(QStringLiteral("3 cards from guests.csv on 1 sheet")),
             qPrintable(summary));
    QVERIFY(summary.contains(QStringLiteral("The data file has no column “Title”")));

    // A column names each row's picture; one that cannot be read leaves its row the image
    // of the list.
    auto *pictureColumn = child<QComboBox>(w.window, "pictureColumn");
    QCOMPARE(pictureColumn->count(), 3); // none and the two columns
    pictureColumn->setCurrentIndex(pictureColumn->findData(QStringLiteral("Photo")));
    const pk::core::Sheet &sheet = w.window.layout().sheets.front();
    QCOMPARE(sheet.placements[0].image, 1); // after the one image of the list
    QCOMPARE(sheet.placements[1].image, 0);
    QCOMPARE(sheet.placements[2].image, 0);
    summary = summaryText(w.window);
    QVERIFY2(summary.contains(QStringLiteral("1 picture the data file names cannot be read")),
             qPrintable(summary));
    saveScreenshot(w.window, QStringLiteral("mainwindow-data.png"));
    saveScreenshot(*fields, QStringLiteral("mainwindow-data-panel.png"));

    // A photo is a sheet for each row.
    showMode(w.window, 1);
    QCOMPARE(w.window.layout().sheetCount(), 3);
    QVERIFY(summaryText(w.window).contains(QStringLiteral("3 sheets from guests.csv")));
    QCOMPARE(w.window.layout().sheets[0].placements[0].image, 1);

    // Choosing the file is a step of the undo history.
    QTRY_COMPARE(w.window.undoStack()->undoText(), QStringLiteral("Mode"));
    w.window.setDataFile(QString());
    QTRY_COMPARE(w.window.undoStack()->undoText(), QStringLiteral("Data file"));
    QCOMPARE(w.window.layout().sheetCount(), 1);
    w.window.undo();
    QCOMPARE(w.window.dataFile(), csv);
    QCOMPARE(w.window.layout().sheetCount(), 3);
    w.window.redo();
    QVERIFY(w.window.dataFile().isEmpty());

    // A file that is not UTF-8 says so.
    w.window.setDataFile(writeText(w.dir, QStringLiteral("old.csv"), "Jm\xe9no\nA\n"));
    QVERIFY2(summaryText(w.window).contains(QStringLiteral("The data file cannot be read")),
             qPrintable(summaryText(w.window)));
}

void TestMainWindow::dragsFieldsInThePreview()
{
    OpenWindow w;
    QVERIFY(w.open());
    showMode(w.window, 1);
    auto *fields = w.window.fieldsPanel();
    fields->addField();
    child<QLineEdit>(w.window, "fieldText")->setText(QStringLiteral("Certificate"));
    QTRY_COMPARE(w.window.undoStack()->undoText(), QStringLiteral("Mode"));
    const int steps = w.window.undoStack()->count();
    pk::app::PagePreview *preview = w.window.preview();
    const QRectF before = preview->fieldOnScreen(0);
    QVERIFY(!before.isEmpty());
    const QRectF box = fields->fieldSettings().fields.front().box;

    // Moved by its middle: the box moves with the mouse, and the numbers follow.
    const QPoint start = before.center().toPoint();
    QTest::mousePress(preview, Qt::LeftButton, {}, start);
    QTest::mouseMove(preview, start + QPoint(20, 10));
    QTest::mouseMove(preview, start + QPoint(40, 20));
    QTest::mouseRelease(preview, Qt::LeftButton, {}, start + QPoint(40, 20));
    const QRectF moved = preview->fieldOnScreen(0);
    const auto rects = [&] {
        const auto text = [](const QRectF &r) {
            return QStringLiteral("(%1, %2, %3 × %4)")
                .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
        };
        return QStringLiteral("before %1, moved %2, preview %3 × %4")
            .arg(text(before), text(moved))
            .arg(preview->width())
            .arg(preview->height());
    };
    QVERIFY2(std::abs(moved.left() - before.left() - 40.0) < 1.0, qPrintable(rects()));
    QVERIFY2(std::abs(moved.top() - before.top() - 20.0) < 1.0, qPrintable(rects()));
    QVERIFY(std::abs(moved.width() - before.width()) < 0.01);
    const QRectF movedBox = fields->fieldSettings().fields.front().box;
    QVERIFY(movedBox.left() > box.left() && movedBox.top() > box.top());
    QCOMPARE(child<pk::app::LengthSpinBox>(w.window, "fieldX")->points(), movedBox.left());
    QCOMPARE(w.window.layout().sheets[0].texts[0].centre,
             w.window.layout().sheets[0].placements[0].trim.topLeft() + movedBox.center());
    // The whole drag is one step of the history.
    QCOMPARE(w.window.undoStack()->count(), steps + 1);
    QCOMPARE(w.window.undoStack()->undoText(), QStringLiteral("Position"));

    // Resized by its bottom-right corner.
    const QPoint corner = moved.bottomRight().toPoint() - QPoint(1, 1);
    QTest::mousePress(preview, Qt::LeftButton, {}, corner);
    QTest::mouseMove(preview, corner + QPoint(30, 15));
    QTest::mouseRelease(preview, Qt::LeftButton, {}, corner + QPoint(30, 15));
    const QRectF resized = preview->fieldOnScreen(0);
    QVERIFY(std::abs(resized.left() - moved.left()) < 0.5);
    QVERIFY(resized.width() > moved.width() + 25.0);
    QVERIFY(resized.height() > moved.height() + 10.0);
    QCOMPARE(w.window.undoStack()->undoText(), QStringLiteral("Box"));

    w.window.undo();
    w.window.undo();
    QCOMPARE(fields->fieldSettings().fields.front().box, box);
    QVERIFY(std::abs(preview->fieldOnScreen(0).left() - before.left()) < 0.5);

    // A box 8 pixels high, less than the two edges' grips, still moves by its middle.
    const double pixelsPerPoint = before.height() / box.height();
    child<pk::app::LengthSpinBox>(w.window, "fieldHeight")->setPoints(8.0 / pixelsPerPoint);
    QTRY_VERIFY(std::abs(preview->fieldOnScreen(0).height() - 8.0) < 0.5);
    const QRectF low = preview->fieldOnScreen(0);
    QTest::mousePress(preview, Qt::LeftButton, {}, low.center().toPoint());
    QTest::mouseMove(preview, low.center().toPoint() + QPoint(10, 0));
    QTest::mouseRelease(preview, Qt::LeftButton, {}, low.center().toPoint() + QPoint(10, 0));
    const QRectF lowMoved = preview->fieldOnScreen(0);
    QVERIFY2(std::abs(lowMoved.height() - low.height()) < 0.01
                 && lowMoved.left() > low.left() + 5.0,
             qPrintable(QStringLiteral("%1 %2 → %3 %4")
                            .arg(low.left()).arg(low.height())
                            .arg(lowMoved.left()).arg(lowMoved.height())));

    // A photo turned to fit its cell turns its fields too, and a drag still moves the box
    // with the mouse. A preset brings its fields: this one none.
    w.window.applyPreset(cardPreset());
    QVERIFY(fields->fieldSettings().fields.empty());
    fields->addField();
    child<QLineEdit>(w.window, "fieldText")->setText(QStringLiteral("Name"));
    child<pk::app::LengthSpinBox>(w.window, "fieldWidth")->setPoints(pk::core::mmToPt(30));
    QImage tall(600, 900, QImage::Format_RGB32);
    tall.fill(Qt::darkBlue);
    const QString tallPath = w.dir.filePath(QStringLiteral("tall.png"));
    QVERIFY(tall.save(tallPath));
    QVERIFY(w.window.openImage(tallPath));
    QCOMPARE(w.window.layout().sheets[0].texts[0].angle, 90.0);
    const QRectF turned = preview->fieldOnScreen(0);
    QVERIFY(!turned.isEmpty());
    QVERIFY(turned.height() > turned.width()); // the box runs down the card
    const QPoint grab = turned.center().toPoint();
    QTest::mousePress(preview, Qt::LeftButton, {}, grab);
    QTest::mouseMove(preview, grab + QPoint(-10, 15));
    QTest::mouseRelease(preview, Qt::LeftButton, {}, grab + QPoint(-10, 15));
    const QRectF after = preview->fieldOnScreen(0);
    QVERIFY(std::abs(after.left() - turned.left() + 10.0) < 1.0);
    QVERIFY(std::abs(after.top() - turned.top() - 15.0) < 1.0);
    // Clicking a box chooses its field.
    fields->addField();
    QCOMPARE(fields->currentField(), 1);
    QTest::mouseClick(preview, Qt::LeftButton, {}, preview->fieldOnScreen(0).center().toPoint());
    QCOMPARE(fields->currentField(), 0);
}

void TestMainWindow::keepsFieldsInPresetsAndJobs()
{
    QTemporaryDir dir;
    const QString photo = writeSamplePhoto(dir);
    const QString csv = writeText(dir, QStringLiteral("names.csv"), "Name\nAda\nAlan\n");
    QTemporaryDir presets;
    const QString jobPath = dir.filePath(QStringLiteral("badges.pkjob"));
    {
        pk::app::MainWindow window;
        window.setPresetFolder(presets.path());
        QVERIFY(window.openImage(photo));
        pk::core::LayoutPreset preset = cardPreset();
        pk::core::TextField name;
        name.text = QStringLiteral("{Name}");
        name.colour = 0x1d4e89;
        name.fit = pk::core::TextFit::Wrap;
        preset.fields.fields = {name};
        preset.fields.numbering.digits = 3;
        window.applyPreset(preset);
        QCOMPARE(window.fieldsPanel()->fieldSettings(), preset.fields);
        QCOMPARE(child<QPushButton>(window, "fieldColour")->text(), QStringLiteral("#1d4e89"));
        QVERIFY(window.savePreset(QStringLiteral("Badges")));
        window.setDataFile(csv);
        QString error;
        QVERIFY2(window.saveJob(jobPath, &error), qPrintable(error));
        QCOMPARE(pictureTexts(window), (QStringList{"Ada", "Alan"}));
    }
    pk::app::MainWindow window;
    window.setPresetFolder(presets.path());
    const auto stored = window.presetStore().find(QStringLiteral("Badges"));
    QVERIFY(stored);
    QCOMPARE(stored->preset.fields.fields.front().text, QStringLiteral("{Name}"));
    QCOMPARE(stored->preset.fields.numbering.digits, 3);
    QString error;
    QVERIFY2(window.openJob(jobPath, &error), qPrintable(error));
    QTRY_VERIFY(!window.imageList()->isLoading());
    QCOMPARE(window.dataFile(), csv);
    QCOMPARE(pictureTexts(window), (QStringList{"Ada", "Alan"}));
    // Opening the job is one step: undoing it takes the data file back too.
    window.undo();
    QVERIFY(window.dataFile().isEmpty());
}

// A drawing of 60 x 40 px as a poster: a photo that small would print soft, a drawing never.
// It stays vectors in the PDF, or is rendered at the print resolution for a press or with
// its tones changed.
void TestMainWindow::drawingsPrintSharp()
{
    pk::app::MainWindow window;
    QString error;
    QVERIFY2(window.openImage(QFINDTESTDATA("data/vector/drawing.svg"), &error), qPrintable(error));
    const pk::app::ImageEntry *entry = window.imageList()->currentEntry();
    QVERIFY(entry && entry->vector);
    QVERIFY(entry->vectors.canKeep);
    QCOMPARE(entry->pixels, QSize(60, 40));
    QVERIFY2(summaryText(window).contains(QStringLiteral("Vector drawing, sharp at any size")),
             qPrintable(summaryText(window)));
    QVERIFY(!summaryText(window).contains(QStringLiteral("dpi")));
    QVERIFY(!summaryText(window).contains(QStringLiteral("soft")));
    const QListWidgetItem *item = child<QListWidget>(window, "imageList")->item(0);
    QVERIFY2(item->text().contains(QStringLiteral("Vector, sharp at any size")),
             qPrintable(item->text()));
    QVERIFY(item->toolTip().indexOf(QStringLiteral("soft")) < 0);

    auto *colour = child<QComboBox>(window, "pdfColour");
    colour->setCurrentIndex(colour->findData(QStringLiteral("fogra39")));
    QVERIFY2(summaryText(window).contains(QStringLiteral("Vector drawing, printed at 300 dpi")),
             qPrintable(summaryText(window)));
    QVERIFY(!summaryText(window).contains(QStringLiteral("soft")));
    QVERIFY2(item->text().contains(QStringLiteral("Vector, printed at 300 dpi")),
             qPrintable(item->text()));
    QVERIFY(item->toolTip().indexOf(QStringLiteral("soft")) < 0);

    colour->setCurrentIndex(0); // RGB
    QVERIFY(summaryText(window).contains(QStringLiteral("Vector drawing, sharp at any size")));
    pk::core::ImageAdjust adjust;
    adjust.tones.saturation = 50;
    window.setAdjust(adjust);
    QVERIFY2(summaryText(window).contains(QStringLiteral("Vector drawing, printed at 300 dpi")),
             qPrintable(summaryText(window)));
    QVERIFY(item->text().contains(QStringLiteral("Vector, printed at 300 dpi")));
}

// A PDF of two pages opens as two images, each cut at its trim when it has a bleed, and a
// job keeps the pages and the crops.
void TestMainWindow::pdfPagesAreImages()
{
    if (!pk::render::canReadPdf())
        QSKIP("built without Qt PDF");
    QTemporaryDir dir;
    const QString pdf = dir.filePath(QStringLiteral("cards.pdf"));
    QVERIFY(QFile::copy(QFINDTESTDATA("data/vector/cards.pdf"), pdf));
    const QString jobPath = dir.filePath(QStringLiteral("cards.pkjob"));
    {
        pk::app::MainWindow window;
        window.resize(1100, 750);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.openImage(pdf));
        QCOMPARE(window.imageList()->count(), 2);
        QTRY_VERIFY(!window.imageList()->isLoading());
        QCOMPARE(window.imageList()->paths(),
                 (QStringList{pk::render::pageSource(pdf, 1), pk::render::pageSource(pdf, 2)}));
        QVERIFY(window.windowTitle().startsWith(QStringLiteral("cards.pdf, page 1")));
        const auto *list = child<QListWidget>(window, "imageList");
        QVERIFY2(list->item(1)->text().startsWith(QStringLiteral("cards.pdf, page 2\n")),
                 qPrintable(list->item(1)->text()));
        if (pk::render::canWritePageBoxes()) {
            const QRectF crop = window.imageList()->entry(0)->adjust.crop;
            QVERIFY(qAbs(crop.left() - 8.5 / 257.95) < 1e-3);
            QVERIFY(qAbs(crop.width() - 240.95 / 257.95) < 1e-3);
        }

        // Business cards: ten of each page, no warnings about resolution.
        const std::vector<pk::core::LayoutPreset> presets = pk::batch::builtInPresets();
        const auto cards = std::find_if(presets.begin(), presets.end(), [](const auto &preset) {
            return preset.name.contains(QStringLiteral("85×55"));
        });
        QVERIFY(cards != presets.end());
        window.applyPreset(*cards);
        QCOMPARE(window.layout().sheetCount(), 2);
        QVERIFY2(summaryText(window).contains(QStringLiteral("2 photos, 10 copies each, on 2 "
                                                             "sheets")),
                 qPrintable(summaryText(window)));
        QVERIFY(!summaryText(window).contains(QStringLiteral("dpi")));
        saveScreenshot(window, QStringLiteral("mainwindow-pdf-cards.png"));

        // The user's own crop stays, in the job too.
        window.imageList()->setAdjust(1, {1, QRectF(0.1, 0.1, 0.5, 0.5)});
        QString error;
        QVERIFY2(window.saveJob(jobPath, &error), qPrintable(error));
    }

    const std::optional<pk::batch::Job> job = pk::batch::readJobFile(jobPath);
    QVERIFY(job);
    QCOMPARE(job->images[1].path, pk::render::pageSource(pdf, 2));
    pk::app::MainWindow window;
    QVERIFY(window.openJob(jobPath));
    QCOMPARE(window.imageList()->count(), 2);
    QTRY_VERIFY(!window.imageList()->isLoading());
    QCOMPARE(window.imageList()->entry(0)->adjust, job->images[0].adjust);
    QCOMPARE(window.imageList()->entry(1)->adjust,
             (pk::core::ImageAdjust{1, QRectF(0.1, 0.1, 0.5, 0.5)}));
}

// Every change of the images, their edits and the settings is a step of the history, and
// a control changed several times in a row is one step.
void TestMainWindow::mirrorsTheImage()
{
    OpenWindow w;
    QVERIFY(w.open());
    auto *across = child<QAction>(w.window, "mirrorHorizontallyAction");
    auto *down = child<QAction>(w.window, "mirrorVerticallyAction");
    const auto shown = [&w] {
        return w.window.layout().sheets.front().placements.front().mirror;
    };
    across->trigger();
    QCOMPARE(w.window.adjust().mirror, (pk::core::Mirror{true, false}));
    QCOMPARE(shown(), (pk::core::Mirror{true, false}));
    QCOMPARE(w.window.undoStack()->undoText(), QStringLiteral("Mirror Horizontally"));
    down->trigger();
    QCOMPARE(shown(), (pk::core::Mirror{true, true}));
    QCOMPARE(w.window.undoStack()->undoText(), QStringLiteral("Mirror Vertically"));
    w.window.undo();
    w.window.undo();
    QVERIFY(shown().isNone());
    w.window.redo();
    QCOMPARE(shown(), (pk::core::Mirror{true, false}));
    saveScreenshot(w.window, QStringLiteral("mainwindow-mirrored.png"));

    // Every mode places the mirrored picture.
    auto *modes = child<QTabWidget>(w.window, "modes");
    for (int i = 0; i < modes->count(); ++i) {
        modes->setCurrentIndex(i);
        QTRY_VERIFY(!w.window.layout().sheets.empty());
        QVERIFY(!w.window.layout().sheets.front().placements.empty());
        QCOMPARE(shown(), (pk::core::Mirror{true, false}));
    }
}

void TestMainWindow::undoesAndRedoes()
{
    OpenWindow w;
    QVERIFY(w.open());
    QUndoStack *history = w.window.undoStack();
    QCOMPARE(history->count(), 1);
    QCOMPARE(history->undoText(), QStringLiteral("Open Images"));
    auto *undo = child<QAction>(w.window, "undoAction");
    auto *redo = child<QAction>(w.window, "redoAction");
    QCOMPARE(undo->text(), QStringLiteral("&Undo Open Images"));
    QVERIFY(!redo->isEnabled());
    QCOMPARE(redo->text(), QStringLiteral("&Redo"));

    auto *margin = child<pk::app::LengthSpinBox>(w.window, "margin");
    const double margin0 = margin->points();
    margin->setPoints(pk::core::mmToPt(15.0));
    margin->setPoints(pk::core::mmToPt(20.0));
    QTRY_COMPARE(history->count(), 2);
    QCOMPARE(history->undoText(), QStringLiteral("Margin"));
    w.window.rotate(1);
    QCOMPARE(history->count(), 3);
    QCOMPARE(undo->text(), QStringLiteral("&Undo Rotate Right"));

    w.window.undo();
    QCOMPARE(w.window.adjust().quarterTurns, 0);
    QCOMPARE(redo->text(), QStringLiteral("&Redo Rotate Right"));
    w.window.undo();
    QCOMPARE(margin->points(), margin0);
    QCOMPARE(w.window.currentPreset().margins.left(), margin0);
    w.window.redo();
    QCOMPARE(margin->points(), pk::core::mmToPt(20.0));
    w.window.redo();
    QCOMPARE(w.window.adjust().quarterTurns, 1);
    QVERIFY(!redo->isEnabled());

    // A control back where it was is no step at all.
    margin->setPoints(pk::core::mmToPt(30.0));
    QTRY_COMPARE(history->count(), 4);
    margin->setPoints(pk::core::mmToPt(20.0));
    QTRY_COMPARE(history->count(), 3);
    QCOMPARE(history->undoText(), QStringLiteral("Rotate Right"));

    // Choosing a cell size sets the width and the height too: one step, named after the
    // choice. The mode's tab is a step of its own.
    auto *modes = child<QTabWidget>(w.window, "modes");
    modes->setCurrentWidget(child<QWidget>(w.window, "gridPanel"));
    QTRY_COMPARE(history->undoText(), QStringLiteral("Mode"));
    auto *cells = child<QComboBox>(w.window, "gridCells");
    const QString cells0 = cells->currentData().toString();
    const double cellWidth0 = child<pk::app::LengthSpinBox>(w.window, "gridCellWidth")->points();
    QVERIFY(cells0 != QStringLiteral("85x55mm"));
    cells->setCurrentIndex(cells->findData(QStringLiteral("85x55mm")));
    QTRY_COMPARE(history->count(), 5);
    QCOMPARE(history->undoText(), QStringLiteral("Cells"));
    w.window.undo();
    QCOMPARE(cells->currentData().toString(), cells0);
    QCOMPARE(child<pk::app::LengthSpinBox>(w.window, "gridCellWidth")->points(), cellWidth0);
    w.window.undo();
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("poster"));

    // A new change drops what could have been redone.
    QVERIFY(redo->isEnabled());
    w.window.rotate(-1);
    QVERIFY(!redo->isEnabled());
    QCOMPARE(history->undoText(), QStringLiteral("Rotate Left"));

    // Fitted to sheets, the poster's width follows them: the step is named after them.
    child<QComboBox>(w.window, "sizeMode")->setCurrentIndex(2);
    QTRY_COMPARE(history->undoText(), QStringLiteral("Size"));
    auto *across = child<QSpinBox>(w.window, "sheetsAcross");
    const int across0 = across->value();
    const QString summary0 = summaryText(w.window);
    across->setValue(across0 + 1);
    QTRY_COMPARE(history->undoText(), QStringLiteral("Sheets across"));
    w.window.undo();
    QCOMPARE(across->value(), across0);
    QCOMPARE(summaryText(w.window), summary0);
    QCOMPARE(history->undoText(), QStringLiteral("Size"));
}

// Images added, removed and moved come back as they were, without being read again.
void TestMainWindow::undoesImagesOfTheList()
{
    OpenWindow w;
    QVERIFY(w.open());
    QUndoStack *history = w.window.undoStack();
    QVERIFY(addPhotos(w.window, w.dir, 2));
    QCOMPARE(history->undoText(), QStringLiteral("Add Images"));
    pk::app::ImageList *list = w.window.imageList();
    const QStringList three = list->paths();
    QCOMPARE(three.size(), 3);
    list->setCurrentIndex(2);
    w.window.rotate(1);

    list->setCurrentIndex(1);
    list->removeSelected();
    QCOMPARE(history->undoText(), QStringLiteral("Remove Image"));
    QCOMPARE(list->count(), 2);
    list->moveImage(1, 0);
    QCOMPARE(history->undoText(), QStringLiteral("Move Image"));
    QCOMPARE(history->count(), 5);

    w.window.undo();
    w.window.undo();
    QCOMPARE(list->paths(), three);
    QVERIFY(!list->isLoading());
    QVERIFY(list->entry(1)->isReady());
    QCOMPARE(list->entry(2)->adjust.quarterTurns, 1);
    QCOMPARE(list->currentIndex(), 1); // the image removed is current again
    QVERIFY(summaryText(w.window).contains(QStringLiteral("800 × 1200 px")));

    w.window.undo(); // the turn
    w.window.undo(); // the images added
    QCOMPARE(list->count(), 1);
    QVERIFY(summaryText(w.window).contains(QStringLiteral("Image 1600 × 1200 px")));
    w.window.redo();
    QCOMPARE(list->paths(), three);
    QVERIFY(!list->isLoading());
    w.window.undo();
    w.window.undo(); // the first image opened
    QCOMPARE(list->count(), 0);
    QVERIFY(w.window.layout().sheets.empty());
    QVERIFY(!child<QAction>(w.window, "undoAction")->isEnabled());
}

// Opening a job is one step, for its images and its settings; so is a preset.
void TestMainWindow::undoesJobsAndPresets()
{
    QTemporaryDir dir;
    const QString photo = writeSamplePhoto(dir);
    const QString jobPath = dir.filePath(QStringLiteral("contact.pkjob"));
    {
        pk::app::MainWindow window;
        window.addImages({photo, photo});
        QTRY_VERIFY(!window.imageList()->isLoading());
        pk::core::LayoutPreset contact = pk::batch::builtInPresets()[2];
        contact.contact.title = QStringLiteral("Holiday");
        window.applyPreset(contact);
        QVERIFY(window.saveJob(jobPath));
    }

    OpenWindow w;
    QVERIFY(w.open());
    QUndoStack *history = w.window.undoStack();
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("poster"));
    QVERIFY(w.window.openJob(jobPath));
    QCOMPARE(history->count(), 2);
    QCOMPARE(history->undoText(), QStringLiteral("Open Job"));
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("contact"));
    QCOMPARE(child<QLineEdit>(w.window, "contactTitle")->text(), QStringLiteral("Holiday"));
    QTRY_VERIFY(!w.window.imageList()->isLoading());

    w.window.undo();
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("poster"));
    QCOMPARE(child<QLineEdit>(w.window, "contactTitle")->text(), QString());
    QCOMPARE(w.window.imageList()->count(), 1);
    w.window.redo();
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("contact"));
    QCOMPARE(w.window.imageList()->count(), 2);
    QCOMPARE(child<QLineEdit>(w.window, "contactTitle")->text(), QStringLiteral("Holiday"));

    // The title belongs to the job: typing it is a step, but it is not kept between runs.
    child<QLineEdit>(w.window, "contactTitle")->setText(QStringLiteral("Trip"));
    QTRY_COMPARE(history->undoText(), QStringLiteral("Title"));
    QVERIFY(!w.window.jobSettings().value(QStringLiteral("contact/title")).isNull());
    w.window.close(); // saves the settings
    QVERIFY(QSettings().contains(QStringLiteral("contact/columns")));
    QVERIFY(!QSettings().contains(QStringLiteral("contact/title")));

    const std::vector<pk::core::LayoutPreset> presets = pk::batch::builtInPresets();
    w.window.applyPreset(presets[0]);
    QCOMPARE(history->undoText(), QStringLiteral("Preset “%1”").arg(presets[0].name));
    QCOMPARE(w.window.currentPanel()->key(), pk::core::modeKey(presets[0].mode));
    w.window.undo();
    QCOMPARE(w.window.currentPanel()->key(), QStringLiteral("contact"));
    QCOMPARE(child<QLineEdit>(w.window, "contactTitle")->text(), QStringLiteral("Trip"));
}

// Ctrl+Z in a spin box undoes a step of the window; a text field takes back its own
// typing first.
void TestMainWindow::undoKeysInTheControls()
{
    OpenWindow w;
    QVERIFY(w.open());
    w.window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w.window));
    QUndoStack *history = w.window.undoStack();
    auto *margin = child<pk::app::LengthSpinBox>(w.window, "margin");
    const double margin0 = margin->points();
    margin->setFocus();
    margin->setPoints(pk::core::mmToPt(25.0));
    QTRY_COMPARE(history->count(), 2);
    QTest::keyClick(margin, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(margin->points(), margin0);
    QTest::keyClick(margin, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(margin->points(), pk::core::mmToPt(25.0));

    child<QTabWidget>(w.window, "modes")->setCurrentWidget(child<QWidget>(w.window, "contactPanel"));
    QTRY_COMPARE(history->undoText(), QStringLiteral("Mode"));
    auto *title = child<QLineEdit>(w.window, "contactTitle");
    title->setFocus();
    title->setText(QStringLiteral("Trip")); // no typing to take back
    QTRY_COMPARE(history->undoText(), QStringLiteral("Title"));
    QTest::keyClick(title, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(title->text(), QString());
    QCOMPARE(history->redoText(), QStringLiteral("Title"));

    QTest::keyClicks(title, QStringLiteral("x"));
    QTRY_COMPARE(history->undoText(), QStringLiteral("Title"));
    QVERIFY(!history->canRedo());
    QTest::keyClick(title, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(title->text(), QString());
    // The field took it back; the step of the history went with it.
    QTRY_COMPARE(history->undoText(), QStringLiteral("Mode"));
    QVERIFY(!history->canRedo());
}

QTEST_MAIN(TestMainWindow)
// Every size of the icon is built in and drawn at that size, and the id names the
// desktop file and the icon in packaging/linux.
void TestMainWindow::applicationIcon()
{
    const QIcon icon = pk::app::applicationIcon();
    const QList<QSize> sizes = icon.availableSizes();
    for (const int size : {16, 24, 32, 48, 64, 128, 256, 512}) {
        const QImage image(QStringLiteral(":/prokrustes/icons/prokrustes-%1.png").arg(size));
        QCOMPARE(image.size(), QSize(size, size));
        QVERIFY(image.hasAlphaChannel());
        QVERIFY(sizes.contains(QSize(size, size)));
    }
    QCOMPARE(pk::app::applicationId(), QStringLiteral("cz.miloslavbrada.Prokrustes"));
}

// The About box shows the logo, the application icon, in place of the information icon.
void TestMainWindow::aboutBoxShowsTheLogo()
{
    pk::app::MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    child<QAction>(window, "aboutAction")->trigger();
    auto *box = child<QMessageBox>(window, "aboutBox");
    QVERIFY(box);
    QVERIFY(QTest::qWaitForWindowExposed(box));
    QVERIFY(box->text().contains(QStringLiteral("Prokrustes " PROKRUSTES_VERSION)));

    const QPixmap logo = box->iconPixmap();
    QCOMPARE(logo.deviceIndependentSize(), QSizeF(128, 128));
    const QImage icon(QStringLiteral(":/prokrustes/icons/prokrustes-%1.png")
                          .arg(qRound(128 * logo.devicePixelRatio())));
    QCOMPARE(logo.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied),
             icon.convertToFormat(QImage::Format_ARGB32_Premultiplied));

    saveScreenshot(*box, QStringLiteral("about.png"));
    box->close();
}

// The image list keeps from the edges of the window what the settings keep on the other side,
// and the controls under the preview keep it from the bottom.
void TestMainWindow::imageListHasMargins()
{
    pk::app::MainWindow window;
    window.resize(1100, 750);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QWidget *central = window.centralWidget();
    const auto place = [&window, central](const char *name) {
        auto *widget = child<QWidget>(window, name);
        return widget ? QRect(widget->mapTo(central, QPoint(0, 0)), widget->size()) : QRect();
    };
    const QRect modes = place("modes");
    const int margin = modes.left();
    QVERIFY(margin > 0);
    QCOMPARE(place("imageCount").top(), modes.top());
    QCOMPARE(central->width() - 1 - place("imageList").right(), margin);
    QCOMPARE(central->width() - 1 - place("removeImages").right(), margin);
    QCOMPARE(central->height() - 1 - place("removeImages").bottom(), margin);
    for (const char *name : {"sheet", "sheetRange"})
        QVERIFY2(central->height() - 1 - place(name).bottom() >= margin, name);
}

// Every command of the menus and the toolbar shows an icon; the choices of a list (units,
// presets) and the submenu of units do not need one.
void TestMainWindow::tabsAreAsHighAsTheirSettings_data()
{
    // The settings scroll in a low window, and have room to spare in a high one.
    QTest::addColumn<int>("windowHeight");
    QTest::newRow("low") << 750;
    QTest::newRow("high") << 2400;
}

// A short tab leaves no gap above the paper settings, whatever the others need.
void TestMainWindow::tabsAreAsHighAsTheirSettings()
{
    QFETCH(int, windowHeight);
    pk::app::MainWindow window;
    window.resize(1100, windowHeight);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *modes = child<QTabWidget>(window, "modes");
    QVERIFY(modes);
    const int width = modes->width();
    QList<int> heights;
    for (const int index : {1, 2, 4, 0, 3, 1}) {
        modes->setCurrentIndex(index);
        QWidget *panel = modes->currentWidget();
        // Give or take what the style adds around a tab's page.
        QTRY_VERIFY(std::abs(panel->height() - panel->sizeHint().height()) <= 10);
        QCOMPARE(modes->width(), width);
        heights << modes->height();
    }
    saveScreenshot(window, QStringLiteral("mainwindow-photo-tab.png"));
    QVERIFY(heights[0] < heights[1]); // Photo is shorter than Grid,
    QCOMPARE(heights.constLast(), heights.constFirst()); // and is again after the others

    // A tab grows with the settings it shows, and shrinks again.
    auto *size = child<QComboBox>(window, "photoSize");
    QVERIFY(size);
    size->setCurrentIndex(size->findData(QStringLiteral("custom")));
    QTRY_VERIFY(modes->height() > heights.constFirst());
    size->setCurrentIndex(0);
    QTRY_COMPARE(modes->height(), heights.constFirst());
}

void TestMainWindow::everyActionHasAnIcon()
{
    pk::app::MainWindow window;
    QMenu *presets = window.presetMenu();
    QStringList missing;
    int checked = 0;
    const auto check = [&](QAction *action) {
        ++checked;
        if (action->icon().isNull())
            missing << action->text();
    };
    for (QAction *menuAction : window.menuBar()->actions()) {
        QMenu *menu = menuAction->menu();
        QVERIFY(menu);
        emit menu->aboutToShow(); // the preset menu fills itself then
        for (QAction *action : menu->actions()) {
            if (action->isSeparator() || action->actionGroup())
                continue;
            if (menu == presets) {
                // the presets themselves and the note about unreadable files are a list
                if (!action->menu() && action->objectName().isEmpty()
                    && !action->text().startsWith(QStringLiteral("&Save")))
                    continue;
            } else if (action->menu() && action->menu()->actions().first()->actionGroup()) {
                continue; // Units
            }
            check(action);
        }
    }
    const QList<QToolBar *> toolBars = window.findChildren<QToolBar *>();
    QVERIFY(!toolBars.isEmpty());
    for (QToolBar *toolBar : toolBars) {
        for (QAction *action : toolBar->actions()) {
            if (!action->isSeparator())
                check(action);
        }
    }
    QVERIFY(checked >= 25);
    QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));
}

#include "tst_mainwindow.moc"
