// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/poster.h"

class QComboBox;
class QFormLayout;
class QSpinBox;

namespace bb::app {

class LengthSpinBox;

// A poster split across sheets: sized by its width, or as large as fits on a number
// of sheets.
class PosterPanel : public ModePanel
{
    Q_OBJECT

public:
    explicit PosterPanel(QWidget *parent = nullptr);

    QString key() const override;
    QString title() const override;
    QString autoOrientationText() const override;
    LayoutResult compute(const LayoutInput &input) const override;
    void writePreset(core::LayoutPreset &preset) const override;
    void adopt(const LayoutResult &result) override;
    MarkSupport markSupport() const override;
    void saveSettings(QSettings &settings) const override;
    void restoreSettings(const QSettings &settings) override;

    core::PosterPlan plan(const LayoutInput &input) const;

private:
    enum class SizeMode { PosterWidth, FitToSheets };
    SizeMode sizeMode() const;
    void updateSizeControls();

    QFormLayout *m_form = nullptr;
    QComboBox *m_sizeMode = nullptr;
    LengthSpinBox *m_posterWidth = nullptr;
    QSpinBox *m_sheetsAcross = nullptr;
    QSpinBox *m_sheetsDown = nullptr;
    LengthSpinBox *m_overlap = nullptr;
};

} // namespace bb::app
