// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/imagelist.h"

#include "app/actionicon.h"
#include "core/resolution.h"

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
#include <QStyle>
#include <QTransform>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <vector>

namespace bb::app {
namespace {

constexpr int kIconSide = 64;
constexpr int kBadgeSide = 24; // the warning on the icon of a soft image
constexpr int kIdRole = Qt::UserRole;

bool hasFiles(const QMimeData *mime)
{
    return mime->hasUrls()
        && std::any_of(mime->urls().cbegin(), mime->urls().cend(),
                       [](const QUrl &url) { return url.isLocalFile(); });
}

} // namespace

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
    connect(m_view, &ImageListView::filesDropped, this, &ImageList::addFiles);
    connect(m_view, &QListWidget::currentRowChanged, this, &ImageList::currentChanged);
    connect(m_view, &QListWidget::itemSelectionChanged, this,
            [this] { m_remove->setEnabled(!m_view->selectedItems().isEmpty()); });
    // Dragging items moves rows of the model.
    connect(m_view->model(), &QAbstractItemModel::rowsMoved, this, &ImageList::changed);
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
        QtConcurrent::run([path] { return render::loadImagePreview(path, kThumbnailSide); })
            .then(this, [this, id](const render::ImagePreview &preview) {
                finishLoading(id, preview);
            });
    }
    // What was just added is what the user means to work on.
    setCurrentIndex(first);
    updateHeader();
    emit changed();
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
    if (!preview.trim.isEmpty())
        entry.adjust.crop = preview.trim;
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
    auto *item = new QListWidgetItem;
    item->setData(kIdRole, id);
    item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled); // drop between items, not on them
    m_view->addItem(item);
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
}

void ImageList::moveImage(int from, int to)
{
    if (from < 0 || from >= count() || to < 0 || to >= count() || from == to)
        return;
    QListWidgetItem *item = m_view->takeItem(from);
    m_view->insertItem(to, item);
    m_view->setCurrentItem(item);
    emit changed();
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

void ImageList::finishLoading(int id, const render::ImagePreview &preview)
{
    ImageEntry *image = entryById(id);
    if (!image)
        return; // removed while it was read
    image->loading = false;
    image->pixels = preview.pixelSize;
    image->error = preview.error;
    image->vector = preview.vector;
    // A PDF exported with a bleed starts cut at its trim, unless it was adjusted meanwhile
    // (a job sets each image's adjustment as soon as it adds them).
    if (!preview.trim.isEmpty() && !image->adjusted)
        image->adjust.crop = preview.trim;
    image->thumbnail = preview.thumbnail;
    for (int i = 0; i < count(); ++i) {
        if (idAt(i) == id)
            updateItem(i);
    }
    updateHeader();
    emit changed();
}

void ImageList::updateItem(int index)
{
    QListWidgetItem *item = m_view->item(index);
    const ImageEntry *image = entry(index);
    if (!item || !image)
        return;
    const bool soft = image->isReady() && !image->vector && core::isSoft(image->dpi, m_softLimit);
    QString detail;
    if (image->loading)
        detail = tr("Reading…");
    else if (!image->isReady())
        detail = tr("Cannot read this file");
    else if (image->vector)
        detail = tr("Vector, sharp at any size");
    else if (image->dpi > 0.0)
        detail = tr("%1 × %2 px, %3 dpi")
                     .arg(image->pixels.width())
                     .arg(image->pixels.height())
                     .arg(image->dpi, 0, 'f', 0);
    else
        detail = tr("%1 × %2 px").arg(image->pixels.width()).arg(image->pixels.height());
    item->setText(render::sourceName(image->path) + u'\n' + detail);
    QString tip = QDir::toNativeSeparators(image->path);
    if (!image->error.isEmpty())
        tip += u'\n' + image->error;
    const QString softText =
        soft ? tr("Low resolution, below %1 dpi: it will look soft in print.").arg(m_softLimit)
             : QString();
    if (soft)
        tip += u'\n' + softText;
    item->setToolTip(tip);
    item->setData(Qt::AccessibleDescriptionRole, softText);

    // The icon shows the turns, so the list says which way each photo will print.
    QImage icon = image->thumbnail;
    if (!icon.isNull()) {
        icon = icon.scaled(kIconSide, kIconSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (image->adjust.quarterTurns != 0)
            icon = icon.transformed(QTransform().rotate(90.0 * image->adjust.quarterTurns));
    }
    if (soft) {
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

} // namespace bb::app
