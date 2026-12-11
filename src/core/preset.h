// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/contact.h"
#include "core/grid.h"
#include "core/layout.h"
#include "core/photo.h"
#include "core/poster.h"
#include "core/resolution.h"
#include "core/sheet.h"
#include "core/units.h"

#include <QJsonObject>
#include <QMarginsF>
#include <QSizeF>
#include <QString>
#include <QStringView>
#include <Qt>

#include <optional>
#include <vector>

namespace bb::core {

enum class LayoutMode { Poster, Photo, Grid, Contact };

// "poster", "photo", "grid", "contact": the commands of the command line, the keys of the
// window's settings and of preset files.
QString modeKey(LayoutMode mode);
std::optional<LayoutMode> modeFromKey(QStringView key);

// True for the modes that lay out all images together (grid, contact sheet); posters and
// photos lay out each image on its own sheets.
bool usesAllImages(LayoutMode mode);

enum class PosterSizing {
    Width,  // PosterSettings::length is the width; the height follows the image
    Height, // PosterSettings::length is the height; the width follows the image
    Sheets, // as large as fits on PosterSettings::columns × rows sheets
};

struct PosterSettings
{
    PosterSizing sizing = PosterSizing::Width;
    double length = mmToPt(841.0); // for Width and Height
    int columns = 3;               // for Sheets: sheets across at most, 0 for any number
    int rows = 3;                  // sheets down at most, 0 for any number; not both 0
    double overlap = mmToPt(10.0);
};

struct PhotoSettings
{
    PhotoSizing sizing = PhotoSizing::FitPage;
    QSizeF exactSize{mmToPt(100.0), mmToPt(150.0)}; // for PhotoSizing::Exact
    Qt::Alignment alignment = Qt::AlignCenter;
};

// The cells of a grid or a contact sheet.
struct CellSettings
{
    GridCells cells = GridCells::Count;
    int columns = 2; // for GridCells::Count
    int rows = 2;
    QSizeF cellSize{mmToPt(90.0), mmToPt(130.0)}; // for GridCells::Size, width × height
    double gap = 0.0; // between columns and between rows
};

struct GridSettings
{
    CellSettings cells;
    CellSizing sizing = CellSizing::Fill;
    bool autoRotate = true;
};

struct ContactSettings
{
    CellSettings cells{GridCells::Count, 4, 5, {mmToPt(90.0), mmToPt(130.0)}, mmToPt(5.0)};
    bool captions = true;
    QString title; // empty: the name of the folder the photos are in
};

// A layout mode and its settings without the images: what the window shows, what a batch
// applies to every image and what a named preset keeps. Lengths in points; the defaults
// are those of a fresh window.
struct LayoutPreset
{
    QString name; // for people; empty for settings without a name
    LayoutMode mode = LayoutMode::Poster;
    QSizeF paperSize{mmToPt(210.0), mmToPt(297.0)}; // either orientation
    QMarginsF margins{mmToPt(10.0), mmToPt(10.0), mmToPt(10.0), mmToPt(10.0)};
    OrientationMode orientation = OrientationMode::Auto;
    double bleed = 0.0;
    MarkOptions marks;
    int printDpi = kDefaultPrintDpi; // kMinPrintDpi to kMaxPrintDpi
    // Every mode's settings, so a change of mode keeps them; files keep the mode's own.
    PosterSettings poster;
    PhotoSettings photo;
    GridSettings grid;
    ContactSettings contact;
};

// The newest preset format; presetFromJson() reads it and every older one.
inline constexpr int kPresetVersion = 1;

// The preset as JSON for a file: {"format": "bleedbuddy-preset", "version": 1, "mode":
// "poster", "paper": "A4", "margin": "10 mm", ..., "dpi": 300, "poster": {...}}. Lengths
// are text with a unit, paper of a known size is its key, and only the settings of
// `preset.mode` appear. Versions that predate "dpi" ignore it and print at 300 dpi.
QJsonObject presetToJson(const LayoutPreset &preset);

// A preset from JSON as presetToJson() writes it. Missing values keep their defaults, so
// a file written by hand can be short; lengths may also be plain numbers in millimetres
// or use any unit parseLength() reads. nullopt, with `error` set, when the JSON is no
// preset, comes from a newer version or holds a value of the wrong kind.
std::optional<LayoutPreset> presetFromJson(const QJsonObject &json, QString *error = nullptr);

// The planners fed from a preset, the same for the window, the command line and batches.
// `aspectRatio` is the shape (width / height) of the picture after any ImageAdjust; for
// grids and contact sheets the typical shape of the photos.
PosterPlan planPoster(const LayoutPreset &preset, double aspectRatio);
PhotoPlan planPhoto(const LayoutPreset &preset, double aspectRatio);
GridPlan planGrid(const LayoutPreset &preset, double aspectRatio);
ContactPlan planContactSheet(const LayoutPreset &preset, double aspectRatio);

// The layout of a preset: every image for a grid or a contact sheet, the first one for a
// poster or a photo (Placement::image is then 0). A contact sheet shows the captions the
// images carry and the preset's title, or `folderTitle` when it has none.
Layout presetLayout(const LayoutPreset &preset, const std::vector<GridImage> &images,
                    const QString &folderTitle = {});

} // namespace bb::core
