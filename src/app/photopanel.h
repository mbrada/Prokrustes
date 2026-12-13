// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/photo.h"

class QComboBox;
class QFormLayout;

namespace pk::app {

class LengthSpinBox;

// One photo on one sheet: as large as fits, filling the sheet, or at a print size.
class PhotoPanel : public ModePanel
{
    Q_OBJECT

public:
    explicit PhotoPanel(QWidget *parent = nullptr);

    core::LayoutMode mode() const override;
    QString title() const override;
    QString autoOrientationText() const override;
    LayoutResult compute(const LayoutInput &input) const override;
    void writePreset(core::LayoutPreset &preset) const override;
    void readPreset(const core::LayoutPreset &preset) override;
    double frameAspect(const LayoutInput &input) const override;
    QVariantMap settings() const override;
    void setSettings(const QVariantMap &settings) override;
    std::vector<SettingName> settingNames() const override;

    core::PhotoPlan plan(const LayoutInput &input) const;

private:
    void updateSizeControls();

    QFormLayout *m_form = nullptr;
    QComboBox *m_size = nullptr;
    LengthSpinBox *m_width = nullptr;
    LengthSpinBox *m_height = nullptr;
    QComboBox *m_position = nullptr;
};

} // namespace pk::app
