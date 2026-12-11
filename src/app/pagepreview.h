// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/poster.h"

#include <QImage>
#include <QWidget>

namespace bb::app {

// Shows one sheet exactly as it will be printed, using the same render code.
class PagePreview : public QWidget
{
    Q_OBJECT

public:
    explicit PagePreview(QWidget *parent = nullptr);

    void setContent(const QImage &image, const core::PosterPlan &plan);
    void setSheet(int index);
    int sheet() const { return m_sheet; }

    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QImage m_image;
    core::PosterPlan m_plan;
    int m_sheet = 0;
};

} // namespace bb::app
