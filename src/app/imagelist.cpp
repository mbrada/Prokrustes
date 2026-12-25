// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/imagelist.h"

#include "app/actionicon.h"
#include "core/ink.h"
#include "core/resolution.h"
#include "render/sheet_renderer.h"

#include <QAction>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFuture>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <vector>

namespace pk::app {
namespace {

constexpr int kIconSide = 64;
constexpr int kBadgeSide = 24; // the warning on the icon of a soft image, or one with too much ink
constexpr int kIdRole = Qt::UserRole;

bool hasFiles(const QMimeData *mime)
{
    return mime->hasUrls()
        && std::any_of(mime->urls().cbegin(), mime->urls().cend(),
                       [](const QUrl &url) { return url.isLocalFile(); });
}

// An item of the view for the image `id`, dropped between items rather than on them.
QListWidgetItem *createItem(int id)
{
    auto *item = new QListWidgetItem;
    item->setData(kIdRole, id);
    item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
    return item;
}

// The adjustment an image starts with once read: a PDF page cut at its trim.
core::ImageAdjust firstAdjust(const ImageEntry &entry)
{
    core::ImageAdjust adjust;
    if (!entry.trim.isEmpty())
        adjust.crop = entry.trim;
    return adjust;
}

} // namespace

bool sameImages(const ImageListState &a, const ImageListState &b)
{
    return std::equal(a.images.cbegin(), a.images.cend(), b.images.cbegin(), b.images.cend(),
                      [](const ImageListState::Image &x, const ImageListState::Image &y) {
                          return x.id == y.id && x.entry.adjust == y.entry.adjust;
                      });
}

QStringList droppedImageFiles(const QMimeData *mime)
{
    QStringList paths;
    for (const QUrl &url : mime->urls()) {
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile();
        if (QFileInfo(path).isDir())
            paths += render::imageFilesIn(path);
        else
            paths << path;
    }
    return render::expandSources(paths);
}

void ImageListView::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->source() != this && hasFiles(event->mimeData())) {
        event->acceptProposedAction();
        return;
    }
    QListWidget::dragEnterEvent(event);
}

void ImageListView::dragMoveEvent(QDragMoveEvent *event)
{
    if (event->source() != this && hasFiles(event->mimeData())) {
        event->acceptProposedAction();
        return;
    }
    QListWidget::dragMoveEvent(event);
}

void ImageListView::dropEvent(QDropEvent *event)
{
    if (event->source() != this && hasFiles(event->mimeData())) {
        event->acceptProposedAction();
        const QStringList paths = droppedImageFiles(event->mimeData());
        if (!paths.isEmpty())
            emit filesDropped(paths);
        return;
    }
    QListWidget::dropEvent(event);
}

ImageList::ImageList(QWidget *parent)
    : QWidget(parent)
{
    m_header = new QLabel;
    m_header->setObjectName(QStringLiteral("imageCount"));

    m_view = new ImageListView;
    m_view->setObjectName(QStringLiteral("imageList"));
    m_view->setIconSize(QSize(kIconSide, kIconSide));
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setDragDropMode(QAbstractItemView::InternalMove);
    m_view->setDefaultDropAction(Qt::MoveAction);
    m_view->setTextElideMode(Qt::ElideMiddle);
    m_view->setToolTip(tr("Drag images to change their order, or drop files here to add "
                          "them."));

    auto *add = new QPushButton(actionIcon(QStringLiteral("add-images")), tr("Add…"));
    add->setObjectName(QStringLiteral("addImages"));
    m_remove = new QPushButton(actionIcon(QStringLiteral("remove-images")), tr("Remove"));
    m_remove->setObjectName(QStringLiteral("removeImages"));
    m_remove->setEnabled(false);

    auto *remove = new QAction(this);
    remove->setShortcut(QKeySequence::Delete);
    remove->setShortcutContext(Qt::WidgetShortcut);
    m_view->addAction(remove);

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(add);
    buttons->addWidget(m_remove);
    // The style's margins, as the settings on the other side of the window have.
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_header);
    layout->addWidget(m_view);
    layout->addLayout(buttons);

    connect(add, &QPushButton::clicked, this, &ImageList::addRequested);
    connect(m_remove, &QPushButton::clicked, this, &ImageList::removeSelected);
    connect(remove, &QAction::triggered, this, &ImageList::removeSelected);
    connect(m_view, &ImageListView::filesDropped, this, [this](const QStringList &paths) {
        const ImageListState before = state();
        addFiles(paths);
        emit edited(before, tr("Add Images"));
        emit filesDropped(paths);
    });
    connect(m_view, &QListWidget::currentRowChanged, this, &ImageList::currentChanged);
    connect(m_view, &QListWidget::itemSelectionChanged, this,
            [this] { m_remove->setEnabled(!m_view->selectedItems().isEmpty()); });
    // Dragging items moves rows of the model.
    connect(m_view->model(), &QAbstractItemModel::rowsAboutToBeMoved, this,
            [this] { m_beforeMove = state(); });
    connect(m_view->model(), &QAbstractItemModel::rowsMoved, this, [this] {
        emit changed();
        emit edited(m_beforeMove, tr("Move Image"));
    });
    updateHeader();
}

void ImageList::addFiles(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    const int first = count();
    for (const QString &path : paths) {
        const int id = m_nextId++;
        ImageEntry entry;
        entry.path = path;
        append(id, entry);
        read(id, path);
    }
    // What was just added is what the user means to work on.
    setCurrentIndex(first);
    updateHeader();
    emit changed();
}

// When the reading has already ended by the time the continuation is attached, it runs at
// once, from here: the entry has to be in place before.
void ImageList::read(int id, const QString &path)
{
    m_reading.insert(id);
    QtConcurrent::run([path] { return render::loadImagePreview(path, kThumbnailSide); })
        .then(this, [this, id](const render::ImagePreview &preview) {
            m_reading.erase(id);
            finishLoading(id, preview);
        });
}

void ImageList::addLoaded(const QString &path, const render::ImagePreview &preview)
{
    const bool wasEmpty = count() == 0;
    ImageEntry entry;
    entry.path = path;
    entry.loading = false;
    entry.pixels = preview.pixelSize;
    entry.error = preview.error;
    entry.vector = preview.vector;
    entry.vectors = preview.vectors;
    entry.trim = preview.trim;
    entry.taken = preview.taken;
    entry.adjust = firstAdjust(entry);
    entry.thumbnail = render::makePreviewImage(preview.thumbnail, kThumbnailSide);
    append(m_nextId++, entry);
    if (wasEmpty)
        setCurrentIndex(0);
    updateHeader();
    emit changed();
}

void ImageList::append(int id, const ImageEntry &entry)
{
    m_entries[id] = entry;
    m_view->addItem(createItem(id));
    updateItem(m_view->count() - 1);
}

void ImageList::clear()
{
    m_view->clear();
    m_entries.clear();
    updateHeader();
    emit changed();
}

void ImageList::removeSelected()
{
    const QList<QListWidgetItem *> selected = m_view->selectedItems();
    if (selected.isEmpty())
        return;
    const ImageListState before = state();
    // Items first: deleting one moves the current row, and whoever hears of it must
    // still find an entry for every item left.
    std::vector<int> ids;
    for (QListWidgetItem *item : selected) {
        ids.push_back(item->data(kIdRole).toInt());
        delete item;
    }
    for (int id : ids)
        m_entries.erase(id);
    updateHeader();
    emit changed();
    emit edited(before, ids.size() == 1 ? tr("Remove Image") : tr("Remove Images"));
}

void ImageList::moveImage(int from, int to)
{
    if (from < 0 || from >= count() || to < 0 || to >= count() || from == to)
        return;
    const ImageListState before = state();
    QListWidgetItem *item = m_view->takeItem(from);
    m_view->insertItem(to, item);
    m_view->setCurrentItem(item);
    emit changed();
    emit edited(before, tr("Move Image"));
}

ImageListState ImageList::state() const
{
    ImageListState state;
    for (int i = 0; i < count(); ++i) {
        const int id = idAt(i);
        state.images.push_back({id, m_entries.at(id)});
    }
    state.current = idAt(currentIndex());
    return state;
}

void ImageList::restore(const ImageListState &state)
{
    std::map<int, ImageEntry> entries;
    std::vector<int> order;
    std::vector<int> unread;
    for (const ImageListState::Image &image : state.images) {
        ImageEntry entry = image.entry;
        if (const ImageEntry *live = entryById(image.id)) {
            // What reading the file found, with the adjustment of the state.
            entry = *live;
            if (image.entry.loading && !image.entry.adjusted) {
                // As it was added: reading it may have cut it at its trim since.
                entry.adjust = live->loading ? core::ImageAdjust{} : firstAdjust(*live);
                entry.adjusted = false;
            } else {
                entry.adjust = image.entry.adjust;
                entry.adjusted = image.entry.adjusted;
            }
        } else if (entry.loading && !m_reading.contains(image.id)) {
            unread.push_back(image.id); // what it read went with it when it left the list
        }
        entries[image.id] = entry;
        order.push_back(image.id);
    }

    {
        const QSignalBlocker blocker(m_view);
        std::vector<int> shown;
        for (int i = 0; i < count(); ++i)
            shown.push_back(idAt(i));
        m_entries = std::move(entries);
        if (shown != order) {
            m_view->clear();
            for (int id : order)
                m_view->addItem(createItem(id));
        }
        for (int i = 0; i < count(); ++i)
            updateItem(i);
        const int current = indexOf(state.current);
        setCurrentIndex(current >= 0 ? current : (count() > 0 ? 0 : -1));
    }
    m_remove->setEnabled(!m_view->selectedItems().isEmpty());
    updateHeader();
    emit currentChanged(currentIndex());
    emit changed();
    for (int id : unread)
        read(id, m_entries.at(id).path);
}

int ImageList::count() const
{
    return m_view->count();
}

int ImageList::currentIndex() const
{
    return m_view->currentRow();
}

void ImageList::setCurrentIndex(int index)
{
    m_view->setCurrentRow(index, QItemSelectionModel::ClearAndSelect);
}

int ImageList::idAt(int index) const
{
    const QListWidgetItem *item = m_view->item(index);
    return item ? item->data(kIdRole).toInt() : -1;
}

int ImageList::indexOf(int id) const
{
    for (int i = 0; i < count(); ++i) {
        if (idAt(i) == id)
            return i;
    }
    return -1;
}

ImageEntry *ImageList::entryById(int id)
{
    const auto found = m_entries.find(id);
    return found == m_entries.end() ? nullptr : &found->second;
}

const ImageEntry *ImageList::entry(int index) const
{
    const auto found = m_entries.find(idAt(index));
    return found == m_entries.end() ? nullptr : &found->second;
}

QStringList ImageList::paths() const
{
    QStringList paths;
    for (int i = 0; i < count(); ++i)
        paths << entry(i)->path;
    return paths;
}

bool ImageList::isLoading() const
{
    return std::any_of(m_entries.cbegin(), m_entries.cend(),
                       [](const auto &entry) { return entry.second.loading; });
}

void ImageList::setAdjust(int index, const core::ImageAdjust &adjust)
{
    ImageEntry *image = entryById(idAt(index));
    if (!image)
        return;
    image->adjust = adjust;
    image->adjust.quarterTurns = core::normalizedTurns(adjust.quarterTurns);
    image->adjusted = true;
    updateItem(index);
    emit changed();
}

void ImageList::setResolutions(const std::vector<double> &dpi, int softLimit)
{
    const bool limitChanged = softLimit != m_softLimit;
    m_softLimit = softLimit;
    for (int i = 0; i < count(); ++i) {
        ImageEntry *image = entryById(idAt(i));
        const double value = static_cast<size_t>(i) < dpi.size() ? dpi[static_cast<size_t>(i)] : 0.0;
        if (!image || (image->dpi == value && !limitChanged))
            continue;
        image->dpi = value;
        updateItem(i);
    }
}

void ImageList::setInkCoverages(const std::vector<double> &coverages, int limit, bool reduced)
{
    const bool limitChanged = limit != m_inkLimit || reduced != m_inkReduced;
    m_inkLimit = limit;
    m_inkReduced = reduced;
    for (int i = 0; i < count(); ++i) {
        ImageEntry *image = entryById(idAt(i));
        const double value =
            static_cast<size_t>(i) < coverages.size() ? coverages[static_cast<size_t>(i)] : 0.0;
        if (!image || (image->ink == value && !limitChanged))
            continue;
        image->ink = value;
        updateItem(i);
    }
}

void ImageList::setBackImages(const std::vector<int> &indices)
{
    for (int i = 0; i < count(); ++i) {
        ImageEntry *image = entryById(idAt(i));
        const bool back = std::find(indices.begin(), indices.end(), i) != indices.end();
        if (!image || image->back == back)
            continue;
        image->back = back;
        updateItem(i);
    }
}

void ImageList::finishLoading(int id, const render::ImagePreview &preview)
{
    ImageEntry *image = entryById(id);
    if (!image)
        return; // removed while it was read
    image->loading = false;
    image->pixels = preview.pixelSize;
    image->error = preview.error;
    image->vector = preview.vector;
    image->vectors = preview.vectors;
    image->trim = preview.trim;
    image->taken = preview.taken;
    // A PDF exported with a bleed starts cut at its trim, unless it was adjusted meanwhile
    // (a job sets each image's adjustment as soon as it adds them).
    if (!image->adjusted)
        image->adjust = firstAdjust(*image);
    image->thumbnail = preview.thumbnail;
    updateItem(indexOf(id));
    updateHeader();
    emit changed();
}

void ImageList::updateItem(int index)
{
    QListWidgetItem *item = m_view->item(index);
    const ImageEntry *image = entry(index);
    if (!item || !image)
        return;
    const bool soft = image->isReady() && core::isSoft(image->dpi, m_softLimit);
    const bool inky = image->isReady() && core::isOverInkLimit(image->ink, m_inkLimit);
    QString detail;
    if (image->loading)
        detail = tr("Reading…");
    else if (!image->isReady())
        detail = tr("Cannot read this file");
    else if (image->vector && image->dpi > 0.0)
        detail = tr("Vector, printed at %1 dpi").arg(image->dpi, 0, 'f', 0); // rendered
    else if (image->vector)
        detail = tr("Vector, sharp at any size");
    else if (image->dpi > 0.0)
        detail = tr("%1 × %2 px, %3 dpi")
                     .arg(image->pixels.width())
                     .arg(image->pixels.height())
                     .arg(image->dpi, 0, 'f', 0);
    else
        detail = tr("%1 × %2 px").arg(image->pixels.width()).arg(image->pixels.height());
    // Too much ink gets a line of its own, which the list's width leaves room for.
    const long ink = std::lround(image->ink);
    if (inky && m_inkReduced)
        detail += u'\n' + tr("Ink %1 %, reduced to %2 %").arg(ink).arg(m_inkLimit);
    else if (inky)
        detail += u'\n' + tr("Ink %1 %, over %2 %").arg(ink).arg(m_inkLimit);
    const QString name = render::sourceName(image->path);
    item->setText((image->back ? tr("%1 (back)").arg(name) : name) + u'\n' + detail);
    QString tip = QDir::toNativeSeparators(image->path);
    if (!image->error.isEmpty())
        tip += u'\n' + image->error;
    QStringList warnings;
    if (soft)
        warnings << tr("Low resolution, below %1 dpi: it will look soft in print.").arg(m_softLimit);
    if (inky && m_inkReduced)
        warnings << tr("Ink up to %1 %, over the limit of %2 %: the PDF gets it reduced to the "
                       "limit.")
                        .arg(ink)
                        .arg(m_inkLimit);
    else if (inky)
        warnings << tr("Ink up to %1 %, over the limit of %2 %: it may smear or set off in "
                       "print.")
                        .arg(ink)
                        .arg(m_inkLimit);
    for (const QString &warning : warnings)
        tip += u'\n' + warning;
    item->setToolTip(tip);
    item->setData(Qt::AccessibleDescriptionRole, warnings.join(u' '));

    // The icon shows the turns and the mirroring, so the list says which way each photo will
    // print.
    QImage icon = image->thumbnail;
    if (!icon.isNull()) {
        icon = icon.scaled(kIconSide, kIconSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        icon = render::turnedImage(icon, image->adjust.quarterTurns, image->adjust.mirror);
    }
    if (soft || (inky && !m_inkReduced)) {
        // A warning in the corner of the icon's square, over the picture.
        QImage marked(kIconSide, kIconSide, QImage::Format_ARGB32_Premultiplied);
        marked.fill(Qt::transparent);
        QPainter painter(&marked);
        if (!icon.isNull())
            painter.drawImage((kIconSide - icon.width()) / 2, (kIconSide - icon.height()) / 2, icon);
        style()->standardIcon(QStyle::SP_MessageBoxWarning)
            .paint(&painter, QRect(kIconSide - kBadgeSide, kIconSide - kBadgeSide, kBadgeSide,
                                   kBadgeSide));
        painter.end();
        icon = marked;
    }
    item->setIcon(icon.isNull() ? QIcon() : QIcon(QPixmap::fromImage(icon)));
}

void ImageList::updateHeader()
{
    const auto isLoading = [](const auto &entry) { return entry.second.loading; };
    const auto reading = std::count_if(m_entries.cbegin(), m_entries.cend(), isLoading);
    QString text = count() == 1 ? tr("1 image") : tr("%1 images").arg(count());
    if (reading > 0)
        text += tr(", reading %1…").arg(reading);
    m_header->setText(text);
}

} // namespace pk::app
