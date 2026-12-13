// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "batch/batch.h"
#include "batch/presetstore.h"
#include "core/preset.h"

#include <QDialog>
#include <QFutureWatcher>

#include <atomic>
#include <memory>
#include <vector>

class QComboBox;
class QDialogButtonBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPrinter;
class QProgressBar;
class QPushButton;

namespace pk::app {

// Applies one preset to every image of the list in the background: PDF files in a
// folder, one PDF, or the printer. Shows the progress, can stop, and lists at the end
// what was written and which files could not be printed.
class BatchDialog : public QDialog
{
    Q_OBJECT

public:
    // `current` stands for the settings on screen, offered before the named presets.
    BatchDialog(std::vector<batch::BatchImage> images, const core::LayoutPreset &current,
                const batch::PresetStore &store, QWidget *parent = nullptr);
    ~BatchDialog() override;

    // The batch the controls describe.
    batch::BatchSpec spec() const;
    // The data file of the window's job, whose rows are the pieces of photos and grids.
    void setDataFile(const QString &path) { m_dataPath = path; }

    // Starts the batch; for the printer it asks which one first. Returns at once.
    void start();
    // Asks a running batch to stop after the sheet it is on.
    void cancel();
    bool isRunning() const;
    const batch::BatchReport &report() const { return m_report; }

    // Closes the dialog, or while a batch runs, stops it.
    void reject() override;

signals:
    void batchFinished();

private:
    void updateControls();
    void chooseFolder();
    void chooseFile();
    void showProgress(int value);
    void finish();
    QString reportText() const;

    std::vector<batch::BatchImage> m_images;
    std::vector<core::LayoutPreset> m_presets; // in the order of m_preset
    QComboBox *m_preset = nullptr;
    QComboBox *m_output = nullptr;
    QFormLayout *m_form = nullptr;
    QWidget *m_folderRow = nullptr;
    QLineEdit *m_folder = nullptr;
    QLineEdit *m_template = nullptr;
    QWidget *m_fileRow = nullptr;
    QLineEdit *m_file = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_status = nullptr;
    QPlainTextEdit *m_reportView = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
    QPushButton *m_start = nullptr;

    QFutureWatcher<batch::BatchReport> m_watcher;
    std::shared_ptr<std::atomic_bool> m_stop;
    std::unique_ptr<QPrinter> m_printer; // painted on by the batch while it runs
    batch::BatchSpec m_running;
    QString m_dataPath;
    batch::BatchReport m_report;
};

} // namespace pk::app
