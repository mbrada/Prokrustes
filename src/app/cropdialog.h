// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"

#include <QDialog>
#include <QImage>

class QCheckBox;
class QPushButton;

namespace bb::app {

class CropEditor;

// Turns and crops an image without touching the file. When the layout cuts the
// picture to a fixed shape (a 10 x 15 cm print), the crop can keep that shape, so
// what is chosen here is exactly what prints.
class CropDialog : public QDialog
{
    Q_OBJECT

public:
    // `image` as stored, a preview copy is enough; `frameAspect` is the shape of the
    // print (width / height, either way up), or 0 when any shape prints whole.
    CropDialog(const QImage &image, const core::ImageAdjust &adjust, double frameAspect,
               QWidget *parent = nullptr);

    core::ImageAdjust adjust() const;
    CropEditor *editor() const { return m_editor; }

private:
    void turnImage(int turns);
    void updateShape();

    QImage m_image;
    int m_quarterTurns = 0;
    double m_frameAspect = 0.0;
    bool m_portraitFrame = false;
    CropEditor *m_editor = nullptr;
    QCheckBox *m_keepShape = nullptr;
    QPushButton *m_turnFrame = nullptr;
};

} // namespace bb::app
