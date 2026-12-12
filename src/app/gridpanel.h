// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/grid.h"

class QCheckBox;
class QComboBox;
class QFormLayout;
class QSpinBox;

namespace bb::app {

class LengthSpinBox;

// Every image of the list in a grid of equal cells, as many sheets as they need.
class GridPanel : public ModePanel
{
    Q_OBJECT

public:
    explicit GridPanel(QWidget *parent = nullptr);

    QString key() const override;
    QString title() const override;
    QString autoOrientationText() const override;
    LayoutResult compute(const LayoutInput &input) const override;
    void writePreset(core::LayoutPreset &preset) const override;
    void readPreset(const core::LayoutPreset &preset) override;
    double frameAspect(const LayoutInput &input) const override;
    bool usesAllImages() const override;
    QVariantMap settings() const override;
    void setSettings(const QVariantMap &settings) override;
    std::vector<SettingName> settingNames() const override;

    core::GridPlan plan(const LayoutInput &input) const;

private:
    void updateCellControls();
    int copies() const; // for GridSettings::copies

    QFormLayout *m_form = nullptr;
    QComboBox *m_cells = nullptr;
    QSpinBox *m_columns = nullptr;
    QSpinBox *m_rows = nullptr;
    LengthSpinBox *m_cellWidth = nullptr;
    LengthSpinBox *m_cellHeight = nullptr;
    LengthSpinBox *m_columnGap = nullptr;
    LengthSpinBox *m_rowGap = nullptr;
    QComboBox *m_sizing = nullptr;
    QSpinBox *m_copies = nullptr;
    QCheckBox *m_fillSheets = nullptr;
    QCheckBox *m_autoRotate = nullptr;
    QCheckBox *m_mixed = nullptr;
};

} // namespace bb::app
