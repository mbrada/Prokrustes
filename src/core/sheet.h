// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QMarginsF>
#include <QRectF>
#include <QSizeF>
#include <QString>

namespace bb::core {

enum class Orientation { Portrait, Landscape };
enum class OrientationMode { Auto, Portrait, Landscape };

// The paper turned upright: width no larger than height.
QSizeF portraitSize(QSizeF paper);

// Upright paper turned to the orientation.
QSizeF orientedSize(QSizeF portraitPaper, Orientation orientation);

// The part of a sheet inside its margins.
QRectF printableArea(QSizeF sheet, const QMarginsF &margins);

// An error when the paper size is not positive or a margin is negative; empty otherwise.
QString checkSheet(QSizeF paper, const QMarginsF &margins);

} // namespace bb::core
