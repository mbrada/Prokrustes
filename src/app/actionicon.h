// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QIcon>
#include <QString>

namespace bb::app {

// The icon of a menu or toolbar action, from src/app/icons/actions/<name>.svg. Its lines
// take the text colour of the palette when they are drawn, so they suit a dark palette as
// well as a light one; its accents keep the colours of the application icon. The icons come
// with the program: Windows and many Linux desktops have no icon theme to ask.
QIcon actionIcon(const QString &name);

} // namespace bb::app
