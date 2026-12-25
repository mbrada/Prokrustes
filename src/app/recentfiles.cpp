// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/recentfiles.h"

#include "render/imageio.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace pk::app {
namespace {

#ifdef Q_OS_WIN
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

QString settingsKey(RecentKind kind)
{
    return kind == RecentKind::Jobs ? QStringLiteral("recent/jobs")
                                    : QStringLiteral("recent/images");
}

void store(RecentKind kind, const QStringList &files)
{
    QSettings settings;
    if (files.isEmpty())
        settings.remove(settingsKey(kind));
    else
        settings.setValue(settingsKey(kind), files);
}

} // namespace

QStringList recentFiles(RecentKind kind)
{
    return QSettings().value(settingsKey(kind)).toStringList().mid(0, kMaxRecentFiles);
}

void rememberFiles(RecentKind kind, const QStringList &paths)
{
    QStringList files;
    const auto add = [&files](const QString &file) {
        if (files.size() < kMaxRecentFiles && !files.contains(file, kPathCase))
            files << file;
    };
    for (const QString &path : paths) {
        if (files.size() == kMaxRecentFiles)
            break; // no need to look at the rest of a large folder
        const QFileInfo info(kind == RecentKind::Images ? render::splitSource(path).file : path);
        if (info.isFile())
            add(QDir::cleanPath(info.absoluteFilePath()));
    }
    if (files.isEmpty())
        return;
    for (const QString &file : recentFiles(kind))
        add(file);
    store(kind, files);
}

void forgetFile(RecentKind kind, const QString &path)
{
    QStringList files = recentFiles(kind);
    if (files.removeAll(path) > 0)
        store(kind, files);
}

void clearRecentFiles()
{
    store(RecentKind::Images, {});
    store(RecentKind::Jobs, {});
}

} // namespace pk::app
