// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/pagepreview.h"

#include <QPainter>

#include <algorithm>

namespace pk::app {
namespace {

constexpr qreal kPadding = 24.0;
constexpr qreal kShadowOffset = 3.0;

} // namespace

PagePreview::PagePreview(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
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

QSize PagePreview::minimumSizeHint() const
{
    return {240, 240};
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
    const QSizeF sheet = current.size;
    const qreal scale = std::min((width() - 2.0 * kPadding) / sheet.width(),
                                 (height() - 2.0 * kPadding) / sheet.height());
    if (scale <= 0.0)
        return;
    const QSizeF size = sheet * scale;
    const QPointF origin((width() - size.width()) / 2.0, (height() - size.height()) / 2.0);

    painter.fillRect(QRectF(origin + QPointF(kShadowOffset, kShadowOffset), size),
                     QColor(0, 0, 0, 70));
    painter.fillRect(QRectF(origin, size), Qt::white);

    painter.translate(origin);
    painter.scale(scale, scale);
    render::paintSheet(painter, current, m_images);
}

} // namespace pk::app
