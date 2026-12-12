// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/batchdialog.h"

#include "app/printing.h"
#include "render/imageio.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPageLayout>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <utility>

namespace pk::app {
namespace {

QString modeName(core::LayoutMode mode)
{
    switch (mode) {
    case core::LayoutMode::Poster:
        return BatchDialog::tr("poster");
    case core::LayoutMode::Photo:
        return BatchDialog::tr("photo");
    case core::LayoutMode::Grid:
        return BatchDialog::tr("grid");
    case core::LayoutMode::Contact:
        return BatchDialog::tr("contact sheet");
    }
    return {};
}

// A line edit with a "…" button beside it, in one form row.
QWidget *withBrowseButton(QLineEdit *edit, const QString &objectName, QToolButton **button)
{
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(edit, 1);
    *button = new QToolButton;
    (*button)->setObjectName(objectName);
    (*button)->setText(QStringLiteral("…"));
    layout->addWidget(*button);
    return row;
}

QString counted(int count, const QString &one, const QString &many)
{
    return count == 1 ? one : many.arg(count);
}

} // namespace

BatchDialog::BatchDialog(std::vector<batch::BatchImage> images, const core::LayoutPreset &current,
                         const batch::PresetStore &store, QWidget *parent)
    : QDialog(parent)
    , m_images(std::move(images))
    , m_stop(std::make_shared<std::atomic_bool>(false))
{
    setWindowTitle(tr("Batch"));
    const QString folder =
        m_images.empty() ? QDir::homePath() : QFileInfo(m_images.front().path).absolutePath();
    const QSettings settings;

    m_preset = new QComboBox;
    m_preset->setObjectName(QStringLiteral("batchPreset"));
    m_presets.push_back(current);
    m_preset->addItem(tr("Current settings (%1)").arg(modeName(current.mode)));
    for (const batch::StoredPreset &stored : store.presets()) {
        m_presets.push_back(stored.preset);
        m_preset->addItem(stored.preset.name);
    }

    m_output = new QComboBox;
    m_output->setObjectName(QStringLiteral("batchOutput"));
    m_output->addItem(tr("PDF files in a folder"), static_cast<int>(batch::BatchOutput::PdfFiles));
    m_output->addItem(tr("One PDF"), static_cast<int>(batch::BatchOutput::CombinedPdf));
    m_output->addItem(tr("Printer"), static_cast<int>(batch::BatchOutput::Printer));
    m_output->setToolTip(tr("Posters and photos make a PDF for each image; a grid or a "
                            "contact sheet makes one for all of them."));

    m_folder = new QLineEdit(settings.value(QStringLiteral("batch/folder"), folder).toString());
    m_folder->setObjectName(QStringLiteral("batchFolder"));
    QToolButton *folderButton = nullptr;
    m_folderRow = withBrowseButton(m_folder, QStringLiteral("chooseBatchFolder"), &folderButton);

    m_template = new QLineEdit(settings
                                   .value(QStringLiteral("batch/template"),
                                          QString::fromLatin1(batch::kDefaultNameTemplate))
                                   .toString());
    m_template->setObjectName(QStringLiteral("batchTemplate"));
    m_template->setToolTip(tr("{name}: the image's file name; {folder}: its folder; {mode}: "
                              "poster, photo, grid or contact; {preset}: the preset; {n}: the "
                              "image's number."));

    m_file = new QLineEdit(QDir(folder).filePath(QDir(folder).dirName() + QStringLiteral(".pdf")));
    m_file->setObjectName(QStringLiteral("batchFile"));
    QToolButton *fileButton = nullptr;
    m_fileRow = withBrowseButton(m_file, QStringLiteral("chooseBatchFile"), &fileButton);

    m_form = new QFormLayout;
    m_form->addRow(tr("Images:"),
                   new QLabel(counted(static_cast<int>(m_images.size()),
                                      tr("1 image from the list"),
                                      tr("%1 images from the list"))));
    m_form->addRow(tr("Preset:"), m_preset);
    m_form->addRow(tr("Output:"), m_output);
    m_form->addRow(tr("Folder:"), m_folderRow);
    m_form->addRow(tr("File names:"), m_template);
    m_form->addRow(tr("File:"), m_fileRow);

    m_progress = new QProgressBar;
    m_progress->setObjectName(QStringLiteral("batchProgress"));
    m_progress->setTextVisible(false);
    m_progress->hide();
    m_status = new QLabel;
    m_status->setObjectName(QStringLiteral("batchStatus"));
    m_status->setWordWrap(true);
    m_reportView = new QPlainTextEdit;
    m_reportView->setObjectName(QStringLiteral("batchReport"));
    m_reportView->setReadOnly(true);
    m_reportView->setMinimumHeight(m_reportView->fontMetrics().lineSpacing() * 8);
    m_reportView->hide();

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    m_start = m_buttons->addButton(tr("Start"), QDialogButtonBox::ActionRole);
    m_start->setObjectName(QStringLiteral("startBatch"));
    m_start->setDefault(true);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(m_form);
    layout->addWidget(m_progress);
    layout->addWidget(m_status);
    layout->addWidget(m_reportView, 1);
    layout->addWidget(m_buttons);
    resize(520, sizeHint().height());

    connect(m_output, &QComboBox::currentIndexChanged, this, &BatchDialog::updateControls);
    connect(folderButton, &QToolButton::clicked, this, &BatchDialog::chooseFolder);
    connect(fileButton, &QToolButton::clicked, this, &BatchDialog::chooseFile);
    connect(m_start, &QPushButton::clicked, this, &BatchDialog::start);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &BatchDialog::reject);
    connect(&m_watcher, &QFutureWatcher<batch::BatchReport>::progressValueChanged, this,
            &BatchDialog::showProgress);
    connect(&m_watcher, &QFutureWatcher<batch::BatchReport>::finished, this,
            &BatchDialog::finish);
    updateControls();
}

BatchDialog::~BatchDialog()
{
    m_stop->store(true);
    m_watcher.waitForFinished();
}

batch::BatchSpec BatchDialog::spec() const
{
    batch::BatchSpec spec;
    spec.preset = m_presets[static_cast<size_t>(std::max(0, m_preset->currentIndex()))];
    spec.images = m_images;
    spec.output = static_cast<batch::BatchOutput>(m_output->currentData().toInt());
    spec.nameTemplate = m_template->text();
    if (spec.output == batch::BatchOutput::CombinedPdf) {
        spec.target = m_file->text().trimmed();
        if (!spec.target.isEmpty() && !spec.target.endsWith(u".pdf", Qt::CaseInsensitive))
            spec.target += QStringLiteral(".pdf");
    } else if (spec.output == batch::BatchOutput::PdfFiles) {
        spec.target = m_folder->text().trimmed();
    }
    return spec;
}

bool BatchDialog::isRunning() const
{
    return m_watcher.isRunning();
}

void BatchDialog::start()
{
    if (isRunning() || m_images.empty())
        return;
    m_running = spec();
    if (m_running.output == batch::BatchOutput::Printer) {
        m_printer = std::make_unique<QPrinter>(QPrinter::HighResolution);
        m_printer->setDocName(tr("Prokrustes batch"));
        m_printer->setPageSize(QPageSize(m_running.preset.paperSize, QPageSize::Point, QString(),
                                         QPageSize::FuzzyMatch));
        const core::GridSettings &grid = m_running.preset.grid;
        if (m_running.preset.mode == core::LayoutMode::Grid && grid.backs.isOn())
            printBothSides(*m_printer, grid.backs.flip);
        QPrintDialog dialog(m_printer.get(), this);
        dialog.setOptions(QAbstractPrintDialog::PrintToFile
                          | QAbstractPrintDialog::PrintShowPageSize);
        if (dialog.exec() != QDialog::Accepted) {
            m_printer.reset();
            return;
        }
        // The paper as the printer has it, and at least its hardware margins.
        QPageLayout pageLayout = m_printer->pageLayout();
        pageLayout.setUnits(QPageLayout::Point);
        const QMarginsF hardware = pageLayout.minimumMargins();
        core::LayoutPreset &preset = m_running.preset;
        preset.paperSize = pageLayout.pageSize().size(QPageSize::Point);
        preset.margins = QMarginsF(std::max(preset.margins.left(), hardware.left()),
                                   std::max(preset.margins.top(), hardware.top()),
                                   std::max(preset.margins.right(), hardware.right()),
                                   std::max(preset.margins.bottom(), hardware.bottom()));
    }
    QSettings settings;
    settings.setValue(QStringLiteral("batch/folder"), m_folder->text().trimmed());
    settings.setValue(QStringLiteral("batch/template"), m_template->text());

    m_stop->store(false);
    m_report = {};
    m_progress->setRange(0, static_cast<int>(m_running.images.size()) + 1);
    m_progress->setValue(0);
    m_progress->show();
    m_reportView->hide();
    m_status->setText(tr("Starting…"));

    // Progress reports only ever grow, so "working on image k" is k + 1 and the end is
    // the number of images + 1.
    const batch::BatchSpec spec = m_running;
    const std::shared_ptr<std::atomic_bool> stop = m_stop;
    QPrinter *printer = m_printer.get();
    m_watcher.setFuture(QtConcurrent::run(
        [spec, stop, printer](QPromise<batch::BatchReport> &promise) {
            promise.setProgressRange(0, static_cast<int>(spec.images.size()) + 1);
            batch::BatchCallbacks callbacks;
            callbacks.progress = [&promise](int done, int, const QString &current) {
                promise.setProgressValueAndText(done + 1, current);
            };
            callbacks.cancelled = [stop] { return stop->load(); };
            promise.addResult(batch::runBatch(spec, printer, callbacks));
        }));
    updateControls();
}

void BatchDialog::cancel()
{
    if (!isRunning())
        return;
    m_stop->store(true);
    m_status->setText(tr("Stopping after this sheet…"));
}

void BatchDialog::reject()
{
    if (isRunning()) {
        cancel();
        return;
    }
    QDialog::reject();
}

void BatchDialog::showProgress(int value)
{
    m_progress->setValue(value);
    const int total = static_cast<int>(m_running.images.size());
    const QString current = m_watcher.progressText();
    if (m_stop->load() || current.isEmpty())
        return;
    m_status->setText(tr("Image %1 of %2: %3")
                          .arg(std::min(value, total))
                          .arg(total)
                          .arg(QFileInfo(current).fileName()));
}

void BatchDialog::finish()
{
    m_printer.reset(); // the job went to the printer when the batch finished painting
    if (m_watcher.future().resultCount() > 0)
        m_report = m_watcher.result();
    if (!m_report.cancelled)
        m_progress->setValue(m_progress->maximum());

    const int problems = static_cast<int>(m_report.problems.size());
    if (m_report.cancelled)
        m_status->setText(tr("Stopped."));
    else if (problems > 0)
        m_status->setText(counted(problems, tr("Done, but 1 problem needs a look."),
                                  tr("Done, but %1 problems need a look.")));
    else if (!m_report.softImages.empty())
        m_status->setText(counted(static_cast<int>(m_report.softImages.size()),
                                  tr("Done; 1 image has a low resolution."),
                                  tr("Done; %1 images have a low resolution.")));
    else
        m_status->setText(tr("Done."));
    m_reportView->setPlainText(reportText());
    m_reportView->show();
    resize(width(), std::max(height(), sizeHint().height()));
    updateControls();
    emit batchFinished();
}

QString BatchDialog::reportText() const
{
    const batch::BatchReport &report = m_report;
    QStringList lines;
    const QString sheets = counted(report.sheets, tr("1 sheet"), tr("%1 sheets"));
    const QString images = counted(report.images, tr("1 image"), tr("%1 images"));
    if (m_running.output == batch::BatchOutput::Printer) {
        lines << tr("Sent %1 of %2 to the printer.").arg(sheets, images);
    } else {
        lines << counted(static_cast<int>(report.outputs.size()), tr("Wrote 1 PDF"),
                         tr("Wrote %1 PDFs"))
                     + tr(" with %1 of %2:").arg(sheets, images);
        for (const QString &output : report.outputs)
            lines << QStringLiteral("  ") + QDir::toNativeSeparators(output);
    }
    if (report.cancelled)
        lines << tr("Stopped before the end.");
    const auto list = [&lines](const QString &heading,
                               const std::vector<batch::BatchProblem> &entries) {
        if (entries.empty())
            return;
        lines << QString() << heading;
        for (const batch::BatchProblem &entry : entries) {
            const QString what = entry.path.isEmpty()
                                     ? QString()
                                     : render::sourceName(entry.path) + QStringLiteral(": ");
            lines << QStringLiteral("  ") + what + entry.message;
        }
    };
    list(tr("Not printed:"), report.problems);
    list(tr("Low resolution:"), report.softImages);
    return lines.join(u'\n');
}

void BatchDialog::updateControls()
{
    const bool running = isRunning();
    const auto output = static_cast<batch::BatchOutput>(m_output->currentData().toInt());
    m_form->setRowVisible(m_folderRow, output == batch::BatchOutput::PdfFiles);
    m_form->setRowVisible(m_template, output == batch::BatchOutput::PdfFiles);
    m_form->setRowVisible(m_fileRow, output == batch::BatchOutput::CombinedPdf);
    for (QWidget *widget : {static_cast<QWidget *>(m_preset), static_cast<QWidget *>(m_output),
                            m_folderRow, static_cast<QWidget *>(m_template), m_fileRow}) {
        widget->setEnabled(!running);
    }
    m_start->setEnabled(!running && !m_images.empty());
    m_buttons->button(QDialogButtonBox::Close)->setText(running ? tr("Stop") : tr("Close"));
}

void BatchDialog::chooseFolder()
{
    const QString folder =
        QFileDialog::getExistingDirectory(this, tr("Folder for the PDF Files"), m_folder->text());
    if (!folder.isEmpty())
        m_folder->setText(QDir::toNativeSeparators(folder));
}

void BatchDialog::chooseFile()
{
    const QString file = QFileDialog::getSaveFileName(this, tr("PDF for All Sheets"),
                                                      m_file->text(), tr("PDF documents (*.pdf)"));
    if (!file.isEmpty())
        m_file->setText(QDir::toNativeSeparators(file));
}

} // namespace pk::app
