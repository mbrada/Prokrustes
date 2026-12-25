// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "render/imageio.h"
#include "render/ink.h"

#include <QDate>
#include <QImage>
#include <QListWidget>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <map>
#include <set>
#include <vector>

class QLabel;
class QMimeData;
class QPushButton;

namespace pk::app {

// One image of the list: what the layouts need to know about it.
struct ImageEntry
{
    QString path;
    QSize pixels; // after the EXIF orientation; invalid until read, or when unreadable
    core::ImageAdjust adjust;
    QImage thumbnail; // small, for the list and for previews of many images
    QString error;    // why the file cannot be read
    bool loading = true;
    bool vector = false;            // a drawing
    render::DrawingVectors vectors; // of a drawing, which outputs can keep it as vectors
    bool adjusted = false; // setAdjust() set `adjust`, so reading it changes it no more
    QRectF trim; // the share of a PDF page inside its TrimBox, once read; empty otherwise
    // What it prints at in the window's layout; 0 when it does not print, or prints as
    // vectors
    double dpi = 0.0;
    // The most ink it lays down in the window's layout, in percent, when it goes into a CMYK
    // PDF unchanged (core/ink.h); 0 when that is not checked.
    double ink = 0.0;
    bool back = false; // the window's layout prints it on backs
    QDate taken; // the day the photo was taken, from its EXIF data; invalid when unknown

    bool isReady() const { return !loading && pixels.isValid() && !pixels.isEmpty(); }
};

// The images of a list, as the undo history keeps them.
struct ImageListState
{
    struct Image
    {
        int id; // the list's own, which stays with the image
        ImageEntry entry;
    };
    std::vector<Image> images; // in list order
    int current = -1;          // the id of the current image; -1 for none
};

// Whether two states list the same images in the same order with the same adjustments.
bool sameImages(const ImageListState &a, const ImageListState &b);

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
    // Removes the selected images, as the Remove button does; edited() follows.
    void removeSelected();
    // Moves the image at `from` so that it ends up at `to`, as dragging it does; edited()
    // follows.
    void moveImage(int from, int to);

    // The images, their adjustments and the current one.
    ImageListState state() const;
    // Shows the images of `state` in its order, with its adjustments, and makes its current
    // image current. What reading a file found stays: an image still in the list keeps it,
    // one that was being read when the state was taken is read again.
    void restore(const ImageListState &state);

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
    // print or prints as vectors), and the limit below which it prints soft: the list shows
    // the resolution, and a warning on the icons of soft images. changed() does not follow.
    void setResolutions(const std::vector<double> &dpi, int softLimit);
    // The most ink each image lays down in a CMYK PDF, by index (0, or no entry, for one
    // not checked), the limit and whether the PDF brings those over it within it: the list
    // shows the ink of those over it, and a warning on their icons unless the PDF brings
    // them within it.
    // changed() does not follow.
    void setInkCoverages(const std::vector<double> &coverages, int limit, bool reduced);
    // The images, by index, that the window's layout prints on backs: the list says so
    // after their names. changed() does not follow.
    void setBackImages(const std::vector<int> &indices);

    // Thumbnails are at most this many pixels on their longer side: the size the ink of
    // CMYK pictures is measured at, so the window measures the thumbnails.
    static constexpr int kThumbnailSide = render::kInkSampleSide;

signals:
    void changed();                // images added, removed, moved, read or adjusted
    void currentChanged(int index); // -1 when the list is empty
    void addRequested();           // the Add button
    // The user changed the list in the list itself: removed images, moved one or dropped
    // files on it. `before` is the list as it was, `text` names the change. After changed().
    void edited(const pk::app::ImageListState &before, const QString &text);
    // The user dropped these files on the list, which has them by now. After edited().
    void filesDropped(const QStringList &paths);

private:
    int idAt(int index) const;
    int indexOf(int id) const;
    ImageEntry *entryById(int id);
    void append(int id, const ImageEntry &entry);
    void read(int id, const QString &path);
    void finishLoading(int id, const render::ImagePreview &preview);
    void updateItem(int index);
    void updateHeader();

    ImageListView *m_view = nullptr;
    QLabel *m_header = nullptr;
    QPushButton *m_remove = nullptr;
    std::map<int, ImageEntry> m_entries; // by id, which list items carry
    std::set<int> m_reading;             // ids of the images being read
    ImageListState m_beforeMove;         // while the user drags an image
    int m_nextId = 0;
    int m_softLimit = 0;
    int m_inkLimit = 0;
    bool m_inkReduced = false;
};

} // namespace pk::app
