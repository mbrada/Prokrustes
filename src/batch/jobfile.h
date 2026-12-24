// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "batch/batch.h"
#include "core/preset.h"

#include <QJsonObject>
#include <QString>

#include <optional>
#include <vector>

namespace pk::batch {

// A print job to come back to: the images with their adjustments, and the preset.
struct Job
{
    core::LayoutPreset preset;
    std::vector<BatchImage> images; // absolute paths
    QString dataPath; // absolute: a CSV file whose rows are the pieces; empty for none
};

// The newest format version this Prokrustes reads. Version 2 added rotations other than
// quarter turns and the tones, version 3 the data file, version 4 the saturation, a grid's
// placed cells (core::GridCells::Placed, as on a sheet of labels), the reduction of ink
// over the limit of a CMYK PDF (the preset's "reduceInk") and booklets bound at the right,
// folded more than once or with pages of their own size, version 5 mirrored images. A job
// is written as the lowest version that holds all it uses, so that older versions open it
// whenever they can: version 1, which version 0.1 opens, when it uses none of them.
inline constexpr int kJobVersion = 5;
inline constexpr char kJobSuffix[] = "pkjob";

// {"format": "prokrustes-job", "version": 5, "preset": {...}, "images": [{"path":
// "photos/a.jpg", "mirror": "horizontal", "rotate": 92.5,
// "crop": {"left": 0.1, "top": 0, "width": 0.8, "height": 1}, "brightness": 10,
// "contrast": -5, "gamma": 1.2, "saturation": 20}, {"path": "cards.pdf",
// "page": 2}]}.
// Paths are relative to `folder`, the job file's, with '/' between names, so the job moves
// with its photos. "mirror" is "horizontal", "vertical" or "both" (core::mirrorKey());
// "rotate" is clockwise degrees as shown, after the mirroring: the quarter turns and the
// straightening (core::rotationDegrees()). Mirroring, rotation, crop and tones appear only
// when they change something, the page of a PDF (from 1) only for a path that names one
// (render::splitSource()). A data file is "data": "names.csv", relative to `folder` too.
QJsonObject jobToJson(const Job &job, const QString &folder);

// A job as jobToJson() writes it, with relative paths taken from `folder`. nullopt, with
// `error` set, when the JSON is no job, comes from a newer version or has a bad value.
std::optional<Job> jobFromJson(const QJsonObject &json, const QString &folder,
                               QString *error = nullptr);

bool writeJobFile(const QString &path, const Job &job, QString *error = nullptr);
std::optional<Job> readJobFile(const QString &path, QString *error = nullptr);

} // namespace pk::batch
