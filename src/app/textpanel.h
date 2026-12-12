// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/text.h"

#include <QGroupBox>
#include <QVariantMap>

#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLineEdit;
class QSpinBox;

namespace pk::app {

// The text printed over the pictures, which every mode shares: a caption on each photo
// and a watermark across it.
class TextPanel : public QGroupBox
{
    Q_OBJECT

public:
    explicit TextPanel(QWidget *parent = nullptr);

    core::TextSettings textSettings() const;
    void setTextSettings(const core::TextSettings &text);

    // Which of its settings the current mode prints (core::printsCaptions(),
    // core::printsWatermark()); the others are disabled.
    void setSupport(bool captions, bool watermark);

    // The settings by name, as the window keeps them between runs, and their labels in the
    // order of the controls, for the undo history.
    QVariantMap settings() const;
    void setSettings(const QVariantMap &settings);
    std::vector<SettingName> settingNames() const;

signals:
    void changed();

private:
    void updateControls();

    QFormLayout *m_form = nullptr;
    QComboBox *m_caption = nullptr;
    QLineEdit *m_captionText = nullptr;
    QComboBox *m_position = nullptr;
    QDoubleSpinBox *m_size = nullptr;
    QComboBox *m_captionColour = nullptr;
    QLineEdit *m_watermark = nullptr;
    QComboBox *m_watermarkColour = nullptr;
    QSpinBox *m_opacity = nullptr;
};

} // namespace pk::app
