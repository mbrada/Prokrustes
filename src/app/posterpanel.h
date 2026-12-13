// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/poster.h"

class QCheckBox;
class QComboBox;
class QFormLayout;
class QSpinBox;

namespace pk::app {

class LengthSpinBox;

// A poster split across sheets: sized by its width or height, or as large as fits on a
// number of sheets.
class PosterPanel : public ModePanel
{
    Q_OBJECT

public:
    explicit PosterPanel(QWidget *parent = nullptr);

    core::LayoutMode mode() const override;
    QString title() const override;
    QString autoOrientationText() const override;
    LayoutResult compute(const LayoutInput &input) const override;
    void writePreset(core::LayoutPreset &preset) const override;
    void readPreset(const core::LayoutPreset &preset) override;
    void adopt(const LayoutResult &result) override;
    MarkSupport markSupport() const override;
    QVariantMap settings() const override;
    void setSettings(const QVariantMap &settings) override;
    std::vector<SettingName> settingNames() const override;

    core::PosterPlan plan(const LayoutInput &input) const;

private:
    core::PosterSizing sizing() const;
    void updateSizeControls();

    QFormLayout *m_form = nullptr;
    QComboBox *m_sizeMode = nullptr;
    LengthSpinBox *m_posterWidth = nullptr; // the width or the height, as m_sizeMode says
    QSizeF m_lastSize; // of the poster last shown, so a change of sizing keeps it
    QSpinBox *m_sheetsAcross = nullptr;
    QSpinBox *m_sheetsDown = nullptr;
    LengthSpinBox *m_overlap = nullptr;
    QCheckBox *m_assemblySheet = nullptr;
};

} // namespace pk::app
