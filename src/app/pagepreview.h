// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/fields.h"
#include "core/layout.h"
#include "render/sheet_renderer.h"

#include <QPointF>
#include <QRectF>
#include <QWidget>

#include <optional>
#include <vector>

namespace pk::app {

// Shows one sheet exactly as it will be printed, using the same render code. Over it, the
// boxes of text fields on one piece of the sheet can be moved and resized with the mouse.
class PagePreview : public QWidget
{
    Q_OBJECT

public:
    explicit PagePreview(QWidget *parent = nullptr);

    // An empty layout shows its error, or without one a hint to open an image.
    void setContent(const core::Layout &layout, const render::ImageSource &images);
    void setSheet(int index);
    int sheet() const { return m_sheet; }

    // The boxes of text fields to edit, in points on a piece standing upright, shown on the
    // piece `pieces` names for each sheet (none on a sheet without one); `selected` gets
    // handles. Dragging a box moves it, its edges and corners resize it, within its piece.
    void setFields(std::vector<std::optional<core::PieceFrame>> pieces,
                   std::vector<QRectF> boxes, int selected);
    // Where a field's box is in the widget on the sheet shown; empty when it has none.
    QRectF fieldOnScreen(int field) const;

    QSize minimumSizeHint() const override;

signals:
    // A field's box was clicked.
    void fieldPressed(int field);
    // While dragging: the box as it would be now, on the piece standing upright.
    void fieldDragged(int field, const QRectF &box);
    // The mouse let go of a box it dragged.
    void fieldDropped(int field);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    // Where the shown sheet lies in the widget: its top-left corner and the pixels of a point.
    struct View
    {
        QPointF origin;
        double scale = 0.0;
    };
    View view() const;
    // The piece of the shown sheet whose fields are edited; null for none.
    const core::PieceFrame *shownPiece() const;
    QRectF toScreen(const QRectF &onSheet) const;
    QRectF toSheet(const QRectF &onScreen) const;
    // The field under `pos` and the core::CropEdge flags of its edges there (kMoveField
    // inside it); -1 for none.
    int fieldAt(QPointF pos, int *edges) const;
    void updateCursor(int edges);

    core::Layout m_layout;
    render::ImageSource m_images;
    int m_sheet = 0;
    std::vector<std::optional<core::PieceFrame>> m_pieces;
    std::vector<QRectF> m_boxes;
    int m_selected = -1;
    int m_dragField = -1; // the field the mouse holds
    int m_dragEdges = 0;
    QPointF m_dragStart;
    QRectF m_dragRect; // the field on the screen when the drag began
    bool m_dragged = false;
};

} // namespace pk::app
