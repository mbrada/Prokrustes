// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "batch/data.h"

#include "render/imageio.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>

#include <utility>

namespace pk::batch {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::batch::JobData)
};

} // namespace

std::optional<core::DataTable> readDataTable(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return std::nullopt;
    }
    return core::parseCsv(file.readAll(), error);
}

JobData jobData(const QString &path, std::shared_ptr<const core::DataTable> table,
                const core::LayoutPreset &preset, BatchOutput output)
{
    JobData data;
    data.pieces.name = QFileInfo(path).fileName();
    data.pieces.table = std::move(table);
    if (!data.pieces.table)
        return data;
    const core::DataTable &rows = *data.pieces.table;
    const core::FieldSettings &fields = preset.fields;
    data.missingColumns = core::missingColumns(fields, rows);

    const int column =
        fields.pictureColumn.isEmpty() ? -1 : rows.columnIndex(fields.pictureColumn);
    const QDir folder = QFileInfo(path).absoluteDir();
    QHash<QString, int> read; // path -> its index in pictures, -1 when it cannot be read
    for (int row = 0; row < rows.rowCount(); ++row) {
        const QString value = rows.value(row, column).trimmed();
        if (column < 0 || value.isEmpty()) {
            data.pieces.rowPictures.push_back(-1);
            continue;
        }
        const QString picture = QDir::cleanPath(folder.absoluteFilePath(value));
        auto found = read.constFind(picture);
        if (found == read.constEnd()) {
            BatchImage image{picture, {}};
            // A PDF page exported with a bleed is cut at its trim, as in the window.
            if (const std::optional<QRectF> trim = render::sourceTrim(picture))
                image.adjust.crop = *trim;
            QString error;
            core::GridImage grid = layoutImage(preset, image, &error, output);
            int index = -1;
            if (grid.size.isValid()) {
                index = static_cast<int>(data.pieces.pictures.size());
                data.pieces.pictures.push_back(std::move(grid));
                data.picturePaths << picture;
            } else {
                data.missingPictures.push_back(
                    {picture, Tr::tr("Row %1 of %2 names this picture, which cannot be read "
                                     "(%3); the row shows the image of the list instead.")
                                  .arg(row + 1)
                                  .arg(data.pieces.name, error)});
            }
            found = read.insert(picture, index);
        }
        data.pieces.rowPictures.push_back(found.value());
    }
    return data;
}

std::optional<JobData> readJobData(const QString &path, const core::LayoutPreset &preset,
                                   QString *error, BatchOutput output)
{
    std::optional<core::DataTable> table = readDataTable(path, error);
    if (!table)
        return std::nullopt;
    return jobData(path, std::make_shared<const core::DataTable>(std::move(*table)), preset,
                   output);
}

} // namespace pk::batch
