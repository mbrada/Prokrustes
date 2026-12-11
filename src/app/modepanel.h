// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "core/layout.h"
#include "core/sheet.h"
#include "core/units.h"

#include <QMarginsF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QWidget>

class QComboBox;
class QSettings;
class QVariant;

namespace bb::app {

// What every mode lays out from: the sheet settings all modes share, and the image.
struct LayoutInput
{
    QSizeF paperSize;
    QMarginsF margins;
    double bleed = 0.0;
    core::OrientationMode orientation = core::OrientationMode::Auto;
    QSize imagePixels; // as stored, after the EXIF orientation
    core::ImageAdjust adjust;
    core::MarkOptions marks;
    core::LengthUnit unit = core::LengthUnit::Millimeter; // for the summary

    QSizeF adjustedPixels() const;
    double aspectRatio() const;
};

struct LayoutResult
{
    core::Layout layout;
    QString summary;  // plain text shown below the settings
    QSizeF printSize; // the printed picture: the whole poster, the photo frame
};

// The settings of one layout mode (poster, photo, …) on its tab of the window.
class ModePanel : public QWidget
{
    Q_OBJECT

public:
    using QWidget::QWidget;

    virtual QString key() const = 0;   // stable, for settings and file names: "poster"
    virtual QString title() const = 0; // tab text
    virtual QString autoOrientationText() const = 0;

    // The layout and summary for the input. No side effects, so printing can plan
    // again for the paper in the printer.
    virtual LayoutResult compute(const LayoutInput &input) const = 0;

    // The window now shows `result`; keep the controls in step with it.
    virtual void adopt(const LayoutResult &result);

    // The shape (width / height) the layout cuts the picture to, for the crop editor;
    // 0 when the whole picture prints whatever its shape.
    virtual double frameAspect(const LayoutInput &input) const;

    // The panel's settings, in the group the window opened for it. Restoring skips
    // values that are missing or no longer valid.
    virtual void saveSettings(QSettings &settings) const = 0;
    virtual void restoreSettings(const QSettings &settings) = 0;

signals:
    void changed();
};

// "Image 1600 × 1200 px, 150 dpi", and a warning when that is too soft for print.
QString imageSummary(const LayoutInput &input, double dpi);

// A note when the margins left out marks that were asked for; empty otherwise.
QString marksSummary(const LayoutInput &input, const core::Layout &layout);

// Selects the combo box entry whose data reads as `data`, as settings give it back;
// unknown values leave the box as it is.
void restoreComboData(QComboBox *box, const QVariant &data);

} // namespace bb::app
