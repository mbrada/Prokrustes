// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/booklet.h"

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QSpinBox;

namespace pk::app {

class LengthSpinBox;

// Every image of the list as the pages of a booklet, in order: two, four or eight to each side
// of a sheet folded once or more, for folding and binding.
class BookletPanel : public ModePanel
{
    Q_OBJECT

public:
    explicit BookletPanel(QWidget *parent = nullptr);

    core::LayoutMode mode() const override;
    QString title() const override;
    QString autoOrientationText() const override;
    LayoutResult compute(const LayoutInput &input) const override;
    void writePreset(core::LayoutPreset &preset) const override;
    void readPreset(const core::LayoutPreset &preset) override;
    QVariantMap settings() const override;
    void setSettings(const QVariantMap &settings) override;
    std::vector<SettingName> settingNames() const override;

    core::BookletPlan plan(const LayoutInput &input) const;

private:
    void updateControls();
    core::Binding binding() const;

    QFormLayout *m_form = nullptr;
    QComboBox *m_folds = nullptr;
    QComboBox *m_binding = nullptr;
    QSpinBox *m_sheets = nullptr;
    QComboBox *m_edge = nullptr;
    QComboBox *m_pageSize = nullptr;
    LengthSpinBox *m_pageWidth = nullptr;
    LengthSpinBox *m_pageHeight = nullptr;
    QDoubleSpinBox *m_thickness = nullptr; // in millimetres
};

} // namespace pk::app
