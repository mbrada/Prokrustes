#include "app/mainwindow.h"

#include "app/pagepreview.h"
#include "core/paper.h"
#include "core/units.h"
#include "render/imageio.h"
#include "render/poster_renderer.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QIcon>
#include <QImageReader>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPrintDialog>
#include <QPrinter>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QToolBar>

#include <algorithm>

namespace bb::app {
namespace {

constexpr double kDefaultPosterWidthMm = 841.0; // A0
constexpr double kDefaultOverlapMm = 10.0;
constexpr double kDefaultMarginMm = 10.0;
constexpr double kLowResolutionDpi = 100.0;
constexpr int kStatusTimeoutMs = 5000;

QDoubleSpinBox *createLengthBox(double minimum, double maximum, double value)
{
    auto *box = new QDoubleSpinBox;
    box->setRange(minimum, maximum);
    box->setDecimals(1);
    box->setSuffix(QStringLiteral(" mm"));
    box->setValue(value);
    box->setKeyboardTracking(false);
    return box;
}

QString imageFileFilter()
{
    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        patterns << QStringLiteral("*.") + QString::fromLatin1(format);
    return MainWindow::tr("Images (%1)").arg(patterns.join(u' '));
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
    auto *form = new QFormLayout(panel);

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

    m_posterWidth = createLengthBox(10.0, 100000.0, kDefaultPosterWidthMm);
    m_overlap = createLengthBox(0.0, 200.0, kDefaultOverlapMm);
    m_margin = createLengthBox(0.0, 100.0, kDefaultMarginMm);

    m_sheet = new QSpinBox;
    m_sheet->setRange(1, 1);

    m_summary = new QLabel;
    m_summary->setWordWrap(true);
    m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);

    form->addRow(tr("Paper:"), m_paper);
    form->addRow(tr("Orientation:"), m_orientation);
    form->addRow(tr("Poster width:"), m_posterWidth);
    form->addRow(tr("Overlap:"), m_overlap);
    form->addRow(tr("Margin:"), m_margin);
    form->addRow(tr("Sheet:"), m_sheet);
    form->addRow(m_summary);

    connect(m_paper, &QComboBox::currentIndexChanged, this, &MainWindow::updatePlan);
    connect(m_orientation, &QComboBox::currentIndexChanged, this, &MainWindow::updatePlan);
    for (QDoubleSpinBox *box : {m_posterWidth, m_overlap, m_margin})
        connect(box, &QDoubleSpinBox::valueChanged, this, &MainWindow::updatePlan);
    connect(m_sheet, &QSpinBox::valueChanged, this,
            [this](int value) { m_preview->setSheet(value - 1); });

    return panel;
}

bool MainWindow::openImage(const QString &path, QString *error)
{
    QImage image = render::loadImage(path, error);
    if (image.isNull())
        return false;

    m_image = std::move(image);
    m_previewImage = render::makePreviewImage(m_image);
    m_imagePath = path;
    setWindowTitle(tr("%1 — BleedBuddy").arg(QFileInfo(path).fileName()));
    updatePlan();
    return true;
}

void MainWindow::openImageDialog()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Open Image"), QString(),
                                                      imageFileFilter());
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

void MainWindow::updatePlan()
{
    m_plan = m_image.isNull() ? core::PosterPlan{} : core::planPoster(currentSpec());

    const int sheets = m_plan.isValid() ? m_plan.sheetCount() : 0;
    {
        const QSignalBlocker blocker(m_sheet);
        m_sheet->setRange(1, std::max(1, sheets));
    }
    m_sheet->setEnabled(sheets > 1);
    m_preview->setContent(m_previewImage, m_plan);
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
    const bool ok = render::exportPosterPdf(path, m_image, m_plan, {}, &error);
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
    const core::PosterPlan plan = core::planPoster(spec);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const bool ok = render::renderPoster(printer, m_image, plan, {}, &error);
    QApplication::restoreOverrideCursor();

    if (ok)
        statusBar()->showMessage(tr("Sent %1 sheets to the printer.").arg(plan.sheetCount()),
                                 kStatusTimeoutMs);
    else
        QMessageBox::warning(this, tr("Print"), error);
}

void MainWindow::about()
{
    QMessageBox::about(this, tr("About BleedBuddy"),
                       tr("<h3>BleedBuddy %1</h3>"
                          "<p>Print layout studio for posters, bleeds and contact sheets.</p>")
                           .arg(QStringLiteral(BLEEDBUDDY_VERSION)));
}

} // namespace bb::app
