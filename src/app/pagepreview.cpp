// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/pagepreview.h"

#include "core/adjust.h"
#include "core/preset.h"

#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <utility>

namespace pk::app {
namespace {

constexpr qreal kPadding = 24.0;
constexpr qreal kShadowOffset = 3.0;
constexpr int kMoveField = 16; // beyond the CropEdge flags
constexpr qreal kGrip = 5.0;   // how near an edge counts as grabbing it, in pixels
constexpr qreal kHandleSize = 6.0;

} // namespace

PagePreview::PagePreview(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
}

void PagePreview::setContent(const core::Layout &layout, const render::ImageSource &images)
{
    m_layout = layout;
    m_images = images;
    m_sheet = std::clamp(m_sheet, 0, std::max(0, m_layout.sheetCount() - 1));
    update();
}

void PagePreview::setSheet(int index)
{
    m_sheet = std::clamp(index, 0, std::max(0, m_layout.sheetCount() - 1));
    update();
}

void PagePreview::setFields(std::vector<std::optional<core::PieceFrame>> pieces,
                            std::vector<QRectF> boxes, int selected)
{
    m_pieces = std::move(pieces);
    m_boxes = std::move(boxes);
    m_selected = selected;
    if (m_dragField >= static_cast<int>(m_boxes.size()))
        m_dragField = -1;
    update();
}

QSize PagePreview::minimumSizeHint() const
{
    return {240, 240};
}

PagePreview::View PagePreview::view() const
{
    if (m_layout.sheets.empty())
        return {};
    const QSizeF sheet = m_layout.sheets[static_cast<size_t>(m_sheet)].size;
    const qreal scale = std::min((width() - 2.0 * kPadding) / sheet.width(),
                                 (height() - 2.0 * kPadding) / sheet.height());
    if (!(scale > 0.0))
        return {};
    const QSizeF size = sheet * scale;
    return {QPointF((width() - size.width()) / 2.0, (height() - size.height()) / 2.0), scale};
}

const core::PieceFrame *PagePreview::shownPiece() const
{
    if (m_sheet < 0 || m_sheet >= static_cast<int>(m_pieces.size())
        || m_sheet >= m_layout.sheetCount())
        return nullptr;
    const std::optional<core::PieceFrame> &piece = m_pieces[static_cast<size_t>(m_sheet)];
    return piece ? &*piece : nullptr;
}

QRectF PagePreview::toScreen(const QRectF &onSheet) const
{
    const View v = view();
    return {v.origin + onSheet.topLeft() * v.scale, onSheet.size() * v.scale};
}

QRectF PagePreview::toSheet(const QRectF &onScreen) const
{
    const View v = view();
    if (v.scale <= 0.0)
        return {};
    return {(onScreen.topLeft() - v.origin) / v.scale, onScreen.size() / v.scale};
}

QRectF PagePreview::fieldOnScreen(int field) const
{
    const core::PieceFrame *piece = shownPiece();
    if (!piece || field < 0 || field >= static_cast<int>(m_boxes.size()) || view().scale <= 0.0)
        return {};
    return toScreen(
        core::pieceToSheet(m_boxes[static_cast<size_t>(field)], piece->trim, piece->turns));
}

int PagePreview::fieldAt(QPointF pos, int *edges) const
{
    // The chosen field first, then the others from the top, which is the last drawn.
    std::vector<int> order;
    if (m_selected >= 0 && m_selected < static_cast<int>(m_boxes.size()))
        order.push_back(m_selected);
    for (int i = static_cast<int>(m_boxes.size()) - 1; i >= 0; --i) {
        if (i != m_selected)
            order.push_back(i);
    }
    for (int field : order) {
        const QRectF box = fieldOnScreen(field);
        if (box.isEmpty() || !box.adjusted(-kGrip, -kGrip, kGrip, kGrip).contains(pos))
            continue;
        // An edge reaches into the box a third of its side at most, so that the middle of a
        // box small on the screen still moves it.
        const qreal across = std::min(kGrip, box.width() / 3.0);
        const qreal down = std::min(kGrip, box.height() / 3.0);
        int found = 0;
        if (pos.x() <= box.left() + across)
            found |= core::CropLeft;
        else if (pos.x() >= box.right() - across)
            found |= core::CropRight;
        if (pos.y() <= box.top() + down)
            found |= core::CropTop;
        else if (pos.y() >= box.bottom() - down)
            found |= core::CropBottom;
        *edges = found ? found : kMoveField;
        return field;
    }
    *edges = 0;
    return -1;
}

void PagePreview::updateCursor(int edges)
{
    const bool horizontal = edges & (core::CropLeft | core::CropRight);
    const bool vertical = edges & (core::CropTop | core::CropBottom);
    if (edges == kMoveField)
        setCursor(Qt::SizeAllCursor);
    else if (horizontal && vertical)
        setCursor(bool(edges & core::CropLeft) == bool(edges & core::CropTop)
                      ? Qt::SizeFDiagCursor
                      : Qt::SizeBDiagCursor);
    else if (horizontal)
        setCursor(Qt::SizeHorCursor);
    else if (vertical)
        setCursor(Qt::SizeVerCursor);
    else
        unsetCursor();
}

void PagePreview::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    int edges = 0;
    m_dragField = fieldAt(event->position(), &edges);
    if (m_dragField < 0)
        return;
    m_dragEdges = edges;
    m_dragStart = event->position();
    m_dragRect = fieldOnScreen(m_dragField);
    m_dragged = false;
    emit fieldPressed(m_dragField);
}

void PagePreview::mouseMoveEvent(QMouseEvent *event)
{
    const core::PieceFrame *piece = shownPiece();
    if (m_dragField < 0 || !piece) {
        int edges = 0;
        fieldAt(event->position(), &edges);
        updateCursor(edges);
        return;
    }
    const View v = view();
    // Within the piece, or as far out as the box already was; a pixel more, so that a box
    // on the edge still moves along it.
    const QRectF bounds =
        toScreen(piece->trim).united(m_dragRect).adjusted(-1.0, -1.0, 1.0, 1.0);
    const double minimum =
        std::min({core::kMinFieldSide * v.scale, m_dragRect.width(), m_dragRect.height()});
    const QRectF moved =
        m_dragEdges == kMoveField
            ? core::moveCrop(m_dragRect, event->position() - m_dragStart, bounds)
            : core::dragCropEdges(m_dragRect, m_dragEdges, event->position(), bounds, 0.0,
                                  minimum);
    QRectF box = core::sheetToPiece(toSheet(moved), piece->trim, piece->turns);
    box.setWidth(std::max(box.width(), core::kMinFieldSide));
    box.setHeight(std::max(box.height(), core::kMinFieldSide));
    box.moveLeft(std::max(box.left(), 0.0));
    box.moveTop(std::max(box.top(), 0.0));
    m_dragged = true;
    emit fieldDragged(m_dragField, box);
}

void PagePreview::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_dragField < 0)
        return;
    const int field = std::exchange(m_dragField, -1);
    if (m_dragged)
        emit fieldDropped(field);
}

void PagePreview::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::Window).darker(125));

    if (m_layout.sheets.empty()) {
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(rect().adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap,
                         m_layout.isValid() ? tr("Open an image to start (Ctrl+O).")
                                            : m_layout.error);
        return;
    }

    const core::Sheet &current = m_layout.sheets[static_cast<size_t>(m_sheet)];
    const View v = view();
    if (v.scale <= 0.0)
        return;
    const QSizeF size = current.size * v.scale;

    painter.fillRect(QRectF(v.origin + QPointF(kShadowOffset, kShadowOffset), size),
                     QColor(0, 0, 0, 70));
    painter.fillRect(QRectF(v.origin, size), Qt::white);

    painter.save();
    painter.translate(v.origin);
    painter.scale(v.scale, v.scale);
    render::paintSheet(painter, current, m_images);
    painter.restore();

    // The fields' boxes in screen pixels, so their lines stay thin at any size: dashed, the
    // chosen one solid with handles, each in white under black to show on any picture.
    if (!shownPiece())
        return;
    painter.setRenderHint(QPainter::Antialiasing, false);
    for (int i = 0; i < static_cast<int>(m_boxes.size()); ++i) {
        const QRectF box = fieldOnScreen(i);
        const bool chosen = i == m_selected;
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(Qt::white, 1.0));
        painter.drawRect(box);
        painter.setPen(QPen(chosen ? palette().color(QPalette::Highlight) : QColor(Qt::black),
                            1.0, chosen ? Qt::SolidLine : Qt::DashLine));
        painter.drawRect(box);
        if (!chosen)
            continue;
        painter.setBrush(palette().color(QPalette::Highlight));
        painter.setPen(QPen(Qt::white, 1.0));
        const qreal h = kHandleSize / 2.0;
        for (const QPointF &p : {box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight(),
                                 QPointF(box.center().x(), box.top()),
                                 QPointF(box.center().x(), box.bottom()),
                                 QPointF(box.left(), box.center().y()),
                                 QPointF(box.right(), box.center().y())}) {
            painter.drawRect(QRectF(p.x() - h, p.y() - h, kHandleSize, kHandleSize));
        }
    }
}

} // namespace pk::app
