// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "render/imageio.h"

#include <QFileDialog>
#include <QFutureWatcher>
#include <QString>
#include <QTimer>
#include <QWidget>

class QLabel;

namespace pk::app {

// Thumbnail of the selected file, its pixel size and how large it prints at
// 300 and 150 dpi. Decoding runs in the background, so big files never block the
// dialog, and a short delay skips files that are only passed over with the keys.
class ImagePreviewPanel : public QWidget
{
    Q_OBJECT

public:
    explicit ImagePreviewPanel(QWidget *parent = nullptr);

    // A folder, an empty path or a file that is not an image clears the preview.
    void showFile(const QString &path);

private:
    void startLoading();
    void showPreview(const render::ImagePreview &preview);
    void showMessage(const QString &message);

    QLabel *m_image = nullptr;
    QLabel *m_info = nullptr;
    QTimer m_delay;
    QString m_path;        // file to show
    QString m_loadingPath; // file the running load is for
    QFutureWatcher<render::ImagePreview> m_watcher;
};

// Qt's own file dialog with ImagePreviewPanel on the right. Native dialogs cannot
// host a preview, so this one is never native.
class ImageFileDialog : public QFileDialog
{
    Q_OBJECT

public:
    explicit ImageFileDialog(QWidget *parent = nullptr, const QString &directory = QString());

    ImagePreviewPanel *previewPanel() const { return m_preview; }

    // Selects a file and shows its preview, e.g. the image opened last time.
    void preselectFile(const QString &path);

    // "Images (*.jpg *.png …)" for every format Qt can read here, and the drawings.
    static QString imageNameFilter();

private:
    ImagePreviewPanel *m_preview = nullptr;
};

} // namespace pk::app
