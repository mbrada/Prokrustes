// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>

namespace pk::app {

// The files opened last, kept in the settings file at once, so that every window sees
// them. Images and jobs have a list each: a folder of photos does not push the jobs out.
enum class RecentKind { Images, Jobs };

// How many files each list keeps.
constexpr int kMaxRecentFiles = 10;

// The files opened last, the latest first, as absolute paths.
QStringList recentFiles(RecentKind kind);
// Puts `paths` before the others, in their order. A page of a PDF stands for its file;
// files that do not exist are left out.
void rememberFiles(RecentKind kind, const QStringList &paths);
void forgetFile(RecentKind kind, const QString &path);
void clearRecentFiles();

} // namespace pk::app
