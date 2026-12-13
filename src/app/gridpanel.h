// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/grid.h"

class QCheckBox;
class QComboBox;
class QFormLayout;
class QSpinBox;

namespace pk::app {

class LengthSpinBox;

// Every image of the list in a grid of equal cells, as many sheets as they need.
class GridPanel : public ModePanel
{
    Q_OBJECT

public:
    explicit GridPanel(QWidget *parent = nullptr);

    core::LayoutMode mode() const override;
    QString title() const override;
    QString autoOrientationText() const override;
    LayoutResult compute(const LayoutInput &input) const override;
    void writePreset(core::LayoutPreset &preset) const override;
    void readPreset(const core::LayoutPreset &preset) override;
    double frameAspect(const LayoutInput &input) const override;
    void adopt(const LayoutResult &result) override;
    void adoptInput(const LayoutInput &input) override;
    QVariantMap settings() const override;
    void setSettings(const QVariantMap &settings) override;
    std::vector<SettingName> settingNames() const override;

    core::GridPlan plan(const LayoutInput &input) const;

signals:
    // The user chose a label sheet (core::LabelSheet::key()) for the window to lay out
    // the grid on (core::applyLabelSheet()).
    void labelSheetChosen(const QString &key);

private:
    void updateCellControls();
    void updateBackControls();
    int copies() const; // for GridSettings::copies
    core::BackSettings backs() const;

    QFormLayout *m_form = nullptr;
    QComboBox *m_labelSheet = nullptr; // the sheet the settings lay out; none for others
    QComboBox *m_cells = nullptr;
    QSpinBox *m_columns = nullptr;
    QSpinBox *m_rows = nullptr;
    LengthSpinBox *m_cellWidth = nullptr;
    LengthSpinBox *m_cellHeight = nullptr;
    LengthSpinBox *m_columnGap = nullptr;
    LengthSpinBox *m_rowGap = nullptr;
    LengthSpinBox *m_firstLeft = nullptr; // where placed cells start
    LengthSpinBox *m_firstTop = nullptr;
    QWidget *m_firstCell = nullptr; // the row of the two
    QComboBox *m_sizing = nullptr;
    QSpinBox *m_copies = nullptr;
    QCheckBox *m_fillSheets = nullptr;
    QCheckBox *m_autoRotate = nullptr;
    QCheckBox *m_mixed = nullptr;
    QComboBox *m_backs = nullptr;
    QComboBox *m_flip = nullptr;
    LengthSpinBox *m_backRight = nullptr;
    LengthSpinBox *m_backDown = nullptr;
    QWidget *m_backOffset = nullptr; // the row of the two
};

} // namespace pk::app
