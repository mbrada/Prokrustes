// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/printimages.h"

#include "core/resolution.h"
#include "render/drawing.h"
#include "render/imageio.h"
#include "render/imageregion.h"
#include "render/pdf_pages.h"
#include "render/tones.h"

#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace pk::render {
namespace {

// Pixels of the picture kept around a part, so that smoothing at its edges finds the pixels
// beyond, and the sheets of a poster's row, whose bleeds may reach a little further, find
// their rows in the same band.
constexpr int kMargin = 8;

// The scale (at most 1) at which a picture of `whole` pixels has at least `needed`.
double scaleFor(QSizeF needed, QSize whole)
{
    if (needed.isEmpty() || whole.isEmpty())
        return 1.0;
    return std::min(1.0, std::max(needed.width() / whole.width(),
                                  needed.height() / whole.height()));
}

QSize scaledSize(QSize size, double scale)
{
    return QSize(std::max(1, static_cast<int>(std::ceil(size.width() * scale))),
                 std::max(1, static_cast<int>(std::ceil(size.height() * scale))));
}

// The bytes reading a picture at `scale` takes for each of its own pixels: the picture as
// decoded, at the nearest scale its decoder reaches by halving, and, when that is still
// larger, the result scaled from it. (Qt's JPEG reader halves up to three times; the row
// readers of PNG and TIFF shrink by any whole factor, and so take no more than this.)
double bytesPerPixel(double scale)
{
    double decoded = 1.0;
    while (decoded / 2.0 >= scale && decoded > 1.0 / 8.0)
        decoded /= 2.0;
    const double bytes = 4.0 * decoded * decoded;
    return decoded > scale ? bytes + 4.0 * scale * scale : bytes;
}

double bytesOf(QSize size, double scale)
{
    return double(size.width()) * size.height() * bytesPerPixel(scale);
}

bool holds(const QRectF &share, const QRectF &part)
{
    constexpr double kSlack = 1e-9;
    return share.adjusted(-kSlack, -kSlack, kSlack, kSlack).contains(part);
}

struct CachedPart
{
    int index = -1;
    PicturePart part;
    double scale = 1.0; // of the part against the picture's own pixels
};

// Whether a size qpdf gives for a PDF page is the one Qt PDF gives, to the precision Qt
// PDF reads it with.
bool sameSize(QSizeF a, QSizeF b)
{
    const auto near = [](double x, double y) {
        return std::abs(x - y) <= std::max(0.01, 1e-4 * std::max(x, y));
    };
    return near(a.width(), b.width()) && near(a.height(), b.height());
}

// What is known of a picture file.
struct PictureFile
{
    QSize size;          // as shown; invalid when it cannot be read
    bool large = false;  // too large to read whole at the size the layout needs
    // A drawing that the output may keep as vectors; its parts carry no pixels.
    std::shared_ptr<const VectorPicture> vector;
};

struct PrintImageCache : std::enable_shared_from_this<PrintImageCache>
{
    QStringList paths;
    std::vector<QSizeF> needed; // by index, as large as the largest placement needs
    double dpi = 0.0;
    size_t capacity = 0;
    ImageConversion convert;
    std::vector<core::ImageTones> tones; // by index; missing ones change nothing
    qint64 wholeLimit = kWholePictureBytes;

    std::mutex mutex;
    std::vector<std::optional<PictureFile>> files; // by index, once looked at
    std::list<CachedPart> recent;                  // the most recently used first

    const PictureFile &file(int index)
    {
        std::optional<PictureFile> &known = files[static_cast<size_t>(index)];
        if (!known) {
            known.emplace();
            const QString &path = paths[index];
            if (isVectorSource(path)) {
                known->vector = vectorPicture(index);
            } else if (readsRegions(path)) {
                known->size = readImageSize(path);
                const double scale = scaleFor(needed[static_cast<size_t>(index)], known->size);
                known->large = known->size.isValid()
                               && bytesOf(known->size, scale) > double(wholeLimit);
            }
        }
        return *known;
    }

    // The drawing at `index` as vectors, when the output may keep them: in RGB (no
    // conversion) and without tones, which only pixels can take; an SVG drawing only when
    // Qt SVG draws all of it as vectors (svgNeedsPixels()), a PDF page only when qpdf reads
    // it as Qt PDF does. Null for the drawings rendered as pictures.
    std::shared_ptr<const VectorPicture> vectorPicture(int index)
    {
        if (convert
            || (static_cast<size_t>(index) < tones.size()
                && !tones[static_cast<size_t>(index)].isNeutral()))
            return nullptr;
        const SourceFile source = splitSource(paths[index]);
        const bool pdf = QFileInfo(source.file).suffix().compare(u"pdf", Qt::CaseInsensitive) == 0;
        const int page = pdf ? std::max(source.page, 1) : 0;
        const Drawing drawing = loadDrawing(source.file, std::max(page, 1));
        if (!drawing.isValid() || (!pdf && svgNeedsPixels(source.file)))
            return nullptr;
        if (pdf) {
            const std::optional<QSizeF> shown = pdfPageSize(source.file, page);
            if (!shown || !sameSize(*shown, drawing.size))
                return nullptr;
        }
        auto picture = std::make_shared<VectorPicture>();
        picture->file = source.file;
        picture->page = page;
        picture->size = drawing.size;
        picture->raster = [cache = weak_from_this(), index] {
            const std::shared_ptr<PrintImageCache> owner = cache.lock();
            return owner ? owner->raster(index) : QImage();
        };
        return picture;
    }

    PicturePart part(const core::Placement &placement)
    {
        const int index = placement.image;
        if (index < 0 || index >= paths.size())
            return {};
        const std::lock_guard lock(mutex);
        if (const PictureFile &picture = file(index); picture.vector)
            return {QImage(), QRectF(0.0, 0.0, 1.0, 1.0), picture.vector};
        return pixels(placement);
    }

    // A drawing rendered whole, for outputs that cannot keep its vectors.
    QImage raster(int index)
    {
        core::Placement whole;
        whole.image = index;
        whole.source = QRectF(0.0, 0.0, 1.0, 1.0);
        const std::lock_guard lock(mutex);
        return pixels(whole).image;
    }

    // The pixels a placement shows, from the cache or read; the mutex is locked.
    PicturePart pixels(const core::Placement &placement)
    {
        const int index = placement.image;
        const PictureFile &picture = file(index);
        // A large picture at the scale this placement needs; others at the largest one.
        const double scale = picture.large
                                 ? scaleFor(core::pixelsNeeded(placement, dpi), picture.size)
                                 : 1.0;
        const auto hit = std::find_if(recent.begin(), recent.end(), [&](const CachedPart &entry) {
            return entry.index == index && holds(entry.part.share, placement.source)
                   && entry.scale >= scale * (1.0 - 1e-9);
        });
        if (hit != recent.end()) {
            recent.splice(recent.begin(), recent, hit);
            return recent.front().part;
        }
        PicturePart loaded;
        if (picture.large) {
            // Older parts make room for this one first, so that no more than about the limit
            // is held at once.
            const QRect region = planPart(placement, picture.size, scale);
            const double incoming = bytesOf(region.size(), scale);
            while (!recent.empty() && double(cachedBytes()) + incoming > double(wholeLimit))
                recent.pop_back();
            loaded = readPart(index, region, picture.size, scale);
        } else {
            loaded.image = loadImageForPrint(paths[index], needed[static_cast<size_t>(index)]);
        }
        if (static_cast<size_t>(index) < tones.size())
            loaded.image = withTones(loaded.image, tones[static_cast<size_t>(index)]);
        if (convert && !loaded.image.isNull())
            loaded.image = convert(loaded.image);
        if (capacity > 0) {
            recent.push_front({index, loaded, picture.large ? scale : 1.0});
            while (recent.size() > capacity
                   || (recent.size() > 1 && cachedBytes() > wholeLimit))
                recent.pop_back();
        }
        return loaded;
    }

    // Where a large picture's part for the placement lies, and how large it gets: the rows
    // the placement needs right across the picture, or as many columns of them as the
    // limit allows from the placement's left edge on, so that the placements to its right
    // in the same rows find theirs in it too; the whole picture for a straightened
    // placement, or when it is small enough at the placement's scale.
    QRect planPart(const core::Placement &placement, QSize whole, double scale) const
    {
        const QRect all(QPoint(), whole);
        if (placement.straighten != 0.0 || bytesOf(whole, scale) <= double(wholeLimit))
            return all;
        const QRectF &source = placement.source;
        const auto from = [](double share, int length) {
            return std::clamp(static_cast<int>(std::floor(share * length)) - kMargin, 0, length);
        };
        const auto to = [](double share, int length) {
            return std::clamp(static_cast<int>(std::ceil(share * length)) + kMargin, 0, length);
        };
        const int top = from(source.top(), whole.height());
        const int rows = std::max(1, to(source.bottom(), whole.height()) - top);
        QRect region(0, top, whole.width(), rows);
        if (bytesOf(region.size(), scale) > double(wholeLimit)) {
            const int left = from(source.left(), whole.width());
            const int own = std::max(1, to(source.right(), whole.width()) - left);
            const auto fits = static_cast<int>(
                std::floor(double(wholeLimit) / bytesOf(QSize(1, rows), scale)));
            region.setLeft(left);
            region.setWidth(std::min(whole.width() - left, std::max(own, fits)));
        }
        return region.intersected(all);
    }

    PicturePart readPart(int index, const QRect &region, QSize whole, double scale) const
    {
        const QImage image =
            readImageRegion(paths[index], region, scaledSize(region.size(), scale));
        return {image, QRectF(double(region.x()) / whole.width(),
                              double(region.y()) / whole.height(),
                              double(region.width()) / whole.width(),
                              double(region.height()) / whole.height())};
    }

    qint64 cachedBytes() const
    {
        qint64 bytes = 0;
        for (const CachedPart &entry : recent)
            bytes += entry.part.image.sizeInBytes();
        return bytes;
    }
};

} // namespace

PartSource printImages(const QStringList &paths, const core::Layout &layout, double dpi,
                       int cached, const ImageConversion &convert,
                       const std::vector<core::ImageTones> &tones, qint64 wholeLimit)
{
    auto cache = std::make_shared<PrintImageCache>();
    cache->paths = paths;
    cache->needed.resize(static_cast<size_t>(paths.size()));
    cache->files.resize(static_cast<size_t>(paths.size()));
    cache->dpi = dpi;
    cache->capacity = static_cast<size_t>(std::max(cached, 0));
    cache->convert = convert;
    cache->tones = tones;
    cache->wholeLimit = wholeLimit;
    for (const core::Sheet &sheet : layout.sheets) {
        for (const core::Placement &placement : sheet.placements) {
            if (placement.image < 0 || placement.image >= paths.size()
                || placement.source.isEmpty())
                continue;
            QSizeF &needed = cache->needed[static_cast<size_t>(placement.image)];
            needed = needed.expandedTo(core::pixelsNeeded(placement, dpi));
        }
    }
    return [cache](const core::Placement &placement) { return cache->part(placement); };
}

} // namespace pk::render
