// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "batch/batch.h"
#include "core/preset.h"

#include <QJsonObject>
#include <QString>

#include <optional>
#include <vector>

namespace bb::batch {

// A print job to come back to: the images with their turns and crops, and the preset.
struct Job
{
    core::LayoutPreset preset;
    std::vector<BatchImage> images; // absolute paths
};

inline constexpr int kJobVersion = 1;
inline constexpr char kJobSuffix[] = "bbjob";

// {"format": "bleedbuddy-job", "version": 1, "preset": {...}, "images": [{"path":
// "photos/a.jpg", "rotate": 90, "crop": {"left": 0.1, "top": 0, "width": 0.8, "height": 1}},
// {"path": "cards.pdf", "page": 2}]}.
// Paths are relative to `folder`, the job file's, with '/' between names, so the job
// moves with its photos; turns and crop appear only when they change something, the page
// of a PDF (from 1) only for a path that names one (render::splitSource()).
QJsonObject jobToJson(const Job &job, const QString &folder);

// A job as jobToJson() writes it, with relative paths taken from `folder`. nullopt, with
// `error` set, when the JSON is no job, comes from a newer version or has a bad value.
std::optional<Job> jobFromJson(const QJsonObject &json, const QString &folder,
                               QString *error = nullptr);

bool writeJobFile(const QString &path, const Job &job, QString *error = nullptr);
std::optional<Job> readJobFile(const QString &path, QString *error = nullptr);

} // namespace bb::batch
