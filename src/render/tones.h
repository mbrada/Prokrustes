// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"

#include <QImage>

namespace pk::render {

// `image` with `tones` applied: core::toneLevel() to each colour channel, then
// core::saturationMix() to the three of them; `image` itself when they change nothing. A
// CMYK image changes in the light its inks leave, its black left out of the saturation; a
// grey one in its one channel, which no saturation changes; any other comes back as 32-bit
// RGB, its alpha untouched.
QImage withTones(const QImage &image, const core::ImageTones &tones);

} // namespace pk::render
