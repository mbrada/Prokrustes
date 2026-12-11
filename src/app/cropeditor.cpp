// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/cropeditor.h"

#include "core/adjust.h"
#include "core/fit.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTransform>

#include <algorithm>

namespace bb::app {
namespace {

constexpr int kMoveCrop = 16; // beyond the CropEdge flags
constexpr qreal kPadding = 12.0;
constexpr qreal kGrip = 8.0;        // how near an edge counts as grabbing it
constexpr qreal kHandleSize = 7.0;
constexpr qreal kMinimumCrop = 16.0; // on screen

QImage turnedImage(const QImage &image, int quarterTurns)
{
    const int turns = core::normalizedTurns(quarterTurns);
    if (turns == 0 || image.isNull())
        return image;
    return image.transformed(QTransform().rotate(90.0 * turns));
}

} // namespace

CropEditor::CropEditor(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void CropEditor::setImage(const QImage &image, int quarterTurns)
{
    m_turned = turnedImage(image, quarterTurns);
    update();
}

void CropEditor::setCrop(const QRectF &crop)
{
    const QRectF bounded = crop.intersected(QRectF(0.0, 0.0, 1.0, 1.0));
    if (bounded.isEmpty() || bounded == m_crop)
        return;
    m_crop = bounded;
    update();
    emit cropChanged();
}

void CropEditor::setAspectRatio(double aspectRatio)
{
    m_aspectRatio = aspectRatio;
    if (aspectRatio <= 0.0 || m_turned.isNull())
        return;
    // In pixels, where the aspect ratio applies, then back to 0..1.
    const double w = m_turned.width();
    const double h = m_turned.height();
    const QRectF pixels(m_crop.x() * w, m_crop.y() * h, m_crop.width() * w, m_crop.height() * h);
    const QRectF fitted = core::fitRect(aspectRatio, pixels);
    setCrop(QRectF(fitted.x() / w, fitted.y() / h, fitted.width() / w, fitted.height() / h));
}

QRectF CropEditor::imageRect() const
{
    if (m_turned.isNull())
        return {};
    const QRectF area = QRectF(rect()).adjusted(kPadding, kPadding, -kPadding, -kPadding);
    return core::fitRect(static_cast<double>(m_turned.width()) / m_turned.height(), area);
}

QRectF CropEditor::cropOnScreen() const
{
    const QRectF image = imageRect();
    return {image.left() + m_crop.left() * image.width(),
            image.top() + m_crop.top() * image.height(), m_crop.width() * image.width(),
            m_crop.height() * image.height()};
}

void CropEditor::setCropOnScreen(const QRectF &rect)
{
    const QRectF image = imageRect();
    if (image.isEmpty())
        return;
    setCrop(QRectF((rect.left() - image.left()) / image.width(),
                   (rect.top() - image.top()) / image.height(), rect.width() / image.width(),
                   rect.height() / image.height()));
}

QSize CropEditor::sizeHint() const
{
    return {640, 480};
}

QSize CropEditor::minimumSizeHint() const
{
    return {240, 180};
}

int CropEditor::dragAt(QPointF pos) const
{
    const QRectF crop = cropOnScreen();
    if (crop.isEmpty() || !crop.adjusted(-kGrip, -kGrip, kGrip, kGrip).contains(pos))
        return 0;
    int edges = 0;
    if (qAbs(pos.x() - crop.left()) <= kGrip)
        edges |= core::CropLeft;
    else if (qAbs(pos.x() - crop.right()) <= kGrip)
        edges |= core::CropRight;
    if (qAbs(pos.y() - crop.top()) <= kGrip)
        edges |= core::CropTop;
    else if (qAbs(pos.y() - crop.bottom()) <= kGrip)
        edges |= core::CropBottom;
    return edges ? edges : kMoveCrop;
}

void CropEditor::updateCursor(int drag)
{
    const bool horizontal = drag & (core::CropLeft | core::CropRight);
    const bool vertical = drag & (core::CropTop | core::CropBottom);
    if (drag == kMoveCrop)
        setCursor(Qt::SizeAllCursor);
    else if (horizontal && vertical)
        // Top left and bottom right resize along "\", the other two along "/".
        setCursor(bool(drag & core::CropLeft) == bool(drag & core::CropTop)
                      ? Qt::SizeFDiagCursor
                      : Qt::SizeBDiagCursor);
    else if (horizontal)
        setCursor(Qt::SizeHorCursor);
    else if (vertical)
        setCursor(Qt::SizeVerCursor);
    else
        unsetCursor();
}

void CropEditor::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_drag = dragAt(event->position());
    m_dragStart = event->position();
    m_dragCrop = cropOnScreen();
}

void CropEditor::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_drag) {
        updateCursor(dragAt(event->position()));
        return;
    }
    const QRectF bounds = imageRect();
    if (m_drag == kMoveCrop) {
        setCropOnScreen(core::moveCrop(m_dragCrop, event->position() - m_dragStart, bounds));
        return;
    }
    // Aspect ratio on screen equals that in pixels: the image keeps its shape.
    setCropOnScreen(core::dragCropEdges(m_dragCrop, m_drag, event->position(), bounds,
                                        m_aspectRatio, kMinimumCrop));
}

void CropEditor::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        m_drag = 0;
}

void CropEditor::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::Window).darker(150));
    if (m_turned.isNull())
        return;

    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF image = imageRect();
    painter.drawImage(image, m_turned);

    // Dim what the crop leaves out.
    const QRectF crop = cropOnScreen();
    QPainterPath outside;
    outside.addRect(image);
    outside.addRect(crop);
    painter.fillPath(outside, QColor(0, 0, 0, 140));

    // Thirds, to help placing the subject.
    painter.setPen(QPen(QColor(255, 255, 255, 90), 1.0));
    for (int i = 1; i < 3; ++i) {
        const qreal x = crop.left() + crop.width() * i / 3.0;
        const qreal y = crop.top() + crop.height() * i / 3.0;
        painter.drawLine(QPointF(x, crop.top()), QPointF(x, crop.bottom()));
        painter.drawLine(QPointF(crop.left(), y), QPointF(crop.right(), y));
    }

    painter.setPen(QPen(Qt::white, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(crop);
    painter.setBrush(Qt::white);
    const qreal h = kHandleSize / 2.0;
    for (const QPointF &p : {crop.topLeft(), crop.topRight(), crop.bottomLeft(), crop.bottomRight(),
                             QPointF(crop.center().x(), crop.top()),
                             QPointF(crop.center().x(), crop.bottom()),
                             QPointF(crop.left(), crop.center().y()),
                             QPointF(crop.right(), crop.center().y())}) {
        painter.drawRect(QRectF(p.x() - h, p.y() - h, kHandleSize, kHandleSize));
    }
}

} // namespace bb::app
