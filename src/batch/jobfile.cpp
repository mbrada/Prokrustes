// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "batch/jobfile.h"

#include "render/imageio.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

namespace pk::batch {
namespace {

const QString kFormat = QStringLiteral("prokrustes-job");

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::batch::Job)
};

const QRectF kWholeImage(0.0, 0.0, 1.0, 1.0);

// As many pages as render::splitSource() reads from a path.
constexpr double kMaxPage = 999999;

// A crop from JSON, or nullopt when it is no part of the image.
std::optional<QRectF> cropFromJson(const QJsonValue &value)
{
    if (!value.isObject())
        return std::nullopt;
    const QJsonObject crop = value.toObject();
    const auto part = [&](const char *key, double fallback) {
        const QJsonValue part = crop.value(QLatin1StringView(key));
        return part.isUndefined() ? fallback : part.toDouble(-1.0);
    };
    const QRectF rect(part("left", 0.0), part("top", 0.0), part("width", 1.0),
                      part("height", 1.0));
    constexpr double kSlack = 1e-9;
    if (!(rect.left() >= 0.0 && rect.top() >= 0.0 && rect.width() > 0.0 && rect.height() > 0.0
          && rect.right() <= 1.0 + kSlack && rect.bottom() <= 1.0 + kSlack)) {
        return std::nullopt;
    }
    return rect;
}

// Whether `preset` is a booklet bound at the right, folded more than once or with pages of a
// size of their own, which came with version 4: older versions would print it folded once,
// bound at the left with pages as large as fit.
bool isNewerBooklet(const core::LayoutPreset &preset)
{
    const core::BookletSettings &booklet = preset.booklet;
    return preset.mode == core::LayoutMode::Booklet
           && (booklet.edge != core::BindingEdge::Left || booklet.folds != 1
               || !booklet.pageSize.isEmpty());
}

// The tones of a job's image into `tones`; false when one is no number or out of range.
bool readTones(const QJsonObject &entry, core::ImageTones &tones)
{
    const auto change = [&](const char *key, int &value) {
        const QJsonValue json = entry.value(QLatin1StringView(key));
        if (json.isUndefined())
            return true;
        const double number = json.toDouble(1000.0);
        if (number != std::floor(number) || std::abs(number) > core::kMaxToneChange)
            return false;
        value = static_cast<int>(number);
        return true;
    };
    if (!change("brightness", tones.brightness) || !change("contrast", tones.contrast)
        || !change("saturation", tones.saturation))
        return false;
    const QJsonValue gamma = entry.value(u"gamma");
    if (gamma.isUndefined())
        return true;
    const double value = gamma.toDouble(0.0);
    if (!(value >= core::kMinGamma && value <= core::kMaxGamma))
        return false;
    tones.gamma = value;
    return true;
}

} // namespace

QJsonObject jobToJson(const Job &job, const QString &folder)
{
    const QDir dir(folder);
    QJsonArray images;
    int version = 1;
    for (const BatchImage &image : job.images) {
        const core::ImageAdjust &adjust = image.adjust;
        QJsonObject entry;
        const render::SourceFile source = render::splitSource(image.path);
        entry[u"path"] = QDir::fromNativeSeparators(dir.relativeFilePath(source.file));
        if (source.page > 0)
            entry[u"page"] = source.page;
        // Older versions would print the picture unmirrored.
        if (!adjust.mirror.isNone()) {
            entry[u"mirror"] = core::mirrorKey(adjust.mirror);
            version = std::max(version, 5);
        }
        if (adjust.quarterTurns != 0 || adjust.straighten != 0.0) {
            entry[u"rotate"] =
                90 * core::normalizedTurns(adjust.quarterTurns)
                + (adjust.mirror.reverses() ? -adjust.straighten : adjust.straighten);
        }
        if (adjust.crop != kWholeImage) {
            const QRectF &crop = adjust.crop;
            entry[u"crop"] = QJsonObject{{QStringLiteral("left"), crop.left()},
                                         {QStringLiteral("top"), crop.top()},
                                         {QStringLiteral("width"), crop.width()},
                                         {QStringLiteral("height"), crop.height()}};
        }
        const core::ImageTones &tones = adjust.tones;
        if (tones.brightness != 0)
            entry[u"brightness"] = tones.brightness;
        if (tones.contrast != 0)
            entry[u"contrast"] = tones.contrast;
        if (tones.gamma != 1.0)
            entry[u"gamma"] = tones.gamma;
        if (tones.saturation != 0) {
            entry[u"saturation"] = tones.saturation;
            version = std::max(version, 4);
        }
        if (adjust.straighten != 0.0 || !tones.isNeutral())
            version = std::max(version, 2);
        images.append(entry);
    }
    // Versions that read no newer jobs than version 3 refuse placed cells.
    if (job.preset.mode == core::LayoutMode::Grid
        && job.preset.grid.cells.cells == core::GridCells::Placed)
        version = std::max(version, 4);
    // Reducing the ink changes what prints, so older versions refuse the job; an ink limit
    // alone only names pictures, and they print the same without it.
    if (job.preset.colour.cmyk && job.preset.colour.reduceInk)
        version = std::max(version, 4);
    if (isNewerBooklet(job.preset))
        version = std::max(version, 4);
    QJsonObject json;
    json[u"format"] = kFormat;
    json[u"preset"] = core::presetToJson(job.preset);
    json[u"images"] = images;
    if (!job.dataPath.isEmpty()) {
        json[u"data"] = QDir::fromNativeSeparators(dir.relativeFilePath(job.dataPath));
        version = std::max(version, 3);
    }
    json[u"version"] = version;
    return json;
}

std::optional<Job> jobFromJson(const QJsonObject &json, const QString &folder, QString *error)
{
    const auto failed = [&](const QString &message) {
        if (error)
            *error = message;
        return std::nullopt;
    };
    if (json.value(u"format").toString() != kFormat)
        return failed(Tr::tr("This is not a Prokrustes job."));
    const QJsonValue version = json.value(u"version");
    if (!version.isDouble() || version.toDouble() < 1.0)
        return failed(Tr::tr("The job has no valid version."));
    if (version.toDouble() > kJobVersion)
        return failed(Tr::tr("The job needs a newer Prokrustes (format version %1).")
                          .arg(version.toDouble()));

    Job job;
    if (!json.value(u"preset").isObject())
        return failed(Tr::tr("The job has no preset."));
    QString problem;
    const std::optional<core::LayoutPreset> preset =
        core::presetFromJson(json.value(u"preset").toObject(), &problem);
    if (!preset)
        return failed(problem);
    job.preset = *preset;

    if (json.contains(u"data")) {
        const QString data = json.value(u"data").toString();
        if (!json.value(u"data").isString() || data.isEmpty())
            return failed(Tr::tr("The job's data file has no path."));
        job.dataPath = QDir::cleanPath(QDir(folder).absoluteFilePath(data));
    }

    const QJsonValue images = json.value(u"images");
    if (!images.isArray())
        return failed(Tr::tr("The job lists no images."));
    const QDir dir(folder);
    int number = 0;
    for (const QJsonValue &value : images.toArray()) {
        ++number;
        const QJsonObject entry = value.toObject();
        const QString path = entry.value(u"path").toString();
        if (!value.isObject() || path.isEmpty())
            return failed(Tr::tr("Image %1 of the job has no path.").arg(number));
        BatchImage image;
        image.path = QDir::cleanPath(dir.absoluteFilePath(path));
        if (entry.contains(u"page")) {
            const double page = entry.value(u"page").toDouble(0.5);
            if (page != std::floor(page) || page < 1.0 || page > kMaxPage)
                return failed(Tr::tr("Image %1 of the job has no valid page number.").arg(number));
            image.path = render::pageSource(image.path, static_cast<int>(page));
        }
        if (entry.contains(u"mirror")) {
            const std::optional<core::Mirror> mirror =
                core::mirrorFromKey(entry.value(u"mirror").toString());
            if (!mirror)
                return failed(Tr::tr("The mirroring of image %1 of the job is unknown.")
                                  .arg(number));
            image.adjust.mirror = *mirror;
        }
        if (entry.contains(u"rotate")) {
            const QJsonValue degrees = entry.value(u"rotate");
            if (!degrees.isDouble() || !std::isfinite(degrees.toDouble()))
                return failed(Tr::tr("The rotation of image %1 of the job is no number of "
                                     "degrees.")
                                  .arg(number));
            image.adjust = core::rotatedTo(image.adjust, degrees.toDouble());
        }
        if (entry.contains(u"crop")) {
            const std::optional<QRectF> crop = cropFromJson(entry.value(u"crop"));
            if (!crop)
                return failed(Tr::tr("The crop of image %1 of the job leaves the image.").arg(number));
            image.adjust.crop = *crop;
        }
        if (!readTones(entry, image.adjust.tones))
            return failed(Tr::tr("The brightness, contrast, gamma or saturation of image %1 of "
                                 "the job is out of range.")
                              .arg(number));
        job.images.push_back(image);
    }
    return job;
}

bool writeJobFile(const QString &path, const Job &job, QString *error)
{
    const QString folder = QFileInfo(path).absolutePath();
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)
        && file.write(QJsonDocument(jobToJson(job, folder)).toJson()) >= 0 && file.commit()) {
        return true;
    }
    if (error)
        *error = file.errorString();
    return false;
}

std::optional<Job> readJobFile(const QString &path, QString *error)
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
    return jobFromJson(document.object(), QFileInfo(path).absolutePath(), error);
}

} // namespace pk::batch
