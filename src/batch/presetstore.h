// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/preset.h"

#include <QString>
#include <QStringList>
#include <QStringView>

#include <optional>
#include <vector>

namespace bb::batch {

// A preset file: the preset's JSON. nullopt, with `error` set, when the file cannot be
// read or holds no preset.
std::optional<core::LayoutPreset> readPresetFile(const QString &path, QString *error = nullptr);
bool writePresetFile(const QString &path, const core::LayoutPreset &preset,
                     QString *error = nullptr);

// How a preset is named on the command line and in file names: "A4 poster 3×3" is
// "a4-poster-3x3". Letters and digits stay, in lower case, and × becomes x; anything
// else separates words with one '-'.
QString presetKey(QStringView name);

// The presets that come with BleedBuddy: "A4 poster 3×3", "10×15 cm borderless", "A4
// contact sheet", then sheets of business cards, ID photos and labels.
std::vector<core::LayoutPreset> builtInPresets();

struct StoredPreset
{
    core::LayoutPreset preset; // named
    QString path;              // the file; empty for a built-in preset

    bool isBuiltIn() const { return path.isEmpty(); }
};

// Named presets: the built-in ones and those the user saved, one JSON file each, named
// by the preset's key, in one folder.
class PresetStore
{
public:
    // "BleedBuddy/presets" in the user's configuration folder, the same for the window and
    // the command line; the environment variable BLEEDBUDDY_PRESETS names another.
    static QString defaultFolder();

    explicit PresetStore(QString folder = defaultFolder());

    const QString &folder() const { return m_folder; }

    // The built-in presets, then the user's in the natural order of their names. Files
    // that hold no preset are left out; `problems` gets a line about each.
    std::vector<StoredPreset> presets(QStringList *problems = nullptr) const;

    // The preset with this name or key, in any case; a built-in one wins.
    std::optional<StoredPreset> find(QStringView name) const;

    // Saves the preset under its name, replacing the user's preset with the same key.
    // Refuses a preset without a name and one named like a built-in preset.
    bool save(const core::LayoutPreset &preset, QString *error = nullptr) const;

    // Deletes the user's preset with this name or key.
    bool remove(QStringView name, QString *error = nullptr) const;

private:
    QString pathFor(const QString &key) const;

    QString m_folder;
};

} // namespace bb::batch
