// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "batch/presetstore.h"

#include "core/units.h"
#include "render/imageio.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

namespace bb::batch {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(bb::batch::PresetStore)
};

const QString kSuffix = QStringLiteral(".json");

} // namespace

std::optional<core::LayoutPreset> readPresetFile(const QString &path, QString *error)
{
    const auto failed = [&](const QString &message) {
        if (error)
            *error = message;
        return std::nullopt;
    };
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return failed(file.errorString());
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return failed(Tr::tr("This is not JSON: %1 at character %2.")
                          .arg(parseError.errorString())
                          .arg(parseError.offset));
    }
    QString problem;
    std::optional<core::LayoutPreset> preset = core::presetFromJson(document.object(), &problem);
    if (!preset)
        return failed(problem);
    return preset;
}

bool writePresetFile(const QString &path, const core::LayoutPreset &preset, QString *error)
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)
        && file.write(QJsonDocument(core::presetToJson(preset)).toJson()) >= 0
        && file.commit()) {
        return true;
    }
    if (error)
        *error = file.errorString();
    return false;
}

QString presetKey(QStringView name)
{
    QString key;
    bool separate = false;
    for (QChar c : name) {
        if (c == u'×')
            c = u'x';
        if (!c.isLetterOrNumber()) {
            separate = true;
            continue;
        }
        if (separate && !key.isEmpty())
            key += u'-';
        key += c.toLower();
        separate = false;
    }
    return key;
}

std::vector<core::LayoutPreset> builtInPresets()
{
    using core::mmToPt;
    std::vector<core::LayoutPreset> presets;

    core::LayoutPreset poster;
    poster.name = Tr::tr("A4 poster 3×3");
    poster.mode = core::LayoutMode::Poster;
    poster.poster.sizing = core::PosterSizing::Sheets;
    poster.poster.columns = 3;
    poster.poster.rows = 3;
    presets.push_back(poster);

    core::LayoutPreset borderless;
    borderless.name = Tr::tr("10×15 cm borderless");
    borderless.mode = core::LayoutMode::Photo;
    borderless.paperSize = QSizeF(mmToPt(100.0), mmToPt(150.0));
    borderless.margins = QMarginsF();
    borderless.marks = core::MarkOptions::none();
    borderless.photo.sizing = core::PhotoSizing::FillPage;
    presets.push_back(borderless);

    core::LayoutPreset contact;
    contact.name = Tr::tr("A4 contact sheet");
    contact.mode = core::LayoutMode::Contact;
    presets.push_back(contact);
    return presets;
}

QString PresetStore::defaultFolder()
{
    const QString chosen = qEnvironmentVariable("BLEEDBUDDY_PRESETS");
    if (!chosen.isEmpty())
        return chosen;
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + QStringLiteral("/BleedBuddy/presets");
}

PresetStore::PresetStore(QString folder)
    : m_folder(std::move(folder))
{
}

QString PresetStore::pathFor(const QString &key) const
{
    return QDir(m_folder).filePath(key + kSuffix);
}

std::vector<StoredPreset> PresetStore::presets(QStringList *problems) const
{
    std::vector<StoredPreset> presets;
    for (core::LayoutPreset &preset : builtInPresets())
        presets.push_back({std::move(preset), QString()});

    std::vector<StoredPreset> saved;
    const QDir dir(m_folder);
    const QStringList files =
        dir.entryList({QStringLiteral("*") + kSuffix}, QDir::Files | QDir::Readable);
    for (const QString &file : files) {
        const QString path = dir.filePath(file);
        QString error;
        std::optional<core::LayoutPreset> preset = readPresetFile(path, &error);
        if (!preset) {
            if (problems)
                problems->append(QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(path), error));
            continue;
        }
        if (preset->name.trimmed().isEmpty())
            preset->name = QFileInfo(file).completeBaseName();
        saved.push_back({std::move(*preset), path});
    }
    std::sort(saved.begin(), saved.end(), [](const StoredPreset &a, const StoredPreset &b) {
        return render::naturalLess(a.preset.name, b.preset.name);
    });
    for (StoredPreset &preset : saved)
        presets.push_back(std::move(preset));
    return presets;
}

std::optional<StoredPreset> PresetStore::find(QStringView name) const
{
    const QString key = presetKey(name);
    if (key.isEmpty())
        return std::nullopt;
    for (StoredPreset &preset : presets()) {
        if (presetKey(preset.preset.name) == key)
            return std::move(preset);
    }
    return std::nullopt;
}

bool PresetStore::save(const core::LayoutPreset &preset, QString *error) const
{
    const auto failed = [&](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    const QString key = presetKey(preset.name);
    if (key.isEmpty())
        return failed(Tr::tr("A preset needs a name with a letter or a digit."));
    for (const core::LayoutPreset &builtIn : builtInPresets()) {
        if (presetKey(builtIn.name) == key) {
            return failed(Tr::tr("“%1” is the name of a built-in preset: choose another one.")
                              .arg(builtIn.name));
        }
    }
    if (!QDir().mkpath(m_folder))
        return failed(Tr::tr("Cannot create the folder %1.").arg(QDir::toNativeSeparators(m_folder)));
    core::LayoutPreset named = preset;
    named.name = preset.name.trimmed();
    return writePresetFile(pathFor(key), named, error);
}

bool PresetStore::remove(QStringView name, QString *error) const
{
    const auto failed = [&](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    const std::optional<StoredPreset> preset = find(name);
    if (!preset)
        return failed(Tr::tr("There is no preset “%1”.").arg(name));
    if (preset->isBuiltIn())
        return failed(Tr::tr("“%1” is built in and cannot be deleted.").arg(preset->preset.name));
    QFile file(preset->path);
    if (!file.remove())
        return failed(file.errorString());
    return true;
}

} // namespace bb::batch
