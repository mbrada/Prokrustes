// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QIcon>
#include <QString>

namespace bb::app {

// The reverse-DNS name of the desktop file, the icon and the AppStream metadata
// (packaging/linux); Wayland compositors find the icon and the name through it.
QString applicationId();

// The BleedBuddy icon at every size it is drawn at, 16 to 512 px (src/app/icons).
QIcon applicationIcon();

} // namespace bb::app
