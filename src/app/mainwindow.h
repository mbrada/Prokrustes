// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/poster.h"

#include <QImage>
#include <QMainWindow>
#include <QString>

class QAction;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QSpinBox;

namespace bb::app {

class PagePreview;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

    // No dialogs: callers decide how to report the error.
    bool openImage(const QString &path, QString *error = nullptr);
    const core::PosterPlan &plan() const { return m_plan; }

private:
    void createActions();
    QWidget *createSettingsPanel();

    void openImageDialog();
    void exportPdf();
    void print();
    void about();

    enum class SizeMode { PosterWidth, FitToSheets };
    SizeMode sizeMode() const;

    core::PosterSpec currentSpec() const;
    core::PosterPlan computePlan(const core::PosterSpec &spec) const;
    void updateSizeControls();
    void updatePlan();
    void updateSummary();

    QImage m_image;
    QImage m_previewImage;
    QString m_imagePath;
    QString m_imageDirectory; // where the open dialog starts
    core::PosterPlan m_plan;

    PagePreview *m_preview = nullptr;
    QFormLayout *m_form = nullptr;
    QComboBox *m_paper = nullptr;
    QComboBox *m_orientation = nullptr;
    QComboBox *m_sizeMode = nullptr;
    QDoubleSpinBox *m_posterWidth = nullptr;
    QSpinBox *m_sheetsAcross = nullptr;
    QSpinBox *m_sheetsDown = nullptr;
    QDoubleSpinBox *m_overlap = nullptr;
    QDoubleSpinBox *m_margin = nullptr;
    QSpinBox *m_sheet = nullptr;
    QLabel *m_summary = nullptr;
    QAction *m_exportAction = nullptr;
    QAction *m_printAction = nullptr;
};

} // namespace bb::app
