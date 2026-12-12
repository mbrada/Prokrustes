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

#include <cmath>

namespace bb::batch {
namespace {

const QString kFormat = QStringLiteral("bleedbuddy-job");

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(bb::batch::Job)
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

} // namespace

QJsonObject jobToJson(const Job &job, const QString &folder)
{
    const QDir dir(folder);
    QJsonArray images;
    for (const BatchImage &image : job.images) {
        QJsonObject entry;
        const render::SourceFile source = render::splitSource(image.path);
        entry[u"path"] = QDir::fromNativeSeparators(dir.relativeFilePath(source.file));
        if (source.page > 0)
            entry[u"page"] = source.page;
        if (image.adjust.quarterTurns != 0)
            entry[u"rotate"] = 90 * image.adjust.quarterTurns;
        if (image.adjust.crop != kWholeImage) {
            const QRectF &crop = image.adjust.crop;
            entry[u"crop"] = QJsonObject{{QStringLiteral("left"), crop.left()},
                                         {QStringLiteral("top"), crop.top()},
                                         {QStringLiteral("width"), crop.width()},
                                         {QStringLiteral("height"), crop.height()}};
        }
        images.append(entry);
    }
    QJsonObject json;
    json[u"format"] = kFormat;
    json[u"version"] = kJobVersion;
    json[u"preset"] = core::presetToJson(job.preset);
    json[u"images"] = images;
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
        return failed(Tr::tr("This is not a BleedBuddy job."));
    const QJsonValue version = json.value(u"version");
    if (!version.isDouble() || version.toDouble() < 1.0)
        return failed(Tr::tr("The job has no valid version."));
    if (version.toDouble() > kJobVersion)
        return failed(Tr::tr("The job needs a newer BleedBuddy (format version %1).")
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
        if (entry.contains(u"rotate")) {
            const double degrees = entry.value(u"rotate").toDouble(0.5);
            if (degrees != std::floor(degrees) || static_cast<int>(degrees) % 90 != 0)
                return failed(Tr::tr("Image %1 of the job turns by 90, 180 or 270 degrees only.")
                                  .arg(number));
            image.adjust.quarterTurns = core::normalizedTurns(static_cast<int>(degrees) / 90);
        }
        if (entry.contains(u"crop")) {
            const std::optional<QRectF> crop = cropFromJson(entry.value(u"crop"));
            if (!crop)
                return failed(Tr::tr("The crop of image %1 of the job leaves the image.").arg(number));
            image.adjust.crop = *crop;
        }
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

} // namespace bb::batch
