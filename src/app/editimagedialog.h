// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"

#include <QDialog>
#include <QImage>

class QCheckBox;
class QDoubleSpinBox;
class QPushButton;
class QSlider;
class QSpinBox;

namespace pk::app {

class CropEditor;

// Edits an image without touching the file: turns it, straightens it by any angle, mirrors
// it, crops it and sets its brightness, contrast, gamma and saturation, showing the result as it
// changes. When the layout cuts the picture to a fixed shape (a 10 x 15 cm print), the crop
// can keep that shape, so what is chosen here is exactly what prints.
class EditImageDialog : public QDialog
{
    Q_OBJECT

public:
    // `image` as stored, a preview copy is enough; `frameAspect` is the shape of the
    // print (width / height, either way up), or 0 when any shape prints whole.
    EditImageDialog(const QImage &image, const core::ImageAdjust &adjust, double frameAspect,
                    QWidget *parent = nullptr);

    core::ImageAdjust adjust() const;
    CropEditor *editor() const { return m_editor; }

private:
    void turnImage(int turns);
    void rotateTo(double degrees);
    void mirrorImage(Qt::Orientation direction);
    void setAdjust(const core::ImageAdjust &adjust);
    void updateShape();
    // The picture in the editor: straightened when the angle changed, then toned.
    void updatePicture(bool straighten);
    core::ImageTones tones() const;

    QImage m_image;
    QImage m_straightened; // m_image straightened by m_straighten
    int m_quarterTurns = 0;
    double m_straighten = 0.0;
    core::Mirror m_mirror;
    double m_frameAspect = 0.0;
    bool m_portraitFrame = false;
    CropEditor *m_editor = nullptr;
    QDoubleSpinBox *m_rotation = nullptr;
    QCheckBox *m_keepShape = nullptr;
    QPushButton *m_turnFrame = nullptr;
    QSpinBox *m_brightness = nullptr;
    QSpinBox *m_contrast = nullptr;
    QDoubleSpinBox *m_gamma = nullptr;
    QSlider *m_gammaSlider = nullptr;
    QSpinBox *m_saturation = nullptr;
};

} // namespace pk::app
