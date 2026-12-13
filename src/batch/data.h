// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "batch/batch.h"
#include "core/datatable.h"
#include "core/fields.h"
#include "core/preset.h"

#include <QString>
#include <QStringList>

#include <memory>
#include <optional>
#include <vector>

namespace pk::batch {

// The table of a data file, a CSV file (core::parseCsv()); nullopt, with `error` set, when
// it cannot be read.
std::optional<core::DataTable> readDataTable(const QString &path, QString *error = nullptr);

// A data file as a layout of a preset takes it, the same for the window, the command line
// and batches.
struct JobData
{
    core::PieceData pieces;     // for core::presetLayout()
    QStringList picturePaths;   // the files of pieces.pictures, in order
    // Columns the preset's fields and picture column name that the table does not have.
    QStringList missingColumns;
    // Pictures the rows name that cannot be read, with the reason: those rows show the
    // layout's own picture instead.
    std::vector<BatchProblem> missingPictures;
};

// The pieces of `table`, read from the data file at `path`, for a layout of `preset` going
// to `output`: when the preset's fields name a picture column, each row's picture from it,
// a file relative to the data file's folder, read as layoutImage() reads images; an empty
// value leaves the row with the layout's own picture. A picture several rows name is read
// once.
JobData jobData(const QString &path, std::shared_ptr<const core::DataTable> table,
                const core::LayoutPreset &preset, BatchOutput output = BatchOutput::PdfFiles);

// readDataTable() and jobData() at once; nullopt, with `error` set, when the file cannot
// be read.
std::optional<JobData> readJobData(const QString &path, const core::LayoutPreset &preset,
                                   QString *error = nullptr,
                                   BatchOutput output = BatchOutput::PdfFiles);

} // namespace pk::batch
