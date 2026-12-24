// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"

#include <QImage>
#include <QRectF>
#include <QWidget>

namespace pk::app {

// Shows an image, turned as it will print, with the crop as a frame to drag: inside
// to move it, at an edge or corner to resize it. The image outside the crop is dimmed.
class CropEditor : public QWidget
{
    Q_OBJECT

public:
    explicit CropEditor(QWidget *parent = nullptr);

    // The image as stored (a preview copy is enough), its clockwise quarter turns and how it
    // is mirrored before them.
    void setImage(const QImage &image, int quarterTurns, const core::Mirror &mirror = {});

    // The crop in 0..1 of the turned image.
    QRectF crop() const { return m_crop; }
    void setCrop(const QRectF &crop);

    // Width / height of the cropped picture in image pixels, or 0 for any shape. A new
    // shape fits the largest crop of it inside the current one.
    double aspectRatio() const { return m_aspectRatio; }
    void setAspectRatio(double aspectRatio);

    // Where the turned image and the crop are drawn in the widget.
    QRectF imageRect() const;
    QRectF cropOnScreen() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void cropChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    // CropEdge flags for the edges near `pos`, kMoveCrop inside the crop, else 0.
    int dragAt(QPointF pos) const;
    void updateCursor(int drag);
    void setCropOnScreen(const QRectF &rect);

    QImage m_turned;
    QRectF m_crop{0.0, 0.0, 1.0, 1.0};
    double m_aspectRatio = 0.0;
    int m_drag = 0;
    QPointF m_dragStart;
    QRectF m_dragCrop; // on screen, when the drag started
};

} // namespace pk::app
