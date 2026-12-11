// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/mainwindow.h"

#include "app/imagefiledialog.h"
#include "app/pagepreview.h"
#include "core/paper.h"
#include "core/units.h"
#include "render/imageio.h"
#include "render/sheet_renderer.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QIcon>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPrintDialog>
#include <QPrinter>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QToolBar>

#include <algorithm>

namespace bb::app {
namespace {

constexpr double kDefaultPosterWidthMm = 841.0; // A0
constexpr int kDefaultSheetsAcross = 3;
constexpr int kDefaultSheetsDown = 3;
constexpr int kMaxSheetsPerDirection = 50;
constexpr double kDefaultOverlapMm = 10.0;
constexpr double kDefaultMarginMm = 10.0;
constexpr double kLowResolutionDpi = 100.0;
constexpr int kStatusTimeoutMs = 5000;

QDoubleSpinBox *createLengthBox(const QString &name, double minimum, double maximum,
                                double value)
{
    auto *box = new QDoubleSpinBox;
    box->setObjectName(name);
    box->setRange(minimum, maximum);
    box->setDecimals(1);
    box->setSuffix(QStringLiteral(" mm"));
    box->setValue(value);
    box->setKeyboardTracking(false);
    return box;
}

// 0 shows as "any": that direction is not limited.
QSpinBox *createSheetCountBox(const QString &name, int value)
{
    auto *box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(0, kMaxSheetsPerDirection);
    box->setSpecialValueText(MainWindow::tr("any"));
    box->setValue(value);
    box->setKeyboardTracking(false);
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

    auto *splitter = new QSplitter;
    splitter->addWidget(createSettingsPanel());
    m_preview = new PagePreview;
    splitter->addWidget(m_preview);
    splitter->setStretchFactor(1, 1);
    splitter->setCollapsible(1, false);
    setCentralWidget(splitter);

    createActions();
    updatePlan();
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

    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));
    QAction *aboutAction =
        helpMenu->addAction(QIcon::fromTheme(QIcon::ThemeIcon::HelpAbout), tr("&About BleedBuddy"));
    connect(aboutAction, &QAction::triggered, this, &MainWindow::about);

    toolBar->addAction(open);
    toolBar->addAction(m_exportAction);
    toolBar->addAction(m_printAction);
}

QWidget *MainWindow::createSettingsPanel()
{
    auto *panel = new QWidget;
    m_form = new QFormLayout(panel);

    m_paper = new QComboBox;
    for (const core::PaperFormat &format : core::paperFormats()) {
        m_paper->addItem(tr("%1 (%2 × %3 mm)")
                             .arg(QString::fromLatin1(format.key))
                             .arg(format.widthMm)
                             .arg(format.heightMm),
                         QString::fromLatin1(format.key));
    }
    m_paper->setCurrentIndex(m_paper->findData(QStringLiteral("A4")));

    m_orientation = new QComboBox;
    m_orientation->addItem(tr("Automatic (fewest sheets)"),
                           static_cast<int>(core::OrientationMode::Auto));
    m_orientation->addItem(tr("Portrait"), static_cast<int>(core::OrientationMode::Portrait));
    m_orientation->addItem(tr("Landscape"), static_cast<int>(core::OrientationMode::Landscape));

    m_sizeMode = new QComboBox;
    m_sizeMode->setObjectName(QStringLiteral("sizeMode"));
    m_sizeMode->addItem(tr("Poster width"), static_cast<int>(SizeMode::PosterWidth));
    m_sizeMode->addItem(tr("Fit to sheets"), static_cast<int>(SizeMode::FitToSheets));
    m_sizeMode->setToolTip(tr("“Fit to sheets” makes the poster as large as fits on the "
                              "given number of sheets, without a half-empty last row."));

    m_posterWidth =
        createLengthBox(QStringLiteral("posterWidth"), 10.0, 100000.0, kDefaultPosterWidthMm);
    m_sheetsAcross = createSheetCountBox(QStringLiteral("sheetsAcross"), kDefaultSheetsAcross);
    m_sheetsDown = createSheetCountBox(QStringLiteral("sheetsDown"), kDefaultSheetsDown);
    m_overlap = createLengthBox(QStringLiteral("overlap"), 0.0, 200.0, kDefaultOverlapMm);
    m_margin = createLengthBox(QStringLiteral("margin"), 0.0, 100.0, kDefaultMarginMm);

    m_sheet = new QSpinBox;
    m_sheet->setRange(1, 1);

    m_summary = new QLabel;
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::PlainText);
    m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_form->addRow(tr("Paper:"), m_paper);
    m_form->addRow(tr("Orientation:"), m_orientation);
    m_form->addRow(tr("Size:"), m_sizeMode);
    m_form->addRow(tr("Poster width:"), m_posterWidth);
    m_form->addRow(tr("Sheets across:"), m_sheetsAcross);
    m_form->addRow(tr("Sheets down:"), m_sheetsDown);
    m_form->addRow(tr("Overlap:"), m_overlap);
    m_form->addRow(tr("Margin:"), m_margin);
    m_form->addRow(tr("Sheet:"), m_sheet);
    m_form->addRow(m_summary);
    updateSizeControls();

    connect(m_paper, &QComboBox::currentIndexChanged, this, &MainWindow::updatePlan);
    connect(m_orientation, &QComboBox::currentIndexChanged, this, &MainWindow::updatePlan);
    connect(m_sizeMode, &QComboBox::currentIndexChanged, this, [this] {
        updateSizeControls();
        updatePlan();
    });
    for (QDoubleSpinBox *box : {m_posterWidth, m_overlap, m_margin})
        connect(box, &QDoubleSpinBox::valueChanged, this, &MainWindow::updatePlan);
    for (QSpinBox *box : {m_sheetsAcross, m_sheetsDown})
        connect(box, &QSpinBox::valueChanged, this, &MainWindow::updatePlan);
    connect(m_sheet, &QSpinBox::valueChanged, this,
            [this](int value) { m_preview->setSheet(value - 1); });

    return panel;
}

MainWindow::SizeMode MainWindow::sizeMode() const
{
    return static_cast<SizeMode>(m_sizeMode->currentData().toInt());
}

void MainWindow::updateSizeControls()
{
    const bool fit = sizeMode() == SizeMode::FitToSheets;
    m_form->setRowVisible(m_posterWidth, !fit);
    m_form->setRowVisible(m_sheetsAcross, fit);
    m_form->setRowVisible(m_sheetsDown, fit);
    m_orientation->setItemText(0, fit ? tr("Automatic (largest poster)")
                                      : tr("Automatic (fewest sheets)"));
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
    setWindowTitle(tr("%1 — BleedBuddy").arg(QFileInfo(path).fileName()));
    updatePlan();
    return true;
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

core::PosterSpec MainWindow::currentSpec() const
{
    core::PosterSpec spec;
    const double widthPt = core::mmToPt(m_posterWidth->value());
    spec.posterSize = QSizeF(widthPt, widthPt * m_image.height() / m_image.width());
    if (const core::PaperFormat *paper = core::findPaperFormat(m_paper->currentData().toString()))
        spec.paperSize = paper->sizePt();
    const double margin = core::mmToPt(m_margin->value());
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.overlap = core::mmToPt(m_overlap->value());
    spec.orientation = static_cast<core::OrientationMode>(m_orientation->currentData().toInt());
    return spec;
}

core::PosterPlan MainWindow::computePlan(const core::PosterSpec &spec) const
{
    if (sizeMode() == SizeMode::FitToSheets) {
        const double aspectRatio = static_cast<double>(m_image.width()) / m_image.height();
        return core::planPosterToFit(spec, aspectRatio, m_sheetsAcross->value(),
                                     m_sheetsDown->value());
    }
    return core::planPoster(spec);
}

void MainWindow::updatePlan()
{
    m_plan = m_image.isNull() ? core::PosterPlan{} : computePlan(currentSpec());

    // Keep the width box in step, so switching back to "Poster width" keeps the size.
    if (sizeMode() == SizeMode::FitToSheets && m_plan.isValid()) {
        const QSignalBlocker blocker(m_posterWidth);
        m_posterWidth->setValue(core::ptToMm(m_plan.posterSize.width()));
    }

    const int sheets = m_plan.isValid() ? m_plan.sheetCount() : 0;
    {
        const QSignalBlocker blocker(m_sheet);
        m_sheet->setRange(1, std::max(1, sheets));
    }
    m_sheet->setEnabled(sheets > 1);
    m_preview->setContent(core::posterLayout(m_plan), render::singleImage(m_previewImage));
    m_preview->setSheet(m_sheet->value() - 1);

    const bool ready = !m_image.isNull() && sheets > 0;
    m_exportAction->setEnabled(ready);
    m_printAction->setEnabled(ready);
    updateSummary();
}

void MainWindow::updateSummary()
{
    if (m_image.isNull()) {
        m_summary->clear();
        return;
    }
    if (!m_plan.isValid()) {
        m_summary->setText(m_plan.error);
        return;
    }
    const double dpi =
        m_image.width() / (m_plan.posterSize.width() / core::kPointsPerInch);
    QString text = tr("Poster %1 × %2 mm\n%3 × %4 = %5 sheets, %6\nImage %7 × %8 px, %9 dpi")
                       .arg(core::ptToMm(m_plan.posterSize.width()), 0, 'f', 0)
                       .arg(core::ptToMm(m_plan.posterSize.height()), 0, 'f', 0)
                       .arg(m_plan.columns)
                       .arg(m_plan.rows)
                       .arg(m_plan.sheetCount())
                       .arg(m_plan.orientation == core::Orientation::Portrait ? tr("portrait")
                                                                              : tr("landscape"))
                       .arg(m_image.width())
                       .arg(m_image.height())
                       .arg(dpi, 0, 'f', 0);
    if (dpi < kLowResolutionDpi)
        text += tr("\nLow resolution: the print will look soft.");

    const QString fitHint = sizeMode() == SizeMode::PosterWidth
                                ? tr(" “Fit to sheets” avoids that.")
                                : QString();
    if (m_plan.lastColumnUsage() < core::kThinStripUsage) {
        const auto &tile = m_plan.tiles[static_cast<size_t>(m_plan.columns - 1)];
        text += tr("\nThe last column is only %1 mm wide.%2")
                    .arg(core::ptToMm(tile.source.width()), 0, 'f', 0)
                    .arg(fitHint);
    }
    if (m_plan.lastRowUsage() < core::kThinStripUsage) {
        text += tr("\nThe last row is only %1 mm tall.%2")
                    .arg(core::ptToMm(m_plan.tiles.back().source.height()), 0, 'f', 0)
                    .arg(fitHint);
    }
    m_summary->setText(text);
}

void MainWindow::exportPdf()
{
    const QFileInfo source(m_imagePath);
    const QString suggested = source.dir().filePath(source.completeBaseName() + "-poster.pdf");
    QString path = QFileDialog::getSaveFileName(this, tr("Export PDF"), suggested,
                                                tr("PDF documents (*.pdf)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        path += QStringLiteral(".pdf");

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const bool ok =
        render::exportPdf(path, core::posterLayout(m_plan), render::singleImage(m_image), &error);
    QApplication::restoreOverrideCursor();

    if (ok)
        statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(path)),
                                 kStatusTimeoutMs);
    else
        QMessageBox::warning(this, tr("Export PDF"), error);
}

void MainWindow::print()
{
    core::PosterSpec spec = currentSpec();

    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(QFileInfo(m_imagePath).completeBaseName());
    printer.setPageSize(QPageSize(spec.paperSize, QPageSize::Point, QString(),
                                  QPageSize::FuzzyMatch));
    QPrintDialog dialog(&printer, this);
    dialog.setOptions(QAbstractPrintDialog::PrintToFile | QAbstractPrintDialog::PrintShowPageSize);
    if (dialog.exec() != QDialog::Accepted)
        return;

    // The dialog may have changed the paper, and the printer cannot print to the
    // edge: re-plan with its page size and at least its hardware margins.
    QPageLayout layout = printer.pageLayout();
    layout.setUnits(QPageLayout::Point);
    const QMarginsF hardware = layout.minimumMargins();
    const double margin = std::max({spec.margins.left(), hardware.left(), hardware.top(),
                                    hardware.right(), hardware.bottom()});
    spec.paperSize = layout.pageSize().size(QPageSize::Point);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    const core::PosterPlan plan = computePlan(spec);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const bool ok = render::renderLayout(printer, core::posterLayout(plan),
                                         render::singleImage(m_image), &error);
    QApplication::restoreOverrideCursor();

    if (ok)
        statusBar()->showMessage(tr("Sent %1 sheets to the printer.").arg(plan.sheetCount()),
                                 kStatusTimeoutMs);
    else
        QMessageBox::warning(this, tr("Print"), error);
}

void MainWindow::about()
{
    QMessageBox::about(
        this, tr("About BleedBuddy"),
        tr("<h3>BleedBuddy %1</h3>"
           "<p>Print layout studio for posters, bleeds and contact sheets.</p>"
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
