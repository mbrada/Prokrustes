// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/layout.h"
#include "render/sheet_renderer.h"

#include <QWidget>

namespace bb::app {

// Shows one sheet exactly as it will be printed, using the same render code.
class PagePreview : public QWidget
{
    Q_OBJECT

public:
    explicit PagePreview(QWidget *parent = nullptr);

    // An empty layout shows its error, or without one a hint to open an image.
    void setContent(const core::Layout &layout, const render::ImageSource &images);
    void setSheet(int index);
    int sheet() const { return m_sheet; }

    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    core::Layout m_layout;
    render::ImageSource m_images;
    int m_sheet = 0;
};

} // namespace bb::app
