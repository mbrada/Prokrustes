// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/contact.h"

class QCheckBox;
class QLineEdit;
class QSpinBox;

namespace cs::app {

class LengthSpinBox;

// An overview of every image of the list: small photos with their file names, and a
// header with a title and the page number.
class ContactPanel : public ModePanel
{
    Q_OBJECT

public:
    explicit ContactPanel(QWidget *parent = nullptr);

    QString key() const override;
    QString title() const override;
    QString autoOrientationText() const override;
    LayoutResult compute(const LayoutInput &input) const override;
    void writePreset(core::LayoutPreset &preset) const override;
    void readPreset(const core::LayoutPreset &preset) override;
    bool usesAllImages() const override;
    MarkSupport markSupport() const override;
    QVariantMap settings() const override;
    void setSettings(const QVariantMap &settings) override;
    std::vector<SettingName> settingNames() const override;
    // The title belongs to one job: the undo history keeps it, the settings do not.
    QVariantMap jobSettings() const override;
    void setJobSettings(const QVariantMap &settings) override;

    core::ContactPlan plan(const LayoutInput &input) const;

private:
    QSpinBox *m_columns = nullptr;
    QSpinBox *m_rows = nullptr;
    LengthSpinBox *m_gap = nullptr;
    QCheckBox *m_captions = nullptr;
    QLineEdit *m_title = nullptr;
};

} // namespace cs::app
