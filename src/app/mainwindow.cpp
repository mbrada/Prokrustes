// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/mainwindow.h"

#include "app/cropdialog.h"
#include "app/imagefiledialog.h"
#include "app/lengthspinbox.h"
#include "app/pagepreview.h"
#include "app/photopanel.h"
#include "app/posterpanel.h"
#include "core/paper.h"
#include "core/units.h"
#include "render/imageio.h"
#include "render/sheet_renderer.h"

#include <QAction>
#include <QCloseEvent>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QIcon>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPrintDialog>
#include <QPrinter>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolBar>
#include <QVBoxLayout>

#include <algorithm>

namespace bb::app {
namespace {

constexpr double kDefaultMarginMm = 10.0;
constexpr double kDefaultCustomWidthMm = 300.0;
constexpr double kDefaultCustomHeightMm = 400.0;
constexpr int kStatusTimeoutMs = 5000;

const QString kCustomPaper = QStringLiteral("custom");

LengthSpinBox *createLengthBox(const QString &name, double minimumMm, double maximumMm,
                               double valueMm)
{
    auto *box = new LengthSpinBox;
    box->setObjectName(name);
    box->setPointRange(core::mmToPt(minimumMm), core::mmToPt(maximumMm));
    box->setPoints(core::mmToPt(valueMm));
    return box;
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
    setWindowTitle(QStringLiteral("BleedBuddy"));

    m_splitter = new QSplitter;
    m_splitter->setObjectName(QStringLiteral("splitter"));
    m_splitter->addWidget(createSettingsPanel());
    m_preview = new PagePreview;
    m_splitter->addWidget(m_preview);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setCollapsible(1, false);
    setCentralWidget(m_splitter);

    createActions();
    restoreSettings();
    updateLayout();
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
    settings.setValue(QStringLiteral("window/splitter"), m_splitter->saveState());
    settings.setValue(QStringLiteral("mode"), currentPanel()->key());
    settings.setValue(QStringLiteral("unit"), unitSuffix(m_unit).trimmed());
    if (!m_imageDirectory.isEmpty())
        settings.setValue(QStringLiteral("imageDirectory"), m_imageDirectory);

    settings.beginGroup(QStringLiteral("paper"));
    settings.setValue(QStringLiteral("format"), m_paper->currentData());
    settings.setValue(QStringLiteral("width"), m_paperWidth->points());
    settings.setValue(QStringLiteral("height"), m_paperHeight->points());
    settings.setValue(QStringLiteral("orientation"), m_orientation->currentData());
    settings.setValue(QStringLiteral("margin"), m_margin->points());
    settings.endGroup();

    settings.beginGroup(QStringLiteral("marks"));
    settings.setValue(QStringLiteral("bleed"), m_bleed->points());
    settings.setValue(QStringLiteral("cropMarks"), m_cropMarks->isChecked());
    settings.setValue(QStringLiteral("registrationMarks"), m_registrationMarks->isChecked());
    settings.endGroup();

    for (const ModePanel *panel : m_panels) {
        settings.beginGroup(panel->key());
        panel->saveSettings(settings);
        settings.endGroup();
    }
}

void MainWindow::restoreSettings()
{
    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    m_splitter->restoreState(settings.value(QStringLiteral("window/splitter")).toByteArray());
    m_imageDirectory = settings.value(QStringLiteral("imageDirectory")).toString();

    const QString unit = settings.value(QStringLiteral("unit")).toString();
    for (core::LengthUnit candidate :
         {core::LengthUnit::Millimeter, core::LengthUnit::Centimeter, core::LengthUnit::Inch}) {
        if (unit == unitSuffix(candidate).trimmed())
            setUnit(candidate);
    }

    settings.beginGroup(QStringLiteral("paper"));
    restoreComboData(m_paper, settings.value(QStringLiteral("format")));
    if (settings.contains(QStringLiteral("width")))
        m_paperWidth->setPoints(settings.value(QStringLiteral("width")).toDouble());
    if (settings.contains(QStringLiteral("height")))
        m_paperHeight->setPoints(settings.value(QStringLiteral("height")).toDouble());
    restoreComboData(m_orientation, settings.value(QStringLiteral("orientation")));
    if (settings.contains(QStringLiteral("margin")))
        m_margin->setPoints(settings.value(QStringLiteral("margin")).toDouble());
    settings.endGroup();

    settings.beginGroup(QStringLiteral("marks"));
    if (settings.contains(QStringLiteral("bleed")))
        m_bleed->setPoints(settings.value(QStringLiteral("bleed")).toDouble());
    if (settings.contains(QStringLiteral("cropMarks")))
        m_cropMarks->setChecked(settings.value(QStringLiteral("cropMarks")).toBool());
    if (settings.contains(QStringLiteral("registrationMarks")))
        m_registrationMarks->setChecked(
            settings.value(QStringLiteral("registrationMarks")).toBool());
    settings.endGroup();

    for (ModePanel *panel : m_panels) {
        settings.beginGroup(panel->key());
        panel->restoreSettings(settings);
        settings.endGroup();
    }
    const QString mode = settings.value(QStringLiteral("mode")).toString();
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
        fileMenu->addAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentOpen), tr("&Open Image…"));
    open->setShortcut(QKeySequence::Open);
    connect(open, &QAction::triggered, this, &MainWindow::openImageDialog);

    m_exportAction = fileMenu->addAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentSaveAs),
                                         tr("&Export PDF…"));
    m_exportAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    connect(m_exportAction, &QAction::triggered, this, &MainWindow::exportPdf);

    m_printAction =
        fileMenu->addAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentPrint), tr("&Print…"));
    m_printAction->setShortcut(QKeySequence::Print);
    connect(m_printAction, &QAction::triggered, this, &MainWindow::print);

    fileMenu->addSeparator();
    QAction *quit =
        fileMenu->addAction(QIcon::fromTheme(QIcon::ThemeIcon::ApplicationExit), tr("&Quit"));
    quit->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    connect(quit, &QAction::triggered, this, &QWidget::close);

    QMenu *imageMenu = menuBar()->addMenu(tr("&Image"));
    QAction *rotateLeft = imageMenu->addAction(
        QIcon::fromTheme(QIcon::ThemeIcon::ObjectRotateLeft), tr("Rotate &Left"));
    rotateLeft->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    connect(rotateLeft, &QAction::triggered, this, [this] { rotate(-1); });
    QAction *rotateRight = imageMenu->addAction(
        QIcon::fromTheme(QIcon::ThemeIcon::ObjectRotateRight), tr("Rotate &Right"));
    rotateRight->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    connect(rotateRight, &QAction::triggered, this, [this] { rotate(1); });
    QAction *crop = imageMenu->addAction(QIcon::fromTheme(QStringLiteral("transform-crop")),
                                         tr("&Crop…"));
    crop->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    connect(crop, &QAction::triggered, this, &MainWindow::cropImage);
    imageMenu->addSeparator();
    QAction *resetAdjust = imageMenu->addAction(tr("Re&set Crop and Rotation"));
    connect(resetAdjust, &QAction::triggered, this, [this] { setAdjust({}); });
    m_imageActions = {rotateLeft, rotateRight, crop, resetAdjust};

    QMenu *viewMenu = menuBar()->addMenu(tr("&View"));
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

    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));
    QAction *aboutAction =
        helpMenu->addAction(QIcon::fromTheme(QIcon::ThemeIcon::HelpAbout), tr("&About BleedBuddy"));
    connect(aboutAction, &QAction::triggered, this, &MainWindow::about);

    toolBar->addAction(open);
    toolBar->addAction(m_exportAction);
    toolBar->addAction(m_printAction);
    toolBar->addSeparator();
    toolBar->addAction(rotateLeft);
    toolBar->addAction(rotateRight);
    toolBar->addAction(crop);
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

    m_paperWidth = createLengthBox(QStringLiteral("paperWidth"), 10.0, 10000.0,
                                   kDefaultCustomWidthMm);
    m_paperHeight = createLengthBox(QStringLiteral("paperHeight"), 10.0, 10000.0,
                                    kDefaultCustomHeightMm);

    m_orientation = new QComboBox;
    m_orientation->setObjectName(QStringLiteral("orientation"));
    // The automatic entry changes its text with the mode: leave room for the longest,
    // "Automatic (largest poster)".
    m_orientation->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_orientation->setMinimumContentsLength(26);
    m_orientation->addItem(QString(), static_cast<int>(core::OrientationMode::Auto));
    m_orientation->addItem(tr("Portrait"), static_cast<int>(core::OrientationMode::Portrait));
    m_orientation->addItem(tr("Landscape"), static_cast<int>(core::OrientationMode::Landscape));

    m_margin = createLengthBox(QStringLiteral("margin"), 0.0, 100.0, kDefaultMarginMm);
    m_margin->setToolTip(tr("Border of each sheet kept free for crop marks and the printer."));

    auto *paperGroup = new QGroupBox(tr("Paper"));
    m_paperForm = new QFormLayout(paperGroup);
    m_paperForm->addRow(tr("Format:"), m_paper);
    m_paperForm->addRow(tr("Width:"), m_paperWidth);
    m_paperForm->addRow(tr("Height:"), m_paperHeight);
    m_paperForm->addRow(tr("Orientation:"), m_orientation);
    m_paperForm->addRow(tr("Margin:"), m_margin);
    updatePaperControls();

    // Marks and bleed, also shared.
    m_bleed = createLengthBox(QStringLiteral("bleed"), 0.0, 20.0, 0.0);
    m_bleed->setToolTip(tr("How far the picture runs past the cut, so a slightly uneven cut "
                           "leaves no white edge. Print shops usually ask for 3 mm."));
    m_cropMarks = new QCheckBox(tr("Crop marks"));
    m_cropMarks->setObjectName(QStringLiteral("cropMarks"));
    m_cropMarks->setChecked(true);
    m_registrationMarks = new QCheckBox(tr("Registration marks"));
    m_registrationMarks->setObjectName(QStringLiteral("registrationMarks"));
    m_registrationMarks->setToolTip(tr("Targets for lining up colours on a printing press. "
                                       "Posters have none: their guides do that job."));

    auto *marksGroup = new QGroupBox(tr("Marks"));
    auto *marksForm = new QFormLayout(marksGroup);
    marksForm->addRow(tr("Bleed:"), m_bleed);
    marksForm->addRow(m_cropMarks);
    marksForm->addRow(m_registrationMarks);

    // One tab per layout mode.
    m_modes = new QTabWidget;
    m_modes->setObjectName(QStringLiteral("modes"));
    m_modes->setDocumentMode(true);
    m_modes->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    m_panels = {new PosterPanel, new PhotoPanel};
    for (ModePanel *panel : m_panels) {
        panel->setObjectName(panel->key() + QStringLiteral("Panel"));
        m_modes->addTab(panel, panel->title());
        connect(panel, &ModePanel::changed, this, &MainWindow::updateLayout);
    }

    m_sheet = new QSpinBox;
    m_sheet->setObjectName(QStringLiteral("sheet"));
    m_sheet->setRange(1, 1);

    m_summary = new QLabel;
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::PlainText);
    m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto *viewForm = new QFormLayout;
    viewForm->addRow(tr("Show sheet:"), m_sheet);

    auto *panel = new QWidget;
    auto *layout = new QVBoxLayout(panel);
    layout->addWidget(m_modes);
    layout->addWidget(paperGroup);
    layout->addWidget(marksGroup);
    layout->addLayout(viewForm);
    layout->addWidget(m_summary);
    layout->addStretch();

    connect(m_modes, &QTabWidget::currentChanged, this, &MainWindow::updateLayout);
    connect(m_paper, &QComboBox::currentIndexChanged, this, [this] {
        updatePaperControls();
        updateLayout();
    });
    connect(m_orientation, &QComboBox::currentIndexChanged, this, &MainWindow::updateLayout);
    for (LengthSpinBox *box : {m_paperWidth, m_paperHeight, m_margin, m_bleed})
        connect(box, &LengthSpinBox::pointsChanged, this, &MainWindow::updateLayout);
    for (QCheckBox *box : {m_cropMarks, m_registrationMarks})
        connect(box, &QCheckBox::toggled, this, &MainWindow::updateLayout);
    connect(m_sheet, &QSpinBox::valueChanged, this,
            [this](int value) { m_preview->setSheet(value - 1); });

    return panel;
}

ModePanel *MainWindow::currentPanel() const
{
    return m_panels.value(m_modes->currentIndex());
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

bool MainWindow::openImage(const QString &path, QString *error)
{
    QImage image = render::loadImage(path, error);
    if (image.isNull())
        return false;

    m_image = std::move(image);
    m_previewImage = render::makePreviewImage(m_image);
    m_imagePath = path;
    m_imageDirectory = QFileInfo(path).absolutePath();
    m_adjust = {};
    setWindowTitle(tr("%1 — BleedBuddy").arg(QFileInfo(path).fileName()));
    updateLayout();
    return true;
}

void MainWindow::setAdjust(const core::ImageAdjust &adjust)
{
    m_adjust = adjust;
    m_adjust.quarterTurns = core::normalizedTurns(adjust.quarterTurns);
    updateLayout();
}

void MainWindow::rotate(int quarterTurns)
{
    setAdjust(core::turned(m_adjust, quarterTurns));
}

void MainWindow::cropImage()
{
    if (m_image.isNull())
        return;
    CropDialog dialog(m_previewImage, m_adjust, currentPanel()->frameAspect(currentInput()),
                      this);
    if (dialog.exec() == QDialog::Accepted)
        setAdjust(dialog.adjust());
}

void MainWindow::openImageDialog()
{
    ImageFileDialog dialog(this, m_imageDirectory.isEmpty() ? defaultImageDirectory()
                                                            : m_imageDirectory);
    if (!m_imagePath.isEmpty())
        dialog.preselectFile(m_imagePath);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString path = dialog.selectedFiles().value(0);
    if (path.isEmpty())
        return;
    QString error;
    if (!openImage(path, &error)) {
        QMessageBox::warning(this, tr("Open Image"),
                             tr("Cannot open %1:\n%2").arg(QDir::toNativeSeparators(path), error));
    }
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
    input.bleed = m_bleed->points();
    input.marks.cropMarks = m_cropMarks->isChecked();
    input.marks.registrationMarks = m_registrationMarks->isChecked();
    input.orientation = static_cast<core::OrientationMode>(m_orientation->currentData().toInt());
    input.imagePixels = m_image.size();
    input.adjust = m_adjust;
    input.unit = m_unit;
    return input;
}

void MainWindow::updateLayout()
{
    ModePanel *panel = currentPanel();
    if (!panel)
        return;
    m_orientation->setItemText(0, panel->autoOrientationText());

    m_result = m_image.isNull() ? LayoutResult{} : panel->compute(currentInput());
    panel->adopt(m_result);

    const int sheets = m_result.layout.sheetCount();
    {
        const QSignalBlocker blocker(m_sheet);
        m_sheet->setRange(1, std::max(1, sheets));
    }
    m_sheet->setEnabled(sheets > 1);
    m_preview->setContent(m_result.layout, render::singleImage(m_previewImage));
    m_preview->setSheet(m_sheet->value() - 1);
    m_summary->setText(m_result.summary);

    const bool ready = !m_image.isNull() && sheets > 0;
    if (m_exportAction) {
        m_exportAction->setEnabled(ready);
        m_printAction->setEnabled(ready);
    }
    for (QAction *action : m_imageActions)
        action->setEnabled(!m_image.isNull());
}

void MainWindow::exportPdf()
{
    const QFileInfo source(m_imagePath);
    const QString suggested = source.dir().filePath(source.completeBaseName() + u'-'
                                                    + currentPanel()->key() + ".pdf");
    QString path = QFileDialog::getSaveFileName(this, tr("Export PDF"), suggested,
                                                tr("PDF documents (*.pdf)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        path += QStringLiteral(".pdf");

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const bool ok = render::exportPdf(path, m_result.layout, render::singleImage(m_image), &error);
    QApplication::restoreOverrideCursor();

    if (ok)
        statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(path)),
                                 kStatusTimeoutMs);
    else
        QMessageBox::warning(this, tr("Export PDF"), error);
}

void MainWindow::print()
{
    LayoutInput input = currentInput();

    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(QFileInfo(m_imagePath).completeBaseName());
    printer.setPageSize(QPageSize(input.paperSize, QPageSize::Point, QString(),
                                  QPageSize::FuzzyMatch));
    QPrintDialog dialog(&printer, this);
    dialog.setOptions(QAbstractPrintDialog::PrintToFile | QAbstractPrintDialog::PrintShowPageSize);
    if (dialog.exec() != QDialog::Accepted)
        return;

    // The dialog may have changed the paper, and the printer cannot print to the
    // edge: lay out again with its page size and at least its hardware margins.
    QPageLayout pageLayout = printer.pageLayout();
    pageLayout.setUnits(QPageLayout::Point);
    const QMarginsF hardware = pageLayout.minimumMargins();
    const double margin = std::max({input.margins.left(), hardware.left(), hardware.top(),
                                    hardware.right(), hardware.bottom()});
    input.paperSize = pageLayout.pageSize().size(QPageSize::Point);
    input.margins = QMarginsF(margin, margin, margin, margin);
    const LayoutResult result = currentPanel()->compute(input);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const bool ok =
        render::renderLayout(printer, result.layout, render::singleImage(m_image), &error);
    QApplication::restoreOverrideCursor();

    if (ok)
        statusBar()->showMessage(
            tr("Sent %n sheet(s) to the printer.", nullptr, result.layout.sheetCount()),
            kStatusTimeoutMs);
    else
        QMessageBox::warning(this, tr("Print"), error);
}

void MainWindow::about()
{
    QMessageBox::about(
        this, tr("About BleedBuddy"),
        tr("<h3>BleedBuddy %1</h3>"
           "<p>Print layout studio for posters, photos, bleeds and contact sheets.</p>"
           "<p>Copyright © 2026 Miloslav Brada</p>"
           "<p>This program is free software: you can redistribute it and/or modify it "
           "under the terms of the GNU General Public License as published by the Free "
           "Software Foundation, either version 3 of the License, or (at your option) any "
           "later version.</p>"
           "<p>It comes with ABSOLUTELY NO WARRANTY. See the "
           "<a href=\"https://www.gnu.org/licenses/gpl-3.0.html\">GNU General Public "
           "License</a> for details.</p>")
            .arg(QStringLiteral(BLEEDBUDDY_VERSION)));
}

} // namespace bb::app
