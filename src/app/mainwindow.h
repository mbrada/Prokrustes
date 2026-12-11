#pragma once

#include "core/poster.h"

#include <QImage>
#include <QMainWindow>
#include <QString>

class QAction;
class QComboBox;
class QDoubleSpinBox;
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

    core::PosterSpec currentSpec() const;
    void updatePlan();
    void updateSummary();

    QImage m_image;
    QImage m_previewImage;
    QString m_imagePath;
    core::PosterPlan m_plan;

    PagePreview *m_preview = nullptr;
    QComboBox *m_paper = nullptr;
    QComboBox *m_orientation = nullptr;
    QDoubleSpinBox *m_posterWidth = nullptr;
    QDoubleSpinBox *m_overlap = nullptr;
    QDoubleSpinBox *m_margin = nullptr;
    QSpinBox *m_sheet = nullptr;
    QLabel *m_summary = nullptr;
    QAction *m_exportAction = nullptr;
    QAction *m_printAction = nullptr;
};

} // namespace bb::app
