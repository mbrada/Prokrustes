// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QDate>
#include <QString>

namespace pk::render {

// The day a photo was taken, from its EXIF data: the original date, or else the day it was
// digitised or last changed. Reads the EXIF data of JPEG, TIFF, PNG, WebP, HEIF (HEIC),
// AVIF and JPEG XL files, whatever their suffix; an invalid date for other files, drawings
// and photos without one. The day is the camera clock's. Safe to call from any thread.
QDate photoTakenOn(const QString &path);

// The same from EXIF data itself: a TIFF structure, starting with "II" or "MM", as a JPEG
// file's APP1 segment holds it after "Exif\0\0".
QDate exifTakenOn(const QByteArray &tiff);

} // namespace pk::render
