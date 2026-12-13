// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "core/ink.h"
#include "render/colour.h"

#include <QImage>
#include <QString>

// Measuring the ink of CMYK pictures for the check of core/ink.h; see
// docs/adr/0003-colour-management.md.
namespace pk::render {

// CMYK pictures are measured this small: at most this many pixels on their longer side,
// read smoothly, so that each pixel is the mean of those it covers. Thumbnails of the window
// are read at this size (loadImagePreview()), so the window measures those.
inline constexpr int kInkSampleSide = 384;

// The picture at `path` as the ink check measures it, read as loadImagePreview() reads a
// thumbnail of kInkSampleSide. A null image for anything but a CMYK picture, which its
// header tells, and for a file that cannot be read. Safe to call from any thread.
QImage loadInkSample(const QString &path);

// The ink of a Format_CMYK8888 picture: a map with a cell for each pixel, its cyan,
// magenta, yellow and black added up in percent. An empty map for any other picture.
core::InkMap inkMap(const QImage &cmyk);

// The ink map of `sample` (loadInkSample()) with `tones` (withTones()) for a CMYK PDF of
// `profile`, when the picture goes into it unchanged (passesUnchanged()); an empty map
// otherwise, since a picture converted to the profile keeps within its own limit.
core::InkMap inkMap(const QImage &sample, const core::ImageTones &tones,
                    const OutputProfile &profile);

} // namespace pk::render
