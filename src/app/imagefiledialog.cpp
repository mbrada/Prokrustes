// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/imagefiledialog.h"

#include "core/units.h"

#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLocale>
#include <QPixmap>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <cmath>

namespace bb::app {
namespace {

constexpr int kPreviewSide = 256;
constexpr int kLoadDelayMs = 120;
constexpr int kDialogWidth = 1100;
constexpr int kDialogHeight = 640;

// Printed size in whole millimetres of `pixels` at `dpi`.
QString printSizeMm(QSize pixels, double dpi)
{
    const auto mm = [dpi](int px) {
        return QString::number(std::lround(px / dpi * core::kMillimetersPerInch));
    };
    return ImagePreviewPanel::tr("%1 × %2 mm").arg(mm(pixels.width()), mm(pixels.height()));
}

} // namespace

ImagePreviewPanel::ImagePreviewPanel(QWidget *parent)
    : QWidget(parent)
{
    m_image = new QLabel;
    m_image->setObjectName(QStringLiteral("previewImage"));
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setFrameShape(QFrame::StyledPanel);
    m_image->setFixedSize(kPreviewSide + 8, kPreviewSide + 8);

    m_info = new QLabel;
    m_info->setObjectName(QStringLiteral("previewInfo"));
    m_info->setWordWrap(true);
    m_info->setTextFormat(Qt::PlainText);
    m_info->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 0, 0, 0);
    layout->addWidget(m_image);
    layout->addWidget(m_info);
    layout->addStretch();

    m_delay.setSingleShot(true);
    m_delay.setInterval(kLoadDelayMs);
    connect(&m_delay, &QTimer::timeout, this, &ImagePreviewPanel::startLoading);
    connect(&m_watcher, &QFutureWatcher<render::ImagePreview>::finished, this, [this] {
        // A load that finishes after the selection moved on is stale.
        if (m_loadingPath == m_path)
            showPreview(m_watcher.result());
    });

    showMessage(tr("Select an image to see a preview."));
}

void ImagePreviewPanel::showFile(const QString &path)
{
    m_path = QFileInfo(path).isFile() ? path : QString();
    if (m_path.isEmpty()) {
        m_delay.stop();
        showMessage(tr("Select an image to see a preview."));
        return;
    }
    m_delay.start();
}

void ImagePreviewPanel::startLoading()
{
    showMessage(tr("Loading…"));
    m_loadingPath = m_path;
    const QString path = m_path;
    const int maxSide = qRound(kPreviewSide * devicePixelRatioF());
    // A new future replaces the old one; a running load finishes unobserved.
    m_watcher.setFuture(
        QtConcurrent::run([path, maxSide] { return render::loadImagePreview(path, maxSide); }));
}

void ImagePreviewPanel::showPreview(const render::ImagePreview &preview)
{
    if (!preview.error.isEmpty() || preview.thumbnail.isNull()) {
        showMessage(tr("No preview: not an image Qt can read."));
        return;
    }
    QPixmap pixmap = QPixmap::fromImage(preview.thumbnail);
    pixmap.setDevicePixelRatio(devicePixelRatioF());
    m_image->setPixmap(pixmap);

    const QString fileSize = QLocale().formattedDataSize(QFileInfo(m_path).size());
    if (preview.vector) {
        const QString what = preview.pages > 1 ? tr("PDF, %1 pages").arg(preview.pages)
                             : preview.pages == 1 ? tr("PDF, 1 page")
                                                  : tr("SVG drawing");
        m_info->setText(tr("%1 · %2\nVector: prints sharp at any size").arg(what, fileSize));
        return;
    }
    const QSize px = preview.pixelSize;
    m_info->setText(tr("%1 × %2 px · %3\nPrints at 300 dpi: %4\nat 150 dpi: %5")
                        .arg(px.width())
                        .arg(px.height())
                        .arg(fileSize)
                        .arg(printSizeMm(px, 300.0), printSizeMm(px, 150.0)));
}

void ImagePreviewPanel::showMessage(const QString &message)
{
    m_image->clear();
    m_info->setText(message);
}

ImageFileDialog::ImageFileDialog(QWidget *parent, const QString &directory)
    : QFileDialog(parent, tr("Open Image"), directory)
{
    setOption(QFileDialog::DontUseNativeDialog);
    setOption(QFileDialog::HideNameFilterDetails); // "Images", not 60 extensions
    setFileMode(QFileDialog::ExistingFile);
    setAcceptMode(QFileDialog::AcceptOpen);
    setNameFilters({imageNameFilter(), tr("All files (*)")});
    resize(kDialogWidth, kDialogHeight);

    m_preview = new ImagePreviewPanel(this);
    // Qt's own dialog is laid out in a grid; the panel becomes an extra column.
    if (auto *grid = qobject_cast<QGridLayout *>(layout()))
        grid->addWidget(m_preview, 0, grid->columnCount(), grid->rowCount(), 1);
    connect(this, &QFileDialog::currentChanged, m_preview, &ImagePreviewPanel::showFile);
}

void ImageFileDialog::preselectFile(const QString &path)
{
    // selectFile() does not move the current item, so the preview is updated here.
    selectFile(path);
    m_preview->showFile(path);
}

QString ImageFileDialog::imageNameFilter()
{
    return tr("Images (%1)").arg(render::imageFilePatterns().join(u' '));
}

} // namespace bb::app
