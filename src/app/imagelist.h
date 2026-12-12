// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "render/imageio.h"

#include <QImage>
#include <QListWidget>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <map>
#include <vector>

class QLabel;
class QMimeData;
class QPushButton;

namespace bb::app {

// One image of the list: what the layouts need to know about it.
struct ImageEntry
{
    QString path;
    QSize pixels; // after the EXIF orientation; invalid until read, or when unreadable
    core::ImageAdjust adjust;
    QImage thumbnail; // small, for the list and for previews of many images
    QString error;    // why the file cannot be read
    bool loading = true;
    bool vector = false; // a drawing: sharp at any size, so dpi does not matter
    bool adjusted = false; // setAdjust() set `adjust`, so reading it changes it no more
    double dpi = 0.0; // what it prints at in the window's layout; 0 when it does not print

    bool isReady() const { return !loading && pixels.isValid() && !pixels.isEmpty(); }
};

// The local files among dropped URLs; a folder stands for the images in it, a PDF file
// for each of its pages (render::expandSources()).
QStringList droppedImageFiles(const QMimeData *mime);

// The list view, which also takes image files dropped on it from outside.
class ImageListView : public QListWidget
{
    Q_OBJECT

public:
    using QListWidget::QListWidget;

signals:
    void filesDropped(const QStringList &paths);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
};

// The images of a job, in print order, with thumbnails read in the background. Drag
// them to reorder, or drop files on the list to add them. The current image is the
// one single-image modes print and the Image menu changes.
class ImageList : public QWidget
{
    Q_OBJECT

public:
    explicit ImageList(QWidget *parent = nullptr);

    // Adds files at the end and makes the first of them current; each is read in the
    // background, and changed() follows. A page of a PDF exported with a bleed starts
    // cropped to its trim (render::sourceTrim()).
    void addFiles(const QStringList &paths);
    // Adds a file already read, without waiting; `preview` may be larger than a thumbnail.
    void addLoaded(const QString &path, const render::ImagePreview &preview);
    void clear();
    void removeSelected();
    // Moves the image at `from` so that it ends up at `to`.
    void moveImage(int from, int to);

    int count() const;
    int currentIndex() const;
    void setCurrentIndex(int index);
    // The image at `index` in list order, or nullptr.
    const ImageEntry *entry(int index) const;
    const ImageEntry *currentEntry() const { return entry(currentIndex()); }
    QStringList paths() const;
    bool isLoading() const;

    void setAdjust(int index, const core::ImageAdjust &adjust);

    // The resolution each image prints at, by index (0, or no entry, for one that does not
    // print), and the limit below which it prints soft: the list shows the resolution, and
    // a warning on the icons of soft images. changed() does not follow.
    void setResolutions(const std::vector<double> &dpi, int softLimit);

    // Thumbnails are at most this many pixels on their longer side.
    static constexpr int kThumbnailSide = 384;

signals:
    void changed();                // images added, removed, moved, read or adjusted
    void currentChanged(int index); // -1 when the list is empty
    void addRequested();           // the Add button

private:
    int idAt(int index) const;
    ImageEntry *entryById(int id);
    void append(int id, const ImageEntry &entry);
    void finishLoading(int id, const render::ImagePreview &preview);
    void updateItem(int index);
    void updateHeader();

    ImageListView *m_view = nullptr;
    QLabel *m_header = nullptr;
    QPushButton *m_remove = nullptr;
    std::map<int, ImageEntry> m_entries; // by id, which list items carry
    int m_nextId = 0;
    int m_softLimit = 0;
};

} // namespace bb::app
