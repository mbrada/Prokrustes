// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/mainwindow.h"

#include "app/actionicon.h"
#include "app/application.h"
#include "app/batchdialog.h"
#include "app/bookletpanel.h"
#include "app/contactpanel.h"
#include "app/editimagedialog.h"
#include "app/fieldspanel.h"
#include "app/gridpanel.h"
#include "app/imagefiledialog.h"
#include "app/imagelist.h"
#include "app/jobcommand.h"
#include "app/lengthspinbox.h"
#include "app/pagepreview.h"
#include "app/photopanel.h"
#include "app/posterpanel.h"
#include "app/printing.h"
#include "app/recentfiles.h"
#include "app/textpanel.h"
#include "core/ink.h"
#include "core/labels.h"
#include "core/paper.h"
#include "core/printing.h"
#include "core/resolution.h"
#include "core/sheetrange.h"
#include "core/units.h"
#include "render/colour.h"
#include "render/imageio.h"
#include "render/ink.h"
#include "render/printimages.h"
#include "render/sheet_renderer.h"
#include "render/tones.h"

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFuture>
#include <QMimeData>
#include <QtConcurrent/QtConcurrentRun>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPrinter>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QTranslator>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pk::app {
namespace {

constexpr double kDefaultMarginMm = 10.0;
constexpr double kDefaultCustomWidthMm = 300.0;
constexpr double kDefaultCustomHeightMm = 400.0;
constexpr int kStatusTimeoutMs = 5000;
// The current image is shown this large for posters and single photos.
constexpr int kPreviewSide = 2048;
// The pictures a data file names are shown this large.
constexpr int kDataPreviewSide = 512;

const QString kCustomPaper = QStringLiteral("custom");
// The data of the Custom entry of the resolutions; the others hold their dpi.
constexpr int kCustomDpi = 0;
// The colour choice that asks for a profile file.
const QString kProfileFile = QStringLiteral("*file");

// What the copies of preview pictures, toned or soft-proofed, may take, in KiB for each
// kind: a few large previews of the current image, or a few hundred thumbnails.
constexpr qsizetype kPreviewCopiesKiB = 128 * 1024;
// The cost of a picture in the caches of preview copies: its size in KiB, at least 1.
qsizetype costInKiB(const QImage &image)
{
    return image.sizeInBytes() / 1024 + 1;
}

// Steps the undo history keeps.
constexpr int kUndoLimit = 100;

// Whether a text field takes Ctrl+Z (or the redo keys) back for its own typing. Spin boxes
// never do: their text has no history worth keeping, so the window's history takes it.
bool undoesItself(const QWidget *widget, bool undo)
{
    const auto *edit = qobject_cast<const QLineEdit *>(widget);
    if (!edit || edit->isReadOnly() || qobject_cast<const QAbstractSpinBox *>(edit->parentWidget()))
        return false;
    return undo ? edit->isUndoAvailable() : edit->isRedoAvailable();
}

// A name as the text of a menu entry, where a single & would mark a shortcut.
QString menuText(QString text)
{
    return text.replace(u'&', QStringLiteral("&&"));
}

QString defaultImageDirectory()
{
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return QFileInfo(pictures).isDir() ? pictures : QDir::homePath();
}


} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Prokrustes"));
    m_proofs.setMaxCost(kPreviewCopiesKiB);
    m_toned.setMaxCost(kPreviewCopiesKiB);
    m_dataPreviews.setMaxCost(kPreviewCopiesKiB);

    // Settings, the sheet as it prints, and the images to print.
    m_images = new ImageList;
    m_images->setObjectName(QStringLiteral("images"));
    m_splitter = new QSplitter;
    m_splitter->setObjectName(QStringLiteral("splitter"));
    // The settings scroll when the window is too short for all of them.
    QWidget *settings = createSettingsPanel();
    auto *settingsScroll = new QScrollArea;
    settingsScroll->setObjectName(QStringLiteral("settingsScroll"));
    settingsScroll->setWidget(settings);
    settingsScroll->setWidgetResizable(true);
    settingsScroll->setFrameShape(QFrame::NoFrame);
    settingsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    settingsScroll->setMinimumWidth(settings->sizeHint().width()
                                    + settingsScroll->verticalScrollBar()->sizeHint().width());
    m_splitter->addWidget(settingsScroll);
    m_splitter->addWidget(createPreviewPane());
    m_splitter->addWidget(m_images);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setCollapsible(1, false);
    // The list is wide enough for "1600 × 1200 px, 293 dpi" beside a thumbnail.
    m_splitter->setSizes({350, 510, 240});
    setCentralWidget(m_splitter);
    setAcceptDrops(true);

    connect(m_images, &ImageList::changed, this, &MainWindow::updateLayout);
    connect(m_images, &ImageList::currentChanged, this, &MainWindow::currentImageChanged);
    connect(m_images, &ImageList::addRequested, this, &MainWindow::addImagesDialog);
    connect(m_images, &ImageList::edited, this, &MainWindow::recordImageEdit);
    connect(m_images, &ImageList::filesDropped, this,
            [](const QStringList &paths) { rememberFiles(RecentKind::Images, paths); });

    m_settingsTimer = new QTimer(this);
    m_settingsTimer->setSingleShot(true);
    m_settingsTimer->setInterval(0);
    connect(m_settingsTimer, &QTimer::timeout, this, &MainWindow::recordSettings);

    createActions();
    restoreSettings();
    updateLayout();
    // The history starts here: what the last run left is no step to undo.
    m_recordedSettings = jobSettings();
    m_recording = true;
    qApp->installEventFilter(this);
}

MainWindow::~MainWindow()
{
    // The history and the filter would call on this window while its children go.
    qApp->removeEventFilter(this);
    m_undoStack->disconnect(this);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSettings();
    QMainWindow::closeEvent(event);
}

void MainWindow::saveSettings() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/panes"), m_splitter->saveState());
    settings.setValue(QStringLiteral("mode"), currentPanel()->key());
    settings.setValue(QStringLiteral("unit"), unitSuffix(m_unit).trimmed());
    if (!m_imageDirectory.isEmpty())
        settings.setValue(QStringLiteral("imageDirectory"), m_imageDirectory);
    const QVariantMap values = settingsValues(false);
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        settings.setValue(it.key(), it.value());
}

QVariantMap MainWindow::settingsValues(bool job) const
{
    const core::ColourSettings colour = colourSettings();
    QVariantMap values{
        {QStringLiteral("mode"), currentPanel()->key()},
        {QStringLiteral("paper/format"), m_paper->currentData()},
        {QStringLiteral("paper/width"), m_paperWidth->points()},
        {QStringLiteral("paper/height"), m_paperHeight->points()},
        {QStringLiteral("paper/orientation"), m_orientation->currentData()},
        {QStringLiteral("paper/margin"), m_margin->points()},
        {QStringLiteral("paper/dpi"), printDpi()},
        {QStringLiteral("paper/minimumDpi"), m_minimumDpi->value()},
        {QStringLiteral("colour/cmyk"), colour.cmyk},
        {QStringLiteral("colour/profile"), colour.profile},
        {QStringLiteral("colour/intent"), core::intentKey(colour.intent)},
        {QStringLiteral("colour/blackPointCompensation"), colour.blackPointCompensation},
        {QStringLiteral("colour/inkLimit"), colour.inkLimit},
        {QStringLiteral("colour/reduceInk"), colour.reduceInk},
        {QStringLiteral("marks/bleed"), m_bleed->points()},
        {QStringLiteral("marks/cropMarks"), m_cropMarks->isChecked()},
        {QStringLiteral("marks/registrationMarks"), m_registrationMarks->isChecked()},
        {QStringLiteral("marks/cutLines"), m_cutLines->isChecked()},
    };
    const QVariantMap text = m_text->settings();
    for (auto it = text.cbegin(); it != text.cend(); ++it)
        values.insert(QStringLiteral("text/") + it.key(), it.value());
    const QVariantMap fields = job ? m_fields->jobSettings() : m_fields->settings();
    for (auto it = fields.cbegin(); it != fields.cend(); ++it)
        values.insert(QStringLiteral("data/") + it.key(), it.value());
    for (const ModePanel *panel : m_panels) {
        const QVariantMap own = job ? panel->jobSettings() : panel->settings();
        for (auto it = own.cbegin(); it != own.cend(); ++it)
            values.insert(panel->key() + u'/' + it.key(), it.value());
    }
    return values;
}

QVariantMap MainWindow::jobSettings() const
{
    return settingsValues(true);
}

void MainWindow::restoreSettings()
{
    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    m_splitter->restoreState(settings.value(QStringLiteral("window/panes")).toByteArray());
    m_imageDirectory = settings.value(QStringLiteral("imageDirectory")).toString();

    const QString unit = settings.value(QStringLiteral("unit")).toString();
    for (core::LengthUnit candidate :
         {core::LengthUnit::Millimeter, core::LengthUnit::Centimeter, core::LengthUnit::Inch}) {
        if (unit == unitSuffix(candidate).trimmed())
            setUnit(candidate);
    }

    QVariantMap values;
    for (const QString &key : settings.allKeys())
        values.insert(key, settings.value(key));
    setJobSettings(values);
}

void MainWindow::setJobSettings(const QVariantMap &settings)
{
    const auto has = [&settings](const char *key) {
        return settings.contains(QLatin1StringView(key));
    };
    const auto value = [&settings](const char *key, const QVariant &otherwise = {}) {
        return settings.value(QLatin1StringView(key), otherwise);
    };
    restoreComboData(m_paper, value("paper/format"));
    if (has("paper/width"))
        m_paperWidth->setPoints(value("paper/width").toDouble());
    if (has("paper/height"))
        m_paperHeight->setPoints(value("paper/height").toDouble());
    restoreComboData(m_orientation, value("paper/orientation"));
    if (has("paper/margin"))
        m_margin->setPoints(value("paper/margin").toDouble());
    if (has("paper/dpi"))
        setPrintDpi(value("paper/dpi").toInt());
    if (has("paper/minimumDpi"))
        m_minimumDpi->setValue(value("paper/minimumDpi").toInt());

    core::ColourSettings colour;
    colour.cmyk = value("colour/cmyk", false).toBool();
    colour.profile = value("colour/profile").toString();
    colour.intent =
        core::intentFromKey(value("colour/intent").toString()).value_or(colour.intent);
    colour.blackPointCompensation = value("colour/blackPointCompensation", true).toBool();
    // 0, or a limit out of range, for the profile's own.
    const int inkLimit = value("colour/inkLimit", 0).toInt();
    if (inkLimit >= core::kMinInkLimit && inkLimit <= core::kMaxInkLimit)
        colour.inkLimit = inkLimit;
    colour.reduceInk = value("colour/reduceInk", false).toBool();
    setColourSettings(colour);

    if (has("marks/bleed"))
        m_bleed->setPoints(value("marks/bleed").toDouble());
    if (has("marks/cropMarks"))
        m_cropMarks->setChecked(value("marks/cropMarks").toBool());
    if (has("marks/registrationMarks"))
        m_registrationMarks->setChecked(value("marks/registrationMarks").toBool());
    if (has("marks/cutLines"))
        m_cutLines->setChecked(value("marks/cutLines").toBool());

    const auto group = [&settings](const QString &prefix) {
        QVariantMap own;
        for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
            if (it.key().startsWith(prefix))
                own.insert(it.key().mid(prefix.size()), it.value());
        }
        return own;
    };
    m_text->setSettings(group(QStringLiteral("text/")));
    m_fields->setJobSettings(group(QStringLiteral("data/")));
    for (ModePanel *panel : m_panels)
        panel->setJobSettings(group(panel->key() + u'/'));
    const QString mode = value("mode").toString();
    for (int i = 0; i < m_panels.size(); ++i) {
        if (m_panels[i]->key() == mode)
            m_modes->setCurrentIndex(i);
    }
}

void MainWindow::createActions()
{
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    QToolBar *toolBar = addToolBar(tr("Main"));
    toolBar->setObjectName(QStringLiteral("mainToolBar"));
    toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    QAction *open =
        fileMenu->addAction(actionIcon(QStringLiteral("open-images")), tr("&Open Images…"));
    open->setShortcut(QKeySequence::Open);
    open->setToolTip(tr("Open images in place of those in the list"));
    connect(open, &QAction::triggered, this, &MainWindow::openImageDialog);
    QAction *add =
        fileMenu->addAction(actionIcon(QStringLiteral("add-images")), tr("&Add Images…"));
    add->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    connect(add, &QAction::triggered, this, &MainWindow::addImagesDialog);
    m_recentMenu =
        fileMenu->addMenu(actionIcon(QStringLiteral("open-recent")), tr("Open &Recent"));
    m_recentMenu->setObjectName(QStringLiteral("recentMenu"));
    m_recentMenu->setToolTipsVisible(true);
    // With the File menu, which shows whether there is anything to open.
    connect(fileMenu, &QMenu::aboutToShow, this, &MainWindow::updateRecentMenu);
    updateRecentMenu();
    fileMenu->addSeparator();
    QAction *openJob =
        fileMenu->addAction(actionIcon(QStringLiteral("open-job")), tr("Open &Job…"));
    openJob->setObjectName(QStringLiteral("openJobAction"));
    connect(openJob, &QAction::triggered, this, &MainWindow::openJobDialog);
    m_saveJobAction =
        fileMenu->addAction(actionIcon(QStringLiteral("save-job")), tr("Sa&ve Job…"));
    m_saveJobAction->setObjectName(QStringLiteral("saveJobAction"));
    m_saveJobAction->setToolTip(tr("Keep the images, their crops and the settings in a file"));
    connect(m_saveJobAction, &QAction::triggered, this, &MainWindow::saveJobDialog);
    fileMenu->addSeparator();

    m_exportAction =
        fileMenu->addAction(actionIcon(QStringLiteral("export-pdf")), tr("&Export PDF…"));
    m_exportAction->setObjectName(QStringLiteral("exportAction"));
    m_exportAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    connect(m_exportAction, &QAction::triggered, this, &MainWindow::exportPdf);

    m_printAction =
        fileMenu->addAction(actionIcon(QStringLiteral("print")), tr("&Print…"));
    m_printAction->setShortcut(QKeySequence::Print);
    connect(m_printAction, &QAction::triggered, this, &MainWindow::print);
    QAction *calibration = fileMenu->addAction(actionIcon(QStringLiteral("calibration")),
                                                tr("Print &Calibration Page…"));
    calibration->setObjectName(QStringLiteral("calibrationAction"));
    calibration->setStatusTip(tr("Print a 100 mm square to check that the printer prints at "
                                 "actual size."));
    connect(calibration, &QAction::triggered, this, &MainWindow::printCalibrationPage);
    m_batchAction = fileMenu->addAction(actionIcon(QStringLiteral("batch")), tr("&Batch…"));
    m_batchAction->setObjectName(QStringLiteral("batchAction"));
    m_batchAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    m_batchAction->setToolTip(tr("Apply one preset to every image of the list"));
    connect(m_batchAction, &QAction::triggered, this, &MainWindow::openBatchDialog);

    fileMenu->addSeparator();
    QAction *quit =
        fileMenu->addAction(actionIcon(QStringLiteral("quit")), tr("&Quit"));
    quit->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    connect(quit, &QAction::triggered, this, &QWidget::close);

    m_undoStack = new QUndoStack(this);
    m_undoStack->setUndoLimit(kUndoLimit);
    QMenu *editMenu = menuBar()->addMenu(tr("&Edit"));
    m_undoAction = editMenu->addAction(actionIcon(QStringLiteral("undo")), tr("&Undo"));
    m_undoAction->setObjectName(QStringLiteral("undoAction"));
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setIconText(tr("Undo")); // the toolbar keeps its width
    connect(m_undoAction, &QAction::triggered, this, &MainWindow::undo);
    m_redoAction = editMenu->addAction(actionIcon(QStringLiteral("redo")), tr("&Redo"));
    m_redoAction->setObjectName(QStringLiteral("redoAction"));
    // Not Ctrl+Y, which shows the soft proof, as in other software for print.
    m_redoAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z));
    m_redoAction->setIconText(tr("Redo"));
    connect(m_redoAction, &QAction::triggered, this, &MainWindow::redo);
    connect(m_undoStack, &QUndoStack::indexChanged, this, &MainWindow::updateUndoActions);
    connect(m_undoStack, &QUndoStack::undoTextChanged, this, &MainWindow::updateUndoActions);
    connect(m_undoStack, &QUndoStack::redoTextChanged, this, &MainWindow::updateUndoActions);
    updateUndoActions();

    QMenu *imageMenu = menuBar()->addMenu(tr("&Image"));
    QAction *rotateLeft =
        imageMenu->addAction(actionIcon(QStringLiteral("rotate-left")), tr("Rotate &Left"));
    rotateLeft->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    connect(rotateLeft, &QAction::triggered, this, [this] { rotate(-1); });
    QAction *rotateRight =
        imageMenu->addAction(actionIcon(QStringLiteral("rotate-right")), tr("Rotate &Right"));
    rotateRight->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    connect(rotateRight, &QAction::triggered, this, [this] { rotate(1); });
    QAction *mirrorHorizontally = imageMenu->addAction(
        actionIcon(QStringLiteral("mirror-horizontally")), tr("Mirror &Horizontally"));
    mirrorHorizontally->setObjectName(QStringLiteral("mirrorHorizontallyAction"));
    mirrorHorizontally->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H));
    mirrorHorizontally->setToolTip(tr("Swap left and right"));
    connect(mirrorHorizontally, &QAction::triggered, this, [this] { mirror(Qt::Horizontal); });
    QAction *mirrorVertically = imageMenu->addAction(
        actionIcon(QStringLiteral("mirror-vertically")), tr("Mirror &Vertically"));
    mirrorVertically->setObjectName(QStringLiteral("mirrorVerticallyAction"));
    mirrorVertically->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    mirrorVertically->setToolTip(tr("Swap top and bottom"));
    connect(mirrorVertically, &QAction::triggered, this, [this] { mirror(Qt::Vertical); });
    QAction *edit =
        imageMenu->addAction(actionIcon(QStringLiteral("edit-image")), tr("&Edit Image…"));
    edit->setObjectName(QStringLiteral("editImageAction"));
    edit->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    edit->setToolTip(tr("Crop, straighten, mirror, and set brightness, contrast, gamma "
                        "and saturation"));
    connect(edit, &QAction::triggered, this, &MainWindow::editImage);
    imageMenu->addSeparator();
    QAction *resetAdjust = imageMenu->addAction(actionIcon(QStringLiteral("reset-adjust")),
                                                tr("Re&set Edits"));
    resetAdjust->setToolTip(tr("Back to the image as it is in the file"));
    connect(resetAdjust, &QAction::triggered, this, [this, resetAdjust] {
        recordEdit(labelText(resetAdjust->text()), ImagesPart, [this] { setAdjust({}); });
    });
    m_imageActions = {rotateLeft, rotateRight, mirrorHorizontally, mirrorVertically, edit,
                      resetAdjust};

    m_presetMenu = menuBar()->addMenu(tr("&Presets"));
    m_presetMenu->setObjectName(QStringLiteral("presetMenu"));
    connect(m_presetMenu, &QMenu::aboutToShow, this, &MainWindow::updatePresetMenu);
    updatePresetMenu();

    QMenu *viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_previousSheet);
    viewMenu->addAction(m_nextSheet);
    viewMenu->addSeparator();
    QMenu *unitsMenu = viewMenu->addMenu(tr("&Units"));
    m_unitActions = new QActionGroup(this);
    const std::pair<core::LengthUnit, QString> units[] = {
        {core::LengthUnit::Millimeter, tr("&Millimetres")},
        {core::LengthUnit::Centimeter, tr("&Centimetres")},
        {core::LengthUnit::Inch, tr("&Inches")},
    };
    for (const auto &[unit, text] : units) {
        QAction *action = unitsMenu->addAction(text);
        action->setCheckable(true);
        action->setChecked(unit == m_unit);
        action->setData(static_cast<int>(unit));
        m_unitActions->addAction(action);
        connect(action, &QAction::triggered, this, [this, unit] { setUnit(unit); });
    }
    const QList<Language> spoken = languages();
    if (spoken.size() > 1) {
        QMenu *languageMenu = viewMenu->addMenu(tr("&Language"));
        languageMenu->setObjectName(QStringLiteral("languageMenu"));
        auto *languageActions = new QActionGroup(this);
        const QString chosen = languageSetting();
        const auto addLanguage = [&](const QString &code, const QString &name) {
            QAction *action = languageMenu->addAction(name);
            action->setCheckable(true);
            action->setChecked(code == chosen);
            action->setData(code);
            languageActions->addAction(action);
            connect(action, &QAction::triggered, this, [this, code] { chooseLanguage(code); });
        };
        addLanguage(QString(), tr("&System Language"));
        languageMenu->addSeparator();
        for (const Language &language : spoken) // each named in itself
            addLanguage(language.code, language.name);
    }
    viewMenu->addSeparator();
    m_softProofAction =
        viewMenu->addAction(actionIcon(QStringLiteral("soft-proof")), tr("Soft &Proof"));
    m_softProofAction->setObjectName(QStringLiteral("softProofAction"));
    m_softProofAction->setCheckable(true);
    m_softProofAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Y));
    m_softProofAction->setStatusTip(tr("Show the pictures as the CMYK profile prints them."));
    m_gamutWarningAction =
        viewMenu->addAction(actionIcon(QStringLiteral("gamut-warning")), tr("&Gamut Warning"));
    m_gamutWarningAction->setObjectName(QStringLiteral("gamutWarningAction"));
    m_gamutWarningAction->setCheckable(true);
    m_gamutWarningAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Y));
    m_gamutWarningAction->setStatusTip(
        tr("Show colours the press cannot print in magenta, in the soft proof."));
    connect(m_softProofAction, &QAction::toggled, this, &MainWindow::colourChanged);
    connect(m_gamutWarningAction, &QAction::toggled, this, &MainWindow::colourChanged);
    colourChanged();

    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));
    QAction *aboutAction =
        helpMenu->addAction(applicationIcon(), tr("&About Prokrustes"));
    aboutAction->setObjectName(QStringLiteral("aboutAction"));
    connect(aboutAction, &QAction::triggered, this, &MainWindow::about);

    toolBar->addAction(open);
    toolBar->addAction(m_exportAction);
    toolBar->addAction(m_printAction);
    toolBar->addSeparator();
    toolBar->addAction(m_undoAction);
    toolBar->addAction(m_redoAction);
    toolBar->addSeparator();
    toolBar->addAction(rotateLeft);
    toolBar->addAction(rotateRight);
    toolBar->addAction(edit);
}

QWidget *MainWindow::createSettingsPanel()
{
    // Paper settings every mode shares.
    m_paper = new QComboBox;
    m_paper->setObjectName(QStringLiteral("paper"));
    for (const core::PaperFormat &format : core::paperFormats())
        m_paper->addItem(QString::fromUtf8(format.label), QString::fromLatin1(format.key));
    m_paper->addItem(tr("Custom size"), kCustomPaper);
    m_paper->setCurrentIndex(m_paper->findData(QStringLiteral("A4")));

    m_paperWidth = createLengthBox(QStringLiteral("paperWidth"), core::kMinPaperSide,
                                   core::kMaxPaperSide, core::mmToPt(kDefaultCustomWidthMm));
    m_paperHeight = createLengthBox(QStringLiteral("paperHeight"), core::kMinPaperSide,
                                    core::kMaxPaperSide, core::mmToPt(kDefaultCustomHeightMm));

    m_orientation = new QComboBox;
    m_orientation->setObjectName(QStringLiteral("orientation"));
    // The automatic entry changes its text with the mode: leave room for the longest,
    // "Automatic (largest poster)".
    m_orientation->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_orientation->setMinimumContentsLength(26);
    m_orientation->addItem(QString(), static_cast<int>(core::OrientationMode::Auto));
    m_orientation->addItem(tr("Portrait"), static_cast<int>(core::OrientationMode::Portrait));
    m_orientation->addItem(tr("Landscape"), static_cast<int>(core::OrientationMode::Landscape));

    m_margin = createLengthBox(QStringLiteral("margin"), 0.0, core::kMaxMargin,
                               core::mmToPt(kDefaultMarginMm));
    m_margin->setToolTip(tr("Border of each sheet kept free for crop marks and the printer."));

    m_printDpi = new QComboBox;
    m_printDpi->setObjectName(QStringLiteral("printDpi"));
    m_printDpi->addItem(tr("100 dpi (large posters)"), 100);
    m_printDpi->addItem(tr("150 dpi (posters)"), 150);
    m_printDpi->addItem(tr("200 dpi"), 200);
    m_printDpi->addItem(tr("300 dpi (photos)"), 300);
    m_printDpi->addItem(tr("360 dpi"), 360);
    m_printDpi->addItem(tr("600 dpi (fine detail)"), 600);
    m_printDpi->addItem(tr("720 dpi"), 720);
    m_printDpi->addItem(tr("Custom"), kCustomDpi);
    m_printDpi->setToolTip(tr("Resolution images are printed and exported at: a larger image "
                              "is reduced to it, a smaller one is used as it is. 300 dpi suits "
                              "photo paper; posters seen from afar need less, and inkjet "
                              "printers that work in steps of 360 dpi make use of 360 or 720. "
                              "Custom takes any value from %1 to %2 dpi.")
                               .arg(core::kMinPrintDpi)
                               .arg(core::kMaxPrintDpi));
    m_customDpi = new QSpinBox;
    m_customDpi->setObjectName(QStringLiteral("customDpi"));
    m_customDpi->setAccessibleName(tr("Custom resolution"));
    m_customDpi->setRange(core::kMinPrintDpi, core::kMaxPrintDpi);
    m_customDpi->setSingleStep(10);
    m_customDpi->setSuffix(tr(" dpi"));
    setPrintDpi(core::kDefaultPrintDpi);

    m_minimumDpi = new QSpinBox;
    m_minimumDpi->setObjectName(QStringLiteral("minimumDpi"));
    m_minimumDpi->setRange(core::kMinPrintDpi, core::kMaxPrintDpi);
    m_minimumDpi->setSingleStep(10);
    m_minimumDpi->setSuffix(tr(" dpi"));
    m_minimumDpi->setValue(core::kDefaultMinimumDpi);
    m_minimumDpi->setToolTip(tr("Images that print at a lower resolution will look soft: the "
                                "image list marks them and the summary names them. 150 dpi "
                                "suits most prints, posters seen from afar get away with "
                                "less. A lower print resolution is the limit instead."));

    auto *paperGroup = new QGroupBox(tr("Paper"));
    m_paperForm = new QFormLayout(paperGroup);
    m_paperForm->addRow(tr("Format:"), m_paper);
    m_paperForm->addRow(tr("Width:"), m_paperWidth);
    m_paperForm->addRow(tr("Height:"), m_paperHeight);
    m_paperForm->addRow(tr("Orientation:"), m_orientation);
    m_paperForm->addRow(tr("Margin:"), m_margin);
    m_paperForm->addRow(tr("Resolution:"), m_printDpi);
    m_paperForm->addRow(QString(), m_customDpi);
    m_paperForm->addRow(tr("Warn below:"), m_minimumDpi);
    updatePaperControls();
    updatePrintDpiControls();

    // Marks and bleed, also shared.
    m_bleed = createLengthBox(QStringLiteral("bleed"), 0.0, core::kMaxBleed, 0.0);
    m_bleed->setToolTip(tr("How far the picture runs past the cut, so a slightly uneven cut "
                           "leaves no white edge. Print shops usually ask for 3 mm."));
    m_cropMarks = new QCheckBox(tr("Crop marks"));
    m_cropMarks->setObjectName(QStringLiteral("cropMarks"));
    m_cropMarks->setChecked(true);
    m_registrationMarks = new QCheckBox(tr("Registration marks"));
    m_registrationMarks->setObjectName(QStringLiteral("registrationMarks"));
    m_registrationMarks->setToolTip(tr("Targets for lining up colours on a printing press. "
                                       "Posters have none: their guides do that job."));
    m_cutLines = new QCheckBox(tr("Cut lines"));
    m_cutLines->setObjectName(QStringLiteral("cutLines"));
    m_cutLines->setToolTip(tr("Thin lines along every cut, for scissors or a trimmer: they "
                              "work where the margins leave no room for crop marks."));

    auto *marksGroup = new QGroupBox(tr("Marks"));
    auto *marksForm = new QFormLayout(marksGroup);
    marksForm->addRow(tr("Bleed:"), m_bleed);
    marksForm->addRow(m_cropMarks);
    marksForm->addRow(m_registrationMarks);
    marksForm->addRow(m_cutLines);

    // Text on the pictures, also shared.
    m_text = new TextPanel;
    m_text->setObjectName(QStringLiteral("text"));
    // Variable data, which photos and grids share.
    m_fields = new FieldsPanel;
    m_fields->setObjectName(QStringLiteral("fields"));

    // The colour of PDFs; printing on a printer always sends RGB.
    m_pdfColour = new QComboBox;
    m_pdfColour->setObjectName(QStringLiteral("pdfColour"));
    m_pdfColour->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_pdfColour->setMinimumContentsLength(26);
    m_pdfColour->addItem(tr("RGB (home and office printers)"), QString());
    for (const render::OutputProfile &profile : render::builtInProfiles())
        m_pdfColour->addItem(tr("CMYK: %1").arg(profile.displayName()), profile.key);
    m_pdfColour->addItem(tr("CMYK: profile file…"), kProfileFile);
    m_pdfColour->setToolTip(
        tr("RGB suits printers at home and in offices, which convert colours themselves. "
           "CMYK writes a PDF/X-4 for a print shop: pictures converted to the colours of the "
           "press, marks in registration colour. Ask the print shop for its profile; ISO "
           "Coated v2 suits coated paper, PSO Uncoated plain paper. Printing on a printer "
           "always sends RGB."));
    m_intent = new QComboBox;
    m_intent->setObjectName(QStringLiteral("intent"));
    for (const QString &key : core::intentKeys()) {
        const core::RenderingIntent intent = *core::intentFromKey(key);
        m_intent->addItem(core::intentName(intent), static_cast<int>(intent));
    }
    m_intent->setCurrentIndex(
        m_intent->findData(static_cast<int>(core::RenderingIntent::RelativeColorimetric)));
    m_intent->setToolTip(tr("How colours the press cannot print are brought into its range. "
                            "Relative colorimetric keeps every colour it can print as it is; "
                            "perceptual shifts all colours a little to keep their "
                            "differences, which can suit very saturated photos."));
    m_blackPoint = new QCheckBox(tr("Black point compensation"));
    m_blackPoint->setObjectName(QStringLiteral("blackPoint"));
    m_blackPoint->setChecked(true);
    m_blackPoint->setToolTip(tr("Keeps detail in the shadows when the deepest black of the "
                                "press is lighter than the picture's."));
    // The profile's own limit until updateColourControls() knows the profile.
    m_inkLimit = new QSpinBox;
    m_inkLimit->setObjectName(QStringLiteral("inkLimit"));
    m_inkLimit->setRange(core::kMinInkLimit, core::kMaxInkLimit);
    m_inkLimit->setSingleStep(10);
    m_inkLimit->setSuffix(tr(" %"));
    m_reduceInk = new QCheckBox(tr("Reduce ink over the limit"));
    m_reduceInk->setObjectName(QStringLiteral("reduceInk"));
    m_reduceInk->setToolTip(tr("Brings CMYK pictures with more ink than the limit within it "
                               "through the profile, keeping their black. Pictures within the "
                               "limit keep their inks exactly."));

    auto *colourGroup = new QGroupBox(tr("PDF colour"));
    auto *colourForm = new QFormLayout(colourGroup);
    colourForm->addRow(tr("Colour:"), m_pdfColour);
    colourForm->addRow(tr("Intent:"), m_intent);
    colourForm->addRow(m_blackPoint);
    colourForm->addRow(tr("Ink limit:"), m_inkLimit);
    colourForm->addRow(m_reduceInk);
    updateColourControls();

    // One tab per layout mode.
    m_modes = new QTabWidget;
    m_modes->setObjectName(QStringLiteral("modes"));
    m_modes->setDocumentMode(true);
    m_modes->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    m_panels = {new PosterPanel, new PhotoPanel, new GridPanel, new ContactPanel,
                new BookletPanel};
    for (ModePanel *panel : m_panels) {
        panel->setObjectName(panel->key() + QStringLiteral("Panel"));
        m_modes->addTab(panel, panel->title());
        connect(panel, &ModePanel::changed, this, &MainWindow::settingsChanged);
        if (auto *grid = qobject_cast<GridPanel *>(panel))
            connect(grid, &GridPanel::labelSheetChosen, this, &MainWindow::applyLabelSheet);
    }
    fitModeHeight();
    connect(m_modes, &QTabWidget::currentChanged, this, &MainWindow::fitModeHeight);

    m_summary = new QLabel;
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::PlainText);
    m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto *panel = new QWidget;
    auto *layout = new QVBoxLayout(panel);
    layout->addWidget(m_modes);
    layout->addWidget(paperGroup);
    layout->addWidget(marksGroup);
    layout->addWidget(m_text);
    layout->addWidget(m_fields);
    layout->addWidget(colourGroup);
    layout->addWidget(m_summary);
    layout->addStretch();

    connect(m_modes, &QTabWidget::currentChanged, this, &MainWindow::settingsChanged);
    connect(m_paper, &QComboBox::currentIndexChanged, this, [this] {
        updatePaperControls();
        settingsChanged();
    });
    connect(m_orientation, &QComboBox::currentIndexChanged, this, &MainWindow::settingsChanged);
    for (LengthSpinBox *box : {m_paperWidth, m_paperHeight, m_margin, m_bleed})
        connect(box, &LengthSpinBox::pointsChanged, this, &MainWindow::settingsChanged);
    connect(m_printDpi, &QComboBox::currentIndexChanged, this, [this] {
        updatePrintDpiControls();
        settingsChanged();
    });
    connect(m_customDpi, &QSpinBox::valueChanged, this, &MainWindow::settingsChanged);
    connect(m_minimumDpi, &QSpinBox::valueChanged, this, &MainWindow::settingsChanged);
    for (QCheckBox *box : {m_cropMarks, m_registrationMarks, m_cutLines})
        connect(box, &QCheckBox::toggled, this, &MainWindow::settingsChanged);
    connect(m_text, &TextPanel::changed, this, &MainWindow::settingsChanged);
    connect(m_fields, &FieldsPanel::changed, this, &MainWindow::settingsChanged);
    connect(m_fields, &FieldsPanel::dataFileChanged, this, &MainWindow::readDataFile);
    connect(m_fields, &FieldsPanel::dataFileRequested, this, &MainWindow::chooseDataFileDialog);
    connect(m_fields, &FieldsPanel::currentFieldChanged, this,
            [this] { updateFieldBoxes(currentInput()); });
    connect(m_pdfColour, &QComboBox::currentIndexChanged, this, [this] {
        if (m_pdfColour->currentData().toString() == kProfileFile)
            return; // activated() asks for the file
        m_pdfColourIndex = m_pdfColour->currentIndex();
        noteSettingsChange();
        updateColourControls();
        // CMYK PDFs render drawings that RGB ones keep as vectors: the summary says so.
        updateLayout();
    });
    connect(m_pdfColour, &QComboBox::activated, this, [this] {
        if (m_pdfColour->currentData().toString() == kProfileFile)
            chooseProfileFileDialog();
    });
    connect(m_intent, &QComboBox::currentIndexChanged, this, [this] {
        noteSettingsChange();
        colourChanged();
    });
    connect(m_blackPoint, &QCheckBox::toggled, this, [this] {
        noteSettingsChange();
        colourChanged();
    });
    connect(m_inkLimit, &QSpinBox::valueChanged, this, &MainWindow::settingsChanged);
    connect(m_reduceInk, &QCheckBox::toggled, this, &MainWindow::settingsChanged);
    return panel;
}

// The tabs are as high as the current one needs, not as the highest of all, which would
// leave a gap under the short ones. Their width stays that of the widest.
void MainWindow::fitModeHeight()
{
    const auto setPolicy = [](QWidget *panel, QSizePolicy::Policy vertical) {
        QSizePolicy policy = panel->sizePolicy();
        policy.setVerticalPolicy(vertical);
        panel->setSizePolicy(policy);
    };
    for (ModePanel *panel : std::as_const(m_panels)) {
        if (panel != currentPanel())
            setPolicy(panel, QSizePolicy::Ignored);
    }
    setPolicy(currentPanel(), QSizePolicy::Preferred);
}

core::ColourSettings MainWindow::colourSettings() const
{
    core::ColourSettings colour;
    const QString choice = m_pdfColour->currentData().toString();
    colour.cmyk = !choice.isEmpty() && choice != kProfileFile;
    if (colour.cmyk)
        colour.profile = choice;
    colour.intent = static_cast<core::RenderingIntent>(m_intent->currentData().toInt());
    colour.blackPointCompensation = m_blackPoint->isChecked();
    // The profile's own limit is none of the user's: it follows the profile.
    colour.inkLimit = m_inkLimit->value() == m_profileInkLimit ? 0 : m_inkLimit->value();
    colour.reduceInk = m_reduceInk->isChecked();
    return colour;
}

void MainWindow::setColourSettings(const core::ColourSettings &colour)
{
    m_intent->setCurrentIndex(m_intent->findData(static_cast<int>(colour.intent)));
    m_blackPoint->setChecked(colour.blackPointCompensation);
    m_reduceInk->setChecked(colour.reduceInk);
    const QString profile =
        colour.profile.isEmpty() ? render::defaultOutputProfile().key : colour.profile;
    const auto builtIn = std::find_if(
        render::builtInProfiles().cbegin(), render::builtInProfiles().cend(),
        [&](const render::OutputProfile &candidate) {
            return profile.compare(candidate.key, Qt::CaseInsensitive) == 0;
        });
    if (!colour.cmyk) {
        m_pdfColour->setCurrentIndex(0);
    } else if (builtIn != render::builtInProfiles().cend()) {
        m_pdfColour->setCurrentIndex(m_pdfColour->findData(builtIn->key));
    } else {
        // A file that cannot be read now still shows; exporting says what is wrong with it.
        const std::optional<render::OutputProfile> file = render::readOutputProfile(profile);
        showProfileFile(profile, file ? file->displayName() : QFileInfo(profile).fileName());
    }
    // After the profile, whose own limit it shows unless it has one of its own.
    m_inkLimit->setValue(colour.inkLimit > 0 ? colour.inkLimit : m_profileInkLimit);
}

bool MainWindow::chooseProfileFile(const QString &path, QString *error)
{
    const std::optional<render::OutputProfile> profile = render::readOutputProfile(path, error);
    if (!profile)
        return false;
    showProfileFile(path, profile->displayName());
    return true;
}

// One profile file at a time: before the entry that asks for another.
void MainWindow::showProfileFile(const QString &path, const QString &name)
{
    const int ask = m_pdfColour->findData(kProfileFile);
    const int firstFile = 1 + static_cast<int>(render::builtInProfiles().size());
    if (ask > firstFile)
        m_pdfColour->removeItem(firstFile);
    m_pdfColour->insertItem(firstFile, tr("CMYK: %1").arg(name), path);
    m_pdfColour->setItemData(firstFile, QDir::toNativeSeparators(path), Qt::ToolTipRole);
    m_pdfColour->setCurrentIndex(firstFile);
}

void MainWindow::chooseProfileFileDialog()
{
    const QString current = m_pdfColour->itemData(m_pdfColourIndex).toString();
    const QString start = QFileInfo(current).isFile() ? QFileInfo(current).absolutePath()
                                                      : QDir::homePath();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("CMYK Profile"), start, tr("Colour profiles (*.icc *.icm);;All files (*)"));
    QString error;
    if (!path.isEmpty() && chooseProfileFile(path, &error))
        return;
    m_pdfColour->setCurrentIndex(m_pdfColourIndex);
    if (!path.isEmpty())
        QMessageBox::warning(this, tr("CMYK Profile"),
                             tr("%1 cannot be used: %2")
                                 .arg(QDir::toNativeSeparators(path), error));
}

void MainWindow::updateColourControls()
{
    const bool cmyk = colourSettings().cmyk;
    m_intent->setEnabled(cmyk);
    m_blackPoint->setEnabled(cmyk);
    m_inkLimit->setEnabled(cmyk);
    m_reduceInk->setEnabled(cmyk);
    // The ink limit follows the profile chosen, or the default one for RGB, while it shows
    // the profile's own.
    const std::optional<render::OutputProfile> chosen =
        cmyk ? render::findOutputProfile(m_pdfColour->currentData().toString()) : std::nullopt;
    m_outputProfile = chosen.value_or(render::OutputProfile());
    const render::OutputProfile &profile = chosen ? *chosen : render::defaultOutputProfile();
    if (m_profileInkLimit == 0 || m_inkLimit->value() == m_profileInkLimit) {
        const QSignalBlocker blocker(m_inkLimit);
        m_inkLimit->setValue(profile.inkLimit);
    }
    m_profileInkLimit = profile.inkLimit;
    m_inkLimit->setToolTip(
        tr("The most ink the press takes: cyan, magenta, yellow and black added up. CMYK "
           "pictures that go into the PDF unchanged with more are marked in the image list "
           "and named in the summary. %1 allows %2 %, the default; pictures converted to CMYK "
           "never get more than the profile allows, so for a lower limit ask the print shop "
           "for a profile made for it.")
            .arg(profile.displayName())
            .arg(profile.inkLimit));
    colourChanged();
}

void MainWindow::colourChanged()
{
    // Called while the settings are built, before the actions exist.
    if (!m_softProofAction)
        return;
    const core::ColourSettings colour = colourSettings();
    m_softProofAction->setEnabled(colour.cmyk);
    const bool proof = colour.cmyk && m_softProofAction->isChecked();
    m_gamutWarningAction->setEnabled(proof);
    m_proof = {};
    m_proofs.clear();
    if (proof) {
        QString error;
        if (const std::optional<render::ColourConverter> converter =
                render::pdfConverter(colour, &error)) {
            m_proof = *converter;
        } else {
            statusBar()->showMessage(tr("No soft proof: %1").arg(error), kStatusTimeoutMs);
        }
    }
    m_proofLabel->setText(m_proof.isValid()
                              ? tr("Soft proof: %1").arg(m_proof.settings().profile.displayName())
                              : QString());
    m_proofLabel->setVisible(m_proof.isValid());
    m_preview->setContent(m_result.layout, previewImages());
}

QWidget *MainWindow::createPreviewPane()
{
    m_preview = new PagePreview;
    m_preview->setObjectName(QStringLiteral("preview"));
    connect(m_preview, &PagePreview::fieldPressed, this,
            [this](int field) { m_fields->setCurrentField(field); });
    connect(m_preview, &PagePreview::fieldDragged, this, &MainWindow::dragField);
    connect(m_preview, &PagePreview::fieldDropped, this, &MainWindow::dropField);

    m_previousSheet =
        new QAction(actionIcon(QStringLiteral("previous-sheet")), tr("&Previous Sheet"), this);
    m_previousSheet->setShortcut(QKeySequence::MoveToPreviousPage);
    m_nextSheet = new QAction(actionIcon(QStringLiteral("next-sheet")), tr("&Next Sheet"), this);
    m_nextSheet->setShortcut(QKeySequence::MoveToNextPage);
    connect(m_previousSheet, &QAction::triggered, this,
            [this] { showSheet(m_sheet->value() - 2); });
    connect(m_nextSheet, &QAction::triggered, this, [this] { showSheet(m_sheet->value()); });

    auto *previous = new QToolButton;
    previous->setDefaultAction(m_previousSheet);
    auto *next = new QToolButton;
    next->setDefaultAction(m_nextSheet);
    m_sheet = new QSpinBox;
    m_sheet->setObjectName(QStringLiteral("sheet"));
    m_sheet->setRange(1, 1);
    m_sheetCount = new QLabel;
    m_sheetCount->setObjectName(QStringLiteral("sheetCount"));
    connect(m_sheet, &QSpinBox::valueChanged, this, [this](int value) {
        m_preview->setSheet(value - 1);
        updateSheetControls();
    });

    // The pane's layout has no spacing, which a nested layout would inherit. The style's
    // margins at the sides and the bottom, as the image list beside it has, so that their
    // controls line up; close to the preview above.
    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(style()->pixelMetric(QStyle::PM_LayoutLeftMargin), 4,
                            style()->pixelMetric(QStyle::PM_LayoutRightMargin),
                            style()->pixelMetric(QStyle::PM_LayoutBottomMargin));
    bar->setSpacing(6);
    bar->addStretch();
    bar->addWidget(previous);
    bar->addSpacing(6);
    bar->addWidget(new QLabel(tr("Sheet")));
    bar->addWidget(m_sheet);
    bar->addWidget(m_sheetCount);
    bar->addSpacing(6);
    bar->addWidget(next);
    bar->addStretch();
    m_sheetRange = new QLineEdit;
    m_sheetRange->setObjectName(QStringLiteral("sheetRange"));
    m_sheetRange->setPlaceholderText(tr("all sheets"));
    m_sheetRange->setClearButtonEnabled(true);
    m_sheetRange->setMaximumWidth(fontMetrics().horizontalAdvance(QLatin1Char('0')) * 16);
    m_sheetRange->setToolTip(tr("Export and print only these sheets: numbers and ranges such "
                                "as 1-3, 5, or the names on poster sheets such as B3. Empty "
                                "for all of them."));
    m_sheetRangeWarning = m_sheetRange->addAction(
        style()->standardIcon(QStyle::SP_MessageBoxWarning), QLineEdit::TrailingPosition);
    m_sheetRangeWarning->setVisible(false);
    // Alt+P opens the Presets menu.
    auto *rangeLabel = new QLabel(tr("Prin&t:"));
    rangeLabel->setBuddy(m_sheetRange);
    bar->addWidget(rangeLabel);
    bar->addWidget(m_sheetRange);
    connect(m_sheetRange, &QLineEdit::textChanged, this, &MainWindow::updateSheetRange);
    // Says when the preview shows the print in CMYK instead of the screen colours.
    m_proofLabel = new QLabel;
    m_proofLabel->setObjectName(QStringLiteral("proofLabel"));
    m_proofLabel->hide();
    bar->addWidget(m_proofLabel);

    auto *pane = new QWidget;
    auto *layout = new QVBoxLayout(pane);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_preview, 1);
    layout->addLayout(bar);
    return pane;
}

void MainWindow::showSheet(int index)
{
    m_sheet->setValue(index + 1); // the spin box keeps it in range
}

void MainWindow::updateSheetControls()
{
    const int sheets = std::max(1, m_result.layout.sheetCount());
    const int shown = m_sheet->value() - 1;
    const bool back = shown < m_result.layout.sheetCount()
                      && m_result.layout.sheets[static_cast<size_t>(shown)].back;
    m_sheetCount->setText(back ? tr("of %1, the back").arg(sheets) : tr("of %1").arg(sheets));
    m_sheet->setEnabled(sheets > 1);
    m_previousSheet->setEnabled(m_sheet->value() > 1);
    m_nextSheet->setEnabled(m_sheet->value() < sheets);
}

ModePanel *MainWindow::currentPanel() const
{
    return m_panels.value(m_modes->currentIndex());
}

core::LayoutMode MainWindow::currentMode() const
{
    const ModePanel *panel = currentPanel();
    return panel ? core::modeFromKey(panel->key()).value_or(core::LayoutMode::Poster)
                 : core::LayoutMode::Poster;
}

core::LayoutPreset MainWindow::currentPreset() const
{
    return currentPanel()->preset(currentInput());
}

void MainWindow::applyPreset(const core::LayoutPreset &preset)
{
    const auto found = std::find_if(m_panels.cbegin(), m_panels.cend(), [&](ModePanel *panel) {
        return panel->key() == core::modeKey(preset.mode);
    });
    if (found == m_panels.cend())
        return;
    ModePanel *panel = *found;
    const QString text =
        preset.name.isEmpty() ? labelText(tr("&Presets")) : tr("Preset “%1”").arg(preset.name);
    recordEdit(text, SettingsPart, [this, &preset, panel] { showPreset(preset, panel); });
}

void MainWindow::applyLabelSheet(const QString &key)
{
    const core::LabelSheet *sheet = core::findLabelSheet(key);
    ModePanel *panel = currentPanel();
    if (!sheet || panel->mode() != core::LayoutMode::Grid)
        return;
    core::LayoutPreset preset = currentPreset();
    core::applyLabelSheet(preset, *sheet);
    recordEdit(tr("Label sheet “%1”").arg(core::labelSheetName(*sheet)), SettingsPart,
               [this, &preset, panel] { showPreset(preset, panel); });
}

void MainWindow::showPreset(const core::LayoutPreset &preset, ModePanel *panel)
{
    m_applyingPreset = true;
    if (const core::PaperFormat *format = core::findPaperFormat(preset.paperSize)) {
        restoreComboData(m_paper, QString::fromLatin1(format->key));
    } else {
        restoreComboData(m_paper, kCustomPaper);
        m_paperWidth->setPoints(preset.paperSize.width());
        m_paperHeight->setPoints(preset.paperSize.height());
    }
    restoreComboData(m_orientation, static_cast<int>(preset.orientation));
    // One margin for all sides: the widest keeps clear of the printer's border.
    const QMarginsF &margins = preset.margins;
    m_margin->setPoints(
        std::max({margins.left(), margins.top(), margins.right(), margins.bottom()}));
    setPrintDpi(preset.printDpi);
    m_minimumDpi->setValue(preset.minimumDpi);
    setColourSettings(preset.colour);
    // Marks the mode has no use for stay as they are, for the modes that do.
    const MarkSupport support = panel->markSupport();
    if (support.bleed)
        m_bleed->setPoints(preset.bleed);
    if (support.cropMarks)
        m_cropMarks->setChecked(preset.marks.cropMarks);
    if (support.registrationMarks)
        m_registrationMarks->setChecked(preset.marks.registrationMarks);
    if (support.cutLines)
        m_cutLines->setChecked(preset.marks.cutLines);
    // So does text the mode does not print.
    core::TextSettings text = m_text->textSettings();
    if (core::printsCaptions(preset.mode))
        text.caption = preset.text.caption;
    if (core::printsWatermark(preset.mode))
        text.watermark = preset.text.watermark;
    m_text->setTextSettings(text);
    // And fields, for the modes that print them.
    if (core::printsFields(preset.mode))
        m_fields->setFieldSettings(preset.fields);
    panel->readPreset(preset);
    m_modes->setCurrentWidget(panel);
    m_applyingPreset = false;

    updatePaperControls();
    updateLayout();
}

void MainWindow::setPresetFolder(const QString &folder)
{
    m_presetStore = batch::PresetStore(folder);
    updatePresetMenu();
}

bool MainWindow::savePreset(const QString &name, QString *error)
{
    core::LayoutPreset preset = currentPreset();
    preset.name = name.trimmed();
    return m_presetStore.save(preset, error);
}

bool MainWindow::deletePreset(const QString &name, QString *error)
{
    return m_presetStore.remove(name, error);
}

// Rebuilt each time the menu opens, so presets saved meanwhile show up. Never call it
// from one of the menu's own actions: it deletes them.
void MainWindow::updatePresetMenu()
{
    m_presetMenu->clear();
    m_presetMenu->setToolTipsVisible(true);
    QStringList problems;
    QStringList saved;
    bool builtIn = true;
    for (const batch::StoredPreset &stored : m_presetStore.presets(&problems)) {
        if (builtIn && !stored.isBuiltIn()) {
            m_presetMenu->addSeparator();
            builtIn = false;
        }
        const core::LayoutPreset preset = stored.preset;
        QAction *action = m_presetMenu->addAction(menuText(preset.name));
        connect(action, &QAction::triggered, this, [this, preset] {
            applyPreset(preset);
            statusBar()->showMessage(tr("Preset “%1”").arg(preset.name), kStatusTimeoutMs);
        });
        if (!stored.isBuiltIn())
            saved << preset.name;
    }
    m_presetMenu->addSeparator();
    QAction *save = m_presetMenu->addAction(actionIcon(QStringLiteral("save-preset")),
                                            tr("&Save Current Settings as Preset…"));
    connect(save, &QAction::triggered, this, &MainWindow::savePresetDialog);
    QMenu *remove =
        m_presetMenu->addMenu(actionIcon(QStringLiteral("delete-preset")), tr("&Delete Preset"));
    remove->setEnabled(!saved.isEmpty());
    for (const QString &name : std::as_const(saved)) {
        QAction *action = remove->addAction(menuText(name));
        connect(action, &QAction::triggered, this, [this, name] { deletePresetDialog(name); });
    }
    if (!problems.isEmpty()) {
        QAction *note = m_presetMenu->addAction(
            problems.size() == 1 ? tr("1 preset file cannot be read")
                                 : tr("%1 preset files cannot be read").arg(problems.size()));
        note->setEnabled(false);
        note->setToolTip(problems.join(u'\n'));
    }
}

// Rebuilt each time the File menu opens, as other windows open files too. Never call it
// from one of the menu's own actions: it deletes them.
void MainWindow::updateRecentMenu()
{
    m_recentMenu->clear();
    const auto addFiles = [this](RecentKind kind, bool (MainWindow::*open)(const QString &)) {
        const QStringList files = recentFiles(kind);
        QStringList names;
        for (const QString &file : files)
            names << QFileInfo(file).fileName();
        for (qsizetype i = 0; i < files.size(); ++i) {
            const QString file = files[i];
            // Files of the same name are told apart by their folders.
            const QString text = names.count(names[i]) == 1
                ? names[i]
                : QStringLiteral("%1 (%2)").arg(
                      names[i], QDir::toNativeSeparators(QFileInfo(file).absolutePath()));
            QAction *action = m_recentMenu->addAction(menuText(text));
            action->setData(file);
            action->setToolTip(QDir::toNativeSeparators(file));
            connect(action, &QAction::triggered, this, [this, kind, open, file] {
                // One that is gone leaves the list; one that only cannot be read stays.
                if (!(this->*open)(file) && !QFileInfo::exists(file))
                    forgetFile(kind, file);
            });
        }
        if (!files.isEmpty())
            m_recentMenu->addSeparator();
    };
    addFiles(RecentKind::Images, &MainWindow::openImageOrWarn);
    addFiles(RecentKind::Jobs, &MainWindow::openJobOrWarn);
    m_recentMenu->setEnabled(!m_recentMenu->isEmpty());
    QAction *clear = m_recentMenu->addAction(tr("&Clear List"));
    clear->setObjectName(QStringLiteral("clearRecentAction"));
    connect(clear, &QAction::triggered, this, &clearRecentFiles);
}

void MainWindow::savePresetDialog()
{
    const QString paper = m_paper->currentData().toString() == kCustomPaper
                              ? formatSize(QSizeF(m_paperWidth->points(), m_paperHeight->points()),
                                           m_unit)
                              : m_paper->currentData().toString();
    bool ok = false;
    const QString name =
        QInputDialog::getText(this, tr("Save Preset"), tr("Name of the preset:"),
                              QLineEdit::Normal, tr("%1 on %2").arg(currentPanel()->title(), paper),
                              &ok)
            .trimmed();
    if (!ok || name.isEmpty())
        return;
    if (const auto existing = m_presetStore.find(name); existing && !existing->isBuiltIn()) {
        const auto answer = QMessageBox::question(
            this, tr("Save Preset"), tr("Replace the preset “%1”?").arg(existing->preset.name));
        if (answer != QMessageBox::Yes)
            return;
    }
    QString error;
    if (!savePreset(name, &error)) {
        QMessageBox::warning(this, tr("Save Preset"), error);
        return;
    }
    statusBar()->showMessage(tr("Saved the preset “%1”").arg(name), kStatusTimeoutMs);
}

void MainWindow::deletePresetDialog(const QString &name)
{
    const auto answer = QMessageBox::question(this, tr("Delete Preset"),
                                              tr("Delete the preset “%1”?").arg(name));
    if (answer != QMessageBox::Yes)
        return;
    QString error;
    if (!deletePreset(name, &error))
        QMessageBox::warning(this, tr("Delete Preset"), error);
}

void MainWindow::setUnit(core::LengthUnit unit)
{
    m_unit = unit;
    for (LengthSpinBox *box : findChildren<LengthSpinBox *>())
        box->setUnit(unit);
    for (QAction *action : m_unitActions->actions())
        action->setChecked(action->data().toInt() == static_cast<int>(unit));
    updateLayout();
}

void MainWindow::updatePaperControls()
{
    const bool custom = m_paper->currentData().toString() == kCustomPaper;
    m_paperForm->setRowVisible(m_paperWidth, custom);
    m_paperForm->setRowVisible(m_paperHeight, custom);
}

void MainWindow::updatePrintDpiControls()
{
    const int chosen = m_printDpi->currentData().toInt();
    if (chosen != kCustomDpi) {
        // Custom starts from the resolution chosen last.
        const QSignalBlocker blocker(m_customDpi);
        m_customDpi->setValue(chosen);
    }
    m_paperForm->setRowVisible(m_customDpi, chosen == kCustomDpi);
}

int MainWindow::printDpi() const
{
    const int chosen = m_printDpi->currentData().toInt();
    return chosen == kCustomDpi ? m_customDpi->value() : chosen;
}

void MainWindow::setPrintDpi(int dpi)
{
    m_customDpi->setValue(dpi);
    const int listed = dpi == kCustomDpi ? -1 : m_printDpi->findData(dpi);
    m_printDpi->setCurrentIndex(listed >= 0 ? listed : m_printDpi->findData(kCustomDpi));
}

bool MainWindow::openImage(const QString &path, QString *error)
{
    const QString text = labelText(tr("&Open Images…"));
    // A PDF of several pages opens as one image for each page.
    if (const QStringList pages = render::expandSources({path}); pages.size() > 1) {
        recordEdit(text, ImagesPart, [this, &pages] {
            m_images->clear();
            addImages(pages);
        });
        return true;
    }
    const render::ImagePreview preview = render::loadImagePreview(path, kPreviewSide);
    if (preview.thumbnail.isNull()) {
        if (error)
            *error = preview.error;
        return false;
    }
    // The larger preview is there already: the list need not read it again.
    m_currentPreview = preview.thumbnail;
    m_currentPreviewPath = path;
    m_imageDirectory = QFileInfo(path).absolutePath();
    recordEdit(text, ImagesPart, [this, &path, &preview] {
        m_images->clear();
        m_images->addLoaded(path, preview);
    });
    rememberFiles(RecentKind::Images, {path});
    return true;
}

void MainWindow::addImages(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    m_imageDirectory = QFileInfo(paths.constFirst()).absolutePath();
    recordEdit(labelText(tr("&Add Images…")), ImagesPart,
               [this, &paths] { m_images->addFiles(render::expandSources(paths)); });
    rememberFiles(RecentKind::Images, paths);
}

void MainWindow::currentImageChanged()
{
    const ImageEntry *current = m_images->currentEntry();
    setWindowTitle(current ? tr("%1 — Prokrustes").arg(render::sourceName(current->path))
                           : QStringLiteral("Prokrustes"));
    if (!current) {
        m_currentPreview = QImage();
        m_currentPreviewPath.clear();
    } else if (current->path != m_currentPreviewPath) {
        // The thumbnail stands in until the larger preview is read.
        m_currentPreview = QImage();
        m_currentPreviewPath = current->path;
        const QString path = current->path;
        QtConcurrent::run([path] { return render::loadImagePreview(path, kPreviewSide); })
            .then(this, [this, path](const render::ImagePreview &preview) {
                if (path != m_currentPreviewPath || preview.thumbnail.isNull())
                    return;
                m_currentPreview = preview.thumbnail;
                m_preview->setContent(m_result.layout, previewImages());
            });
    }
    updateLayout();
}

core::ImageAdjust MainWindow::adjust() const
{
    const ImageEntry *current = m_images->currentEntry();
    return current ? current->adjust : core::ImageAdjust{};
}

void MainWindow::setAdjust(const core::ImageAdjust &adjust)
{
    recordEdit(labelText(tr("&Edit Image…")), ImagesPart,
               [this, &adjust] { m_images->setAdjust(m_images->currentIndex(), adjust); });
}

void MainWindow::rotate(int quarterTurns)
{
    const QString text = quarterTurns < 0 ? labelText(tr("Rotate &Left"))
                                          : labelText(tr("Rotate &Right"));
    recordEdit(text, ImagesPart,
               [this, quarterTurns] { setAdjust(core::turned(adjust(), quarterTurns)); });
}

void MainWindow::mirror(Qt::Orientation direction)
{
    const QString text = direction == Qt::Horizontal ? labelText(tr("Mirror &Horizontally"))
                                                     : labelText(tr("Mirror &Vertically"));
    recordEdit(text, ImagesPart,
               [this, direction] { setAdjust(core::mirrored(adjust(), direction)); });
}

void MainWindow::editImage()
{
    const ImageEntry *current = m_images->currentEntry();
    if (!current || !current->isReady())
        return;
    const QImage image = m_currentPreview.isNull() ? current->thumbnail : m_currentPreview;
    EditImageDialog dialog(image, current->adjust, currentPanel()->frameAspect(currentInput()),
                           this);
    if (dialog.exec() == QDialog::Accepted)
        setAdjust(dialog.adjust());
}

QStringList MainWindow::chooseImages(const QString &title)
{
    ImageFileDialog dialog(this, m_imageDirectory.isEmpty() ? defaultImageDirectory()
                                                            : m_imageDirectory);
    dialog.setWindowTitle(title);
    dialog.setFileMode(QFileDialog::ExistingFiles);
    if (const ImageEntry *current = m_images->currentEntry())
        dialog.preselectFile(current->path);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.selectedFiles();
}

void MainWindow::openImageDialog()
{
    const QStringList paths = chooseImages(tr("Open Images"));
    if (paths.size() > 1) {
        recordEdit(labelText(tr("&Open Images…")), ImagesPart, [this, &paths] {
            m_images->clear();
            addImages(paths);
        });
        return;
    }
    if (!paths.isEmpty())
        openImageOrWarn(paths.constFirst());
}

bool MainWindow::openImageOrWarn(const QString &path)
{
    QString error;
    if (openImage(path, &error))
        return true;
    QMessageBox::warning(this, tr("Open Images"),
                         tr("Cannot open %1:\n%2").arg(QDir::toNativeSeparators(path), error));
    return false;
}

void MainWindow::addImagesDialog()
{
    addImages(chooseImages(tr("Add Images")));
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    const QStringList paths = droppedImageFiles(event->mimeData());
    if (paths.isEmpty())
        return;
    event->acceptProposedAction();
    addImages(paths);
}

LayoutInput MainWindow::currentInput() const
{
    LayoutInput input;
    if (m_paper->currentData().toString() == kCustomPaper) {
        input.paperSize = QSizeF(m_paperWidth->points(), m_paperHeight->points());
    } else if (const core::PaperFormat *paper =
                   core::findPaperFormat(m_paper->currentData().toString())) {
        input.paperSize = paper->sizePt();
    }
    const double margin = m_margin->points();
    input.margins = QMarginsF(margin, margin, margin, margin);
    // Settings the mode has no use for are off, not merely ignored.
    const MarkSupport support = currentPanel()->markSupport();
    input.bleed = support.bleed ? m_bleed->points() : 0.0;
    input.marks.cropMarks = support.cropMarks && m_cropMarks->isChecked();
    input.marks.registrationMarks = support.registrationMarks && m_registrationMarks->isChecked();
    input.marks.cutLines = support.cutLines && m_cutLines->isChecked();
    input.text = core::modeText(currentMode(), m_text->textSettings());
    input.fields = core::modeFields(currentMode(), m_fields->fieldSettings());
    if (core::printsFields(currentMode())) {
        input.dataError = m_dataError;
        input.missingFonts = render::missingFontFamilies(input.fields);
        if (m_table) {
            const batch::JobData &rows = jobData();
            input.data = rows.pieces;
            input.missingColumns = rows.missingColumns;
            input.missingPictures = static_cast<int>(rows.missingPictures.size());
        }
    }
    input.orientation = static_cast<core::OrientationMode>(m_orientation->currentData().toInt());
    input.printDpi = printDpi();
    input.minimumDpi = m_minimumDpi->value();
    input.colour = colourSettings();
    // The summary and the list speak of the PDF: printing lays out again on the printer's
    // paper, and renders the pages of PDF files.
    const render::Output output = render::pdfOutput(input.colour);
    const auto keepsVectors = [output](const ImageEntry &image) {
        return image.vector && render::keepsVectors(image.vectors, image.adjust.tones, output);
    };
    if (const ImageEntry *current = m_images->currentEntry(); current && current->isReady()) {
        input.imagePixels = current->pixels;
        input.imageVector = current->vector;
        input.imageKeepsVectors = keepsVectors(*current);
        input.adjust = current->adjust;
    }
    for (int i = 0; i < m_images->count(); ++i) {
        const ImageEntry *image = m_images->entry(i);
        input.images.push_back({image->isReady() ? image->pixels : QSize(), image->adjust,
                                render::sourceName(image->path), image->loading, image->vector,
                                keepsVectors(*image), image->taken});
    }
    input.current = m_images->currentIndex();
    if (m_images->count() > 0)
        input.folder = batch::folderName(m_images->entry(0)->path);
    input.unit = m_unit;
    return input;
}

bool MainWindow::hasImages() const
{
    if (!currentPanel()->usesAllImages()) {
        const ImageEntry *current = m_images->currentEntry();
        return current && current->isReady();
    }
    for (int i = 0; i < m_images->count(); ++i) {
        if (m_images->entry(i)->isReady())
            return true;
    }
    return false;
}

render::ImageSource MainWindow::previewImages() const
{
    QList<QImage> pictures;
    if (currentPanel()->usesAllImages()) {
        for (int i = 0; i < m_images->count(); ++i)
            pictures << m_images->entry(i)->thumbnail;
    } else if (const ImageEntry *current = m_images->currentEntry()) {
        pictures << (m_currentPreview.isNull() ? current->thumbnail : m_currentPreview);
    }
    if (pictures.isEmpty())
        return {};
    const std::vector<core::ImageTones> tones = imageTones();
    // The data file's pictures come after those of the list, read small when first shown.
    const QStringList rowPictures = dataPicturePaths();
    const auto own = static_cast<int>(pictures.size());
    // The preview lives in this window, so it never outlives it.
    return [this, pictures, tones, rowPictures, own](int index) {
        QImage picture;
        if (index < own) {
            picture = pictures.value(index);
        } else if (const QString path = rowPictures.value(index - own); !path.isEmpty()) {
            if (const QImage *found = m_dataPreviews.object(path)) {
                picture = *found;
            } else {
                picture = render::loadImagePreview(path, kDataPreviewSide).thumbnail;
                m_dataPreviews.insert(path, new QImage(picture), costInKiB(picture));
            }
        }
        if (static_cast<size_t>(index) < tones.size())
            picture = toned(picture, tones[static_cast<size_t>(index)]);
        return m_proof.isValid() ? proofed(picture) : picture;
    };
}

QString MainWindow::dataFile() const
{
    return m_fields->dataFile();
}

void MainWindow::setDataFile(const QString &path)
{
    m_fields->setDataFile(path);
}

void MainWindow::readDataFile()
{
    const QString path = m_fields->dataFile();
    m_table.reset();
    m_dataError.clear();
    m_data = {};
    m_dataKey.clear();
    m_dataPreviews.clear();
    m_inkSamples.clear();
    if (!path.isEmpty()) {
        std::optional<core::DataTable> table = batch::readDataTable(path, &m_dataError);
        if (table)
            m_table = std::make_shared<const core::DataTable>(std::move(*table));
    }
    // The layout follows with the change of the settings that comes with a new file.
    m_fields->setColumns(m_table ? m_table->columns : QStringList());
}

void MainWindow::chooseDataFileDialog()
{
    const QString current = m_fields->dataFile();
    const QString start = current.isEmpty() ? m_imageDirectory : QFileInfo(current).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Data File"), start, tr("CSV files (*.csv *.txt);;All files (*)"));
    if (!path.isEmpty())
        m_fields->setDataFile(path);
}

const batch::JobData &MainWindow::jobData() const
{
    if (!m_table) {
        static const batch::JobData none;
        return none;
    }
    // Read again only when what the pictures are read for changes: the picture column, and
    // whether captions ask for the day a picture was taken.
    core::LayoutPreset preset;
    preset.mode = currentMode();
    preset.text = core::modeText(preset.mode, m_text->textSettings());
    preset.fields = m_fields->fieldSettings();
    const QString key = preset.fields.pictureColumn + u'|'
                        + (core::showsDateTaken(preset.mode, preset.text) ? u'd' : u'-');
    if (key != m_dataKey) {
        m_data = batch::jobData(m_fields->dataFile(), m_table, preset);
        m_dataKey = key;
    }
    return m_data;
}

QStringList MainWindow::dataPicturePaths() const
{
    return core::printsFields(currentMode()) ? jobData().picturePaths : QStringList();
}

void MainWindow::updateFieldBoxes(const LayoutInput &input)
{
    std::vector<std::optional<core::PieceFrame>> pieces;
    std::vector<QRectF> boxes;
    if (core::printsFields(currentMode()) && input.fields.isOn()) {
        const std::vector<core::GridImage> pictures =
            core::layoutPictures(currentPanel()->layoutImages(input), input.data);
        for (const core::Sheet &sheet : m_result.layout.sheets) {
            const std::vector<core::PieceFrame> frames = core::pieceFrames(sheet, pictures);
            pieces.push_back(frames.empty() ? std::nullopt
                                            : std::optional<core::PieceFrame>(frames.front()));
        }
        for (const core::TextField &field : input.fields.fields)
            boxes.push_back(field.box);
    }
    m_preview->setFields(std::move(pieces), std::move(boxes), m_fields->currentField());
}

void MainWindow::dragField(int field, const QRectF &box)
{
    if (!m_draggingField) {
        recordSettings(); // a change of the controls that has not settled yet comes first
        m_draggingField = true;
        m_settingsBeforeDrag = jobSettings();
    }
    // One step for the whole drag, when it is let go.
    const bool editing = std::exchange(m_editing, true);
    m_fields->setFieldBox(field, box);
    m_editing = editing;
}

void MainWindow::dropField()
{
    if (!std::exchange(m_draggingField, false) || !m_recording || m_editing)
        return;
    JobState before;
    before.settings = m_settingsBeforeDrag;
    JobState after;
    after.settings = jobSettings();
    pushStep(settingsStepName(*before.settings, *after.settings), before, after);
    m_recordedSettings = *after.settings;
}

std::vector<core::ImageTones> MainWindow::imageTones() const
{
    std::vector<core::ImageTones> tones;
    if (currentPanel()->usesAllImages()) {
        for (int i = 0; i < m_images->count(); ++i)
            tones.push_back(m_images->entry(i)->adjust.tones);
    } else if (const ImageEntry *current = m_images->currentEntry()) {
        tones.push_back(current->adjust.tones);
    }
    return tones;
}

QImage MainWindow::toned(const QImage &image, const core::ImageTones &tones) const
{
    if (image.isNull() || tones.isNeutral())
        return image;
    const QString key = QStringLiteral("%1 %2 %3 %4 %5")
                            .arg(image.cacheKey())
                            .arg(tones.brightness)
                            .arg(tones.contrast)
                            .arg(tones.gamma)
                            .arg(tones.saturation);
    if (const QImage *found = m_toned.object(key))
        return *found;
    const QImage result = render::withTones(image, tones);
    m_toned.insert(key, new QImage(result), costInKiB(result));
    return result;
}

QImage MainWindow::proofed(const QImage &image) const
{
    if (image.isNull())
        return image;
    if (const QImage *found = m_proofs.object(image.cacheKey()))
        return *found;
    const QImage proof = m_proof.proof(image, m_gamutWarningAction->isChecked());
    m_proofs.insert(image.cacheKey(), new QImage(proof), costInKiB(proof));
    return proof;
}

render::PartSource MainWindow::printImages(const core::Layout &layout,
                                           const render::ImageConversion &convert,
                                           render::Output output) const
{
    const int dpi = printDpi();
    const ImageEntry *current = m_images->currentEntry();
    // The data file's pictures come after the images, as the layout numbers them.
    QStringList paths = currentPanel()->usesAllImages()
                            ? m_images->paths()
                            : QStringList{current ? current->path : QString()};
    std::vector<core::ImageTones> tones = imageTones();
    tones.resize(static_cast<size_t>(paths.size()));
    paths += dataPicturePaths();
    tones.resize(static_cast<size_t>(paths.size()));
    return render::printImages(paths, layout, dpi, 2, convert, tones, render::kWholePictureBytes,
                               output);
}

std::vector<double> MainWindow::inkCoverages(const core::Layout &layout) const
{
    if (!colourSettings().cmyk || !m_outputProfile.isValid())
        return {};
    // The pictures by the index the layout calls them, as printImages() numbers them.
    QList<QImage> samples;
    if (currentPanel()->usesAllImages()) {
        for (int i = 0; i < m_images->count(); ++i)
            samples << m_images->entry(i)->thumbnail;
    } else if (const ImageEntry *current = m_images->currentEntry()) {
        samples << current->thumbnail;
    }
    for (const QString &path : dataPicturePaths()) {
        auto found = m_inkSamples.constFind(path);
        if (found == m_inkSamples.constEnd())
            found = m_inkSamples.insert(path, render::loadInkSample(path));
        samples << *found;
    }
    const std::vector<core::ImageTones> tones = imageTones();
    std::vector<core::InkMap> maps;
    for (qsizetype i = 0; i < samples.size(); ++i) {
        const auto index = static_cast<size_t>(i);
        maps.push_back(render::inkMap(samples[i],
                                      index < tones.size() ? tones[index] : core::ImageTones(),
                                      m_outputProfile));
    }
    return core::imageCoverages(layout, maps);
}

void MainWindow::updateLayout()
{
    ModePanel *panel = currentPanel();
    if (!panel || m_applyingPreset)
        return;
    m_orientation->setItemText(0, panel->autoOrientationText());
    const MarkSupport support = panel->markSupport();
    m_bleed->setEnabled(support.bleed);
    m_cropMarks->setEnabled(support.cropMarks);
    m_registrationMarks->setEnabled(support.registrationMarks);
    m_cutLines->setEnabled(support.cutLines);
    m_text->setSupport(core::printsCaptions(currentMode()), core::printsWatermark(currentMode()));
    m_fields->setSupport(core::printsFields(currentMode()));

    const bool hasImages = this->hasImages();
    const LayoutInput input = currentInput();
    panel->adoptInput(input);
    m_result = hasImages ? panel->compute(input) : LayoutResult{};
    panel->adopt(m_result);
    // The list shows what each image prints at, where that matters.
    const bool checked = hasImages && core::checksResolution(panel->preset(input).mode);
    m_images->setResolutions(checked ? listResolutions(input, m_result.layout,
                                                       panel->usesAllImages())
                                     : std::vector<double>(),
                             input.softLimit());
    m_images->setBackImages(m_result.backImages);
    // And how much ink each lays down in a CMYK PDF, against the limit.
    const std::vector<double> ink =
        hasImages ? inkCoverages(m_result.layout) : std::vector<double>();
    const bool reduceInk = input.colour.reduceInk;
    std::vector<double> listInk(static_cast<size_t>(m_images->count()), 0.0);
    QStringList names;
    if (panel->usesAllImages()) {
        for (int i = 0; i < m_images->count(); ++i) {
            names << render::sourceName(m_images->entry(i)->path);
            if (static_cast<size_t>(i) < ink.size())
                listInk[static_cast<size_t>(i)] = ink[static_cast<size_t>(i)];
        }
    } else if (const ImageEntry *current = m_images->currentEntry()) {
        names << render::sourceName(current->path);
        if (!ink.empty())
            listInk[static_cast<size_t>(m_images->currentIndex())] = ink.front();
    }
    for (const QString &path : dataPicturePaths())
        names << render::sourceName(path);
    m_images->setInkCoverages(listInk, m_inkLimit->value(), reduceInk);
    m_result.summary += inkNote(names, ink, m_inkLimit->value(), reduceInk);
    // Drawings a CMYK PDF keeps as vectors go in with an ink nothing here can measure.
    QStringList vectors;
    if (hasImages && input.colour.cmyk && panel->usesAllImages()) {
        for (const InputImage &image : input.images) {
            if (image.vector && image.keepsVectors)
                vectors << image.name;
        }
    } else if (hasImages && input.colour.cmyk && input.imageVector && input.imageKeepsVectors) {
        vectors << names.value(0);
    }
    m_result.summary += vectorInkNote(vectors);

    const int sheets = m_result.layout.sheetCount();
    {
        const QSignalBlocker blocker(m_sheet);
        m_sheet->setRange(1, std::max(1, sheets));
    }
    m_preview->setContent(m_result.layout, previewImages());
    m_preview->setSheet(m_sheet->value() - 1);
    updateFieldBoxes(input);
    updateSheetControls();

    // Printing all images waits until every one has been read.
    m_layoutReady = hasImages && sheets > 0 && !(panel->usesAllImages() && m_images->isLoading());
    if (m_exportAction) {
        m_batchAction->setEnabled(m_images->count() > 0);
        m_saveJobAction->setEnabled(m_images->count() > 0);
    }
    updateSheetRange();
    const ImageEntry *current = m_images->currentEntry();
    for (QAction *action : m_imageActions)
        action->setEnabled(current && current->isReady());
    // Controls that follow the layout, such as a poster's width fitted to its sheets,
    // changed with it, not by the user.
    if (m_recording && !m_editing && !m_settingsTimer->isActive())
        m_recordedSettings = jobSettings();
}

std::optional<core::Layout> MainWindow::chosenSheets(const core::Layout &layout,
                                                     QString *error) const
{
    const std::optional<std::vector<int>> sheets =
        core::parseSheetRange(m_sheetRange->text(), layout, error);
    if (!sheets)
        return std::nullopt;
    return core::selectSheets(layout, *sheets);
}

void MainWindow::updateSheetRange()
{
    QString text = m_result.summary;
    QString error;
    bool rangeOk = true;
    const int sheets = m_result.layout.sheetCount();
    if (sheets > 0) {
        const std::optional<std::vector<int>> chosen =
            core::parseSheetRange(m_sheetRange->text(), m_result.layout, &error);
        rangeOk = chosen.has_value();
        if (!rangeOk) {
            text += u'\n' + tr("Sheets to print: %1").arg(error);
        } else if (static_cast<int>(chosen->size()) < sheets) {
            text += u'\n'
                    + tr("Export and print sheets %1 only, of %2.")
                          .arg(core::sheetRangeText(*chosen))
                          .arg(sheets);
            const std::vector<int> unpaired = core::unpairedSheets(m_result.layout, *chosen);
            if (unpaired.size() == 1) {
                text += u' '
                        + tr("Sheet %1 goes without its other side, so printing both sides "
                             "puts the wrong sheets back to back.")
                              .arg(unpaired.front() + 1);
            } else if (!unpaired.empty()) {
                text += u' '
                        + tr("Sheets %1 go without their other side, so printing both sides "
                             "puts the wrong sheets back to back.")
                              .arg(core::sheetRangeText(unpaired));
            }
        }
    }
    m_summary->setText(text);
    m_sheetRangeWarning->setVisible(!rangeOk);
    m_sheetRangeWarning->setToolTip(error);
    if (m_exportAction) {
        m_exportAction->setEnabled(m_layoutReady && rangeOk);
        m_printAction->setEnabled(m_layoutReady && rangeOk);
    }
}

void MainWindow::exportPdf()
{
    // A profile that cannot be used is reported before asking where to save.
    QString error;
    const std::optional<render::ColourConverter> cmyk =
        render::pdfConverter(colourSettings(), &error);
    if (!cmyk) {
        QMessageBox::warning(this, tr("Export PDF"), error);
        return;
    }
    // Named after the image, or after the folder when the mode prints them all, as the
    // command line and batches name PDFs; next to the pictures.
    const ImageEntry *current = m_images->currentEntry();
    const QStringList paths = currentPanel()->usesAllImages() || !current
                                  ? m_images->paths()
                                  : QStringList{current->path};
    const QFileInfo source(render::splitSource(paths.value(0)).file);
    const LayoutInput input = currentInput();
    const QString suggested = source.dir().filePath(batch::documentName(
        paths, currentPanel()->preset(input), input.data.hasTable() ? dataFile() : QString()));
    QString path = QFileDialog::getSaveFileName(this, tr("Export PDF"), suggested,
                                                tr("PDF documents (*.pdf)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        path += QStringLiteral(".pdf");

    const std::optional<core::Layout> layout = chosenSheets(m_result.layout, &error);
    if (!layout) {
        QMessageBox::warning(this, tr("Export PDF"), error);
        return;
    }
    // Pictures over the ink limit are brought within it when asked.
    const int inkLimit = m_inkLimit->value();
    const std::vector<int> reduced = colourSettings().reduceInk
                                         ? core::overInkLimit(inkCoverages(*layout), inkLimit)
                                         : std::vector<int>();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = render::exportPdf(
        path, *layout, printImages(*layout, render::cmykConversion(*cmyk, reduced, inkLimit)),
        *cmyk, &error);
    QApplication::restoreOverrideCursor();

    if (!ok) {
        QMessageBox::warning(this, tr("Export PDF"), error);
        return;
    }
    const QString saved = QDir::toNativeSeparators(path);
    statusBar()->showMessage(
        cmyk->isValid()
            ? tr("Saved %1 as CMYK for %2").arg(saved, cmyk->settings().profile.displayName())
            : tr("Saved %1").arg(saved),
        kStatusTimeoutMs);
}

void MainWindow::sendToPrinter(QPrinter &printer, const core::Layout &layout,
                               const render::PartSource &images, const QString &title)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const bool ok = render::renderLayout(printer, layout, images, &error);
    QApplication::restoreOverrideCursor();
    if (!ok) {
        QMessageBox::warning(this, title, error);
        return;
    }
    rememberPrinter(printer);
    statusBar()->showMessage(layout.sheetCount() == 1
                                 ? tr("Sent 1 sheet to the printer.")
                                 : tr("Sent %1 sheets to the printer.").arg(layout.sheetCount()),
                             kStatusTimeoutMs);
}

void MainWindow::print()
{
    const LayoutInput input = currentInput();
    QPrinter printer(QPrinter::HighResolution);
    if (const ImageEntry *current = m_images->currentEntry())
        printer.setDocName(render::sourceBaseName(current->path));
    if (!askForPrinter(printer, this, tr("Print"), input.paperSize, m_result.layout.duplex))
        return;

    // The dialog may have changed the paper, and the printer cannot print to the edge:
    // lay out again on its paper, clear of its hardware margins, as batches do.
    core::LayoutPreset preset = currentPanel()->preset(input);
    preset.paperSize = printer.pageLayout().pageSize().size(QPageSize::Point);
    const core::Layout printed =
        core::printerLayout(preset, currentPanel()->layoutImages(input), input.folder,
                            uprightHardwareMargins(printer), input.data);
    // The sheets chosen, as the printer's paper lays them out.
    QString error;
    const std::optional<core::Layout> layout = chosenSheets(printed, &error);
    if (!layout) {
        QMessageBox::warning(this, tr("Print"), error);
        return;
    }
    sendToPrinter(printer, *layout, printImages(*layout, {}, render::Output::Printer), tr("Print"));
}

void MainWindow::printCalibrationPage()
{
    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(tr("Calibration page"));
    if (!askForPrinter(printer, this, tr("Print Calibration Page"), currentInput().paperSize))
        return;
    const core::Layout layout =
        core::calibrationLayout(printer.pageLayout().pageSize().size(QPageSize::Point));
    if (!layout.isValid()) {
        QMessageBox::warning(this, tr("Print Calibration Page"), layout.error);
        return;
    }
    sendToPrinter(printer, layout, {}, tr("Print Calibration Page"));
}

void MainWindow::recordEdit(const QString &text, int parts,
                            const std::function<void()> &change)
{
    if (m_editing || !m_recording) {
        change();
        return;
    }
    recordSettings(); // a change of the controls that has not settled yet comes first
    JobState kept;
    if (parts & SettingsPart)
        kept.settings = QVariantMap();
    if (parts & ImagesPart)
        kept.images = ImageListState();
    const JobState before = captureJob(kept);
    m_editing = true;
    change();
    m_editing = false;
    m_settingsTimer->stop();
    pushStep(text, before, captureJob(kept));
    m_recordedSettings = jobSettings();
}

void MainWindow::settingsChanged()
{
    noteSettingsChange();
    updateLayout();
}

void MainWindow::noteSettingsChange()
{
    // One step for all the controls a change moves, such as a cell size and its width and
    // height: recorded once they have settled.
    if (m_recording && !m_editing)
        m_settingsTimer->start();
}

void MainWindow::recordSettings()
{
    m_settingsTimer->stop();
    if (!m_recording || m_editing)
        return;
    const QVariantMap now = jobSettings();
    if (now == m_recordedSettings)
        return;
    JobState before;
    before.settings = std::exchange(m_recordedSettings, now);
    JobState after;
    after.settings = now;
    pushStep(settingsStepName(*before.settings, now), before, after);
}

void MainWindow::recordImageEdit(const ImageListState &before, const QString &text)
{
    if (m_editing || !m_recording)
        return;
    recordSettings();
    JobState was;
    was.images = before;
    JobState now;
    now.images = m_images->state();
    pushStep(text, was, now);
}

void MainWindow::pushStep(const QString &text, const JobState &before, const JobState &after)
{
    if (before.sameAs(after))
        return;
    m_undoStack->push(new JobCommand(
        text, before, after, [this](const JobState &parts) { return captureJob(parts); },
        [this](const JobState &state) { restoreJob(state); }));
}

QString MainWindow::settingsStepName(const QVariantMap &before, const QVariantMap &after) const
{
    const QStringList changed = changedSettings(before, after);
    // In the order of the controls: the mode's tab, its own settings, the shared ones.
    std::vector<SettingName> names{{QStringLiteral("mode"), tr("Mode")}};
    for (const SettingName &name : currentPanel()->settingNames())
        names.push_back({currentPanel()->key() + u'/' + name.key, name.name});
    const std::pair<const char *, QString> shared[] = {
        {"paper/format", tr("Format:")},
        {"paper/width", tr("Width:")},
        {"paper/height", tr("Height:")},
        {"paper/orientation", tr("Orientation:")},
        {"paper/margin", tr("Margin:")},
        {"paper/dpi", tr("Resolution:")},
        {"paper/minimumDpi", tr("Warn below:")},
        {"marks/bleed", tr("Bleed:")},
        {"marks/cropMarks", tr("Crop marks")},
        {"marks/registrationMarks", tr("Registration marks")},
        {"marks/cutLines", tr("Cut lines")},
        {"colour/cmyk", tr("Colour:")},
        {"colour/profile", tr("Colour:")},
        {"colour/intent", tr("Intent:")},
        {"colour/blackPointCompensation", tr("Black point compensation")},
        {"colour/inkLimit", tr("Ink limit:")},
        {"colour/reduceInk", tr("Reduce ink over the limit")},
    };
    for (const auto &[key, label] : shared)
        names.push_back({QString::fromLatin1(key), labelText(label)});
    for (const SettingName &name : m_text->settingNames())
        names.push_back({QStringLiteral("text/") + name.key, name.name});
    for (const SettingName &name : m_fields->settingNames())
        names.push_back({QStringLiteral("data/") + name.key, name.name});
    for (const SettingName &name : names) {
        if (changed.contains(name.key))
            return name.name;
    }
    return tr("Settings");
}

JobState MainWindow::captureJob(const JobState &parts) const
{
    JobState state;
    if (parts.settings)
        state.settings = jobSettings();
    if (parts.images)
        state.images = m_images->state();
    return state;
}

void MainWindow::restoreJob(const JobState &state)
{
    m_settingsTimer->stop();
    const bool recording = std::exchange(m_recording, false);
    // One layout once everything is back.
    m_applyingPreset = true;
    if (state.settings)
        setJobSettings(*state.settings);
    if (state.images)
        m_images->restore(*state.images);
    m_applyingPreset = false;
    updatePaperControls();
    updateLayout();
    m_recordedSettings = jobSettings();
    m_recording = recording;
}

void MainWindow::undo()
{
    recordSettings();
    m_undoStack->undo();
}

void MainWindow::redo()
{
    recordSettings();
    m_undoStack->redo();
}

void MainWindow::updateUndoActions()
{
    const auto escaped = [](QString text) { return text.replace(u'&', QStringLiteral("&&")); };
    m_undoAction->setEnabled(m_undoStack->canUndo());
    m_undoAction->setText(m_undoStack->canUndo()
                              ? tr("&Undo %1").arg(escaped(m_undoStack->undoText()))
                              : tr("&Undo"));
    m_redoAction->setEnabled(m_undoStack->canRedo());
    m_redoAction->setText(m_undoStack->canRedo()
                              ? tr("&Redo %1").arg(escaped(m_undoStack->redoText()))
                              : tr("&Redo"));
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ShortcutOverride && m_undoAction) {
        const auto *key = static_cast<QKeyEvent *>(event);
        const bool undo = key->matches(QKeySequence::Undo);
        const bool redo =
            key->matches(QKeySequence::Redo)
            || m_redoAction->shortcut().matches(QKeySequence(key->keyCombination()))
                   == QKeySequence::ExactMatch;
        const auto *widget = qobject_cast<const QWidget *>(watched);
        if ((undo || redo) && widget && isAncestorOf(widget) && !undoesItself(widget, undo)) {
            event->ignore(); // not for the widget: the window's shortcut takes the keys
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

std::vector<batch::BatchImage> MainWindow::batchImages() const
{
    std::vector<batch::BatchImage> images;
    for (int i = 0; i < m_images->count(); ++i)
        images.push_back({m_images->entry(i)->path, m_images->entry(i)->adjust});
    return images;
}

bool MainWindow::openJob(const QString &path, QString *error)
{
    const std::optional<batch::Job> job = batch::readJobFile(path, error);
    if (!job)
        return false;
    QStringList paths;
    for (const batch::BatchImage &image : job->images)
        paths << image.path;
    recordEdit(labelText(tr("Open &Job…")), SettingsPart | ImagesPart, [this, &job, &paths] {
        m_images->clear();
        m_images->addFiles(paths);
        for (int i = 0; i < static_cast<int>(job->images.size()); ++i)
            m_images->setAdjust(i, job->images[static_cast<size_t>(i)].adjust);
        m_images->setCurrentIndex(0);
        applyPreset(job->preset);
        m_fields->setDataFile(job->dataPath);
    });
    m_imageDirectory = QFileInfo(path).absolutePath();
    rememberFiles(RecentKind::Jobs, {path});
    return true;
}

bool MainWindow::saveJob(const QString &path, QString *error) const
{
    batch::Job job;
    job.preset = currentPreset();
    job.images = batchImages();
    if (core::printsFields(job.preset.mode))
        job.dataPath = dataFile();
    return batch::writeJobFile(path, job, error);
}

void MainWindow::openJobDialog()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Job"), m_imageDirectory,
        tr("Prokrustes jobs (*.%1)").arg(QLatin1StringView(batch::kJobSuffix)));
    if (!path.isEmpty())
        openJobOrWarn(path);
}

bool MainWindow::openJobOrWarn(const QString &path)
{
    QString error;
    if (!openJob(path, &error)) {
        QMessageBox::warning(this, tr("Open Job"),
                             tr("Cannot open %1:\n%2").arg(QDir::toNativeSeparators(path), error));
        return false;
    }
    statusBar()->showMessage(tr("Opened %1").arg(QDir::toNativeSeparators(path)),
                             kStatusTimeoutMs);
    return true;
}

void MainWindow::saveJobDialog()
{
    const QFileInfo first(m_images->paths().value(0));
    const QString suffix = QLatin1StringView(batch::kJobSuffix);
    const QString suggested =
        first.dir().filePath(batch::folderName(first.filePath()) + u'.' + suffix);
    QString path = QFileDialog::getSaveFileName(this, tr("Save Job"), suggested,
                                                tr("Prokrustes jobs (*.%1)").arg(suffix));
    if (path.isEmpty())
        return;
    if (!path.endsWith(u'.' + suffix, Qt::CaseInsensitive))
        path += u'.' + suffix;
    QString error;
    if (!saveJob(path, &error)) {
        QMessageBox::warning(this, tr("Save Job"), error);
        return;
    }
    rememberFiles(RecentKind::Jobs, {path});
    statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(path)), kStatusTimeoutMs);
}

void MainWindow::openBatchDialog()
{
    BatchDialog dialog(batchImages(), currentPreset(), m_presetStore, this);
    dialog.setDataFile(dataFile());
    dialog.exec();
}

void MainWindow::chooseLanguage(const QString &code)
{
    if (code == languageSetting())
        return;
    setLanguageSetting(code);

    // The window keeps its texts until the next start; the message is in the new language.
    static const char *const title = QT_TR_NOOP("Language");
    static const char *const text =
        QT_TR_NOOP("Prokrustes switches to this language when it starts again.");
    const QString language = uiLanguage(code);
    QTranslator translator;
    const bool translated = language != u"en"
        && translator.load(QStringLiteral(":/prokrustes/i18n/prokrustes_%1.qm").arg(language));
    const auto inLanguage = [&](const char *source) {
        const QString translation =
            translated ? translator.translate("pk::app::MainWindow", source) : QString();
        return translation.isEmpty() ? QString::fromUtf8(source) : translation;
    };
    auto *box = new QMessageBox(QMessageBox::Information, inLanguage(title), inLanguage(text),
                                QMessageBox::Ok, this);
    box->setObjectName(QStringLiteral("languageMessage"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

void MainWindow::about()
{
    auto *box = new QMessageBox(
        QMessageBox::Information, tr("About Prokrustes"),
        tr("<h3>Prokrustes %1</h3>"
           "<p>Print layout studio for posters, photos, bleeds and contact sheets.</p>"
           "<p>Copyright © 2026 Miloslav Brada</p>"
           "<p>This program is free software: you can redistribute it and/or modify it "
           "under the terms of the GNU General Public License as published by the Free "
           "Software Foundation, either version 3 of the License, or (at your option) any "
           "later version.</p>"
           "<p>It comes with ABSOLUTELY NO WARRANTY. See the "
           "<a href=\"https://www.gnu.org/licenses/gpl-3.0.html\">GNU General Public "
           "License</a> for details.</p>")
            .arg(QStringLiteral(PROKRUSTES_VERSION)),
        QMessageBox::Ok, this);
    box->setObjectName(QStringLiteral("aboutBox"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    // The logo in place of the information icon, drawn from the icon's own 128 px image
    // (256 px on a screen at 200 %) so that it stays sharp.
    constexpr int kLogoSize = 128;
    box->setIconPixmap(
        applicationIcon().pixmap(QSize(kLogoSize, kLogoSize), devicePixelRatioF()));
    box->open();
}

} // namespace pk::app
