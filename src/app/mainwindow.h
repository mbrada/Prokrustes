// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/adjust.h"
#include "core/layout.h"

#include <QImage>
#include <QList>
#include <QMainWindow>
#include <QString>

class QAction;
class QActionGroup;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QSpinBox;
class QSplitter;
class QTabWidget;

namespace bb::app {

class LengthSpinBox;
class PagePreview;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

    // No dialogs: callers decide how to report the error.
    bool openImage(const QString &path, QString *error = nullptr);

    // What the preview shows and Export writes.
    const core::Layout &layout() const { return m_result.layout; }

    ModePanel *currentPanel() const;
    void setUnit(core::LengthUnit unit);

    // Turns and crop of the open image; opening another image resets them.
    const core::ImageAdjust &adjust() const { return m_adjust; }
    void setAdjust(const core::ImageAdjust &adjust);
    void rotate(int quarterTurns);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void createActions();
    QWidget *createSettingsPanel();

    void openImageDialog();
    void cropImage();
    void exportPdf();
    void print();
    void about();

    void saveSettings() const;
    void restoreSettings();

    LayoutInput currentInput() const;
    void updatePaperControls();
    void updateLayout();

    QImage m_image;
    QImage m_previewImage;
    QString m_imagePath;
    QString m_imageDirectory; // where the open dialog starts
    core::ImageAdjust m_adjust;
    core::LengthUnit m_unit = core::LengthUnit::Millimeter;
    LayoutResult m_result;

    PagePreview *m_preview = nullptr;
    QFormLayout *m_paperForm = nullptr;
    QComboBox *m_paper = nullptr;
    LengthSpinBox *m_paperWidth = nullptr;
    LengthSpinBox *m_paperHeight = nullptr;
    QComboBox *m_orientation = nullptr;
    LengthSpinBox *m_margin = nullptr;
    LengthSpinBox *m_bleed = nullptr;
    QCheckBox *m_cropMarks = nullptr;
    QCheckBox *m_registrationMarks = nullptr;
    QTabWidget *m_modes = nullptr;
    QList<ModePanel *> m_panels;
    QSpinBox *m_sheet = nullptr;
    QLabel *m_summary = nullptr;
    QSplitter *m_splitter = nullptr;
    QAction *m_exportAction = nullptr;
    QAction *m_printAction = nullptr;
    QList<QAction *> m_imageActions; // need an open image
    QActionGroup *m_unitActions = nullptr;
};

} // namespace bb::app
