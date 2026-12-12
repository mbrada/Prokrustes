// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/printimages.h"

#include "core/resolution.h"
#include "render/imageio.h"
#include "render/tones.h"

#include <algorithm>
#include <list>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace pk::render {
namespace {

struct PrintImageCache
{
    QStringList paths;
    std::vector<QSizeF> needed; // by index, as large as the largest placement needs
    size_t capacity = 0;
    ImageConversion convert;
    std::vector<core::ImageTones> tones; // by index; missing ones change nothing

    std::mutex mutex;
    std::list<std::pair<int, QImage>> recent; // the most recently used first

    QImage image(int index)
    {
        if (index < 0 || index >= paths.size())
            return {};
        const std::lock_guard lock(mutex);
        const auto hit = std::find_if(recent.begin(), recent.end(),
                                      [index](const auto &entry) { return entry.first == index; });
        if (hit != recent.end()) {
            recent.splice(recent.begin(), recent, hit);
            return recent.front().second;
        }
        QImage loaded = loadImageForPrint(paths[index], needed[static_cast<size_t>(index)]);
        if (static_cast<size_t>(index) < tones.size())
            loaded = withTones(loaded, tones[static_cast<size_t>(index)]);
        if (convert && !loaded.isNull())
            loaded = convert(loaded);
        if (capacity > 0) {
            recent.emplace_front(index, loaded);
            if (recent.size() > capacity)
                recent.pop_back();
        }
        return loaded;
    }
};

} // namespace

ImageSource printImages(const QStringList &paths, const core::Layout &layout, double dpi,
                        int cached, const ImageConversion &convert,
                        const std::vector<core::ImageTones> &tones)
{
    auto cache = std::make_shared<PrintImageCache>();
    cache->paths = paths;
    cache->needed.resize(static_cast<size_t>(paths.size()));
    cache->capacity = static_cast<size_t>(std::max(cached, 0));
    cache->convert = convert;
    cache->tones = tones;
    for (const core::Sheet &sheet : layout.sheets) {
        for (const core::Placement &placement : sheet.placements) {
            if (placement.image < 0 || placement.image >= paths.size()
                || placement.source.isEmpty())
                continue;
            QSizeF &needed = cache->needed[static_cast<size_t>(placement.image)];
            needed = needed.expandedTo(core::pixelsNeeded(placement, dpi));
        }
    }
    return [cache](int index) { return cache->image(index); };
}

} // namespace pk::render
