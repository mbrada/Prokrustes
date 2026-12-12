// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"

#include <QImage>

namespace bb::render {

// `image` with `tones` (core::toneLevel()) applied to each colour channel, or `image`
// itself when they change nothing. A CMYK image changes in the light its inks leave, a grey
// one in its one channel; any other comes back as 32-bit RGB, its alpha untouched.
QImage withTones(const QImage &image, const core::ImageTones &tones);

} // namespace bb::render
