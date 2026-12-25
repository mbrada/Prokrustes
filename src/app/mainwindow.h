// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "batch/batch.h"
#include "batch/data.h"
#include "batch/jobfile.h"
#include "batch/presetstore.h"
#include "core/adjust.h"
#include "core/layout.h"
#include "core/preset.h"
#include "render/colour.h"
#include "render/sheet_renderer.h"
#include "render/vectoroutput.h"

#include <QCache>
#include <QHash>
#include <QImage>
#include <QList>
#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QAction;
class QActionGroup;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QPrinter;
class QSpinBox;
class QSplitter;
class QTabWidget;
class QTimer;
class QUndoStack;

namespace pk::app {

class FieldsPanel;
class ImageList;
class LengthSpinBox;
class PagePreview;
class TextPanel;
struct ImageListState;
struct JobState;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Replaces the images with this one, read at once. No dialogs: callers decide how
    // to report the error.
    bool openImage(const QString &path, QString *error = nullptr);
    // Adds images after those in the list; they are read in the background.
    void addImages(const QStringList &paths);
    ImageList *imageList() const { return m_images; }

    // What the preview shows; Export writes its chosen sheets.
    const core::Layout &layout() const { return m_result.layout; }
    // The sheets of `layout` that Export writes and Print sends, as the field under the
    // preview chooses them ("1-3, 5", "B3"; empty for all). nullopt, with the error, when
    // the field asks for a sheet the layout does not have.
    std::optional<core::Layout> chosenSheets(const core::Layout &layout,
                                             QString *error = nullptr) const;

    ModePanel *currentPanel() const;
    // The mode of the current panel.
    core::LayoutMode currentMode() const;
    void setUnit(core::LengthUnit unit);

    // The settings on screen: the shared ones and those of the current mode.
    core::LayoutPreset currentPreset() const;
    // Shows the preset: its mode becomes the current one.
    void applyPreset(const core::LayoutPreset &preset);
    // Named presets, kept in PresetStore::defaultFolder() unless tests choose another.
    const batch::PresetStore &presetStore() const { return m_presetStore; }
    void setPresetFolder(const QString &folder);
    // The current settings under `name`, replacing the user's preset of that name.
    bool savePreset(const QString &name, QString *error = nullptr);
    bool deletePreset(const QString &name, QString *error = nullptr);
    QMenu *presetMenu() const { return m_presetMenu; }
    // Replaces the images, their crops and the settings with those of a job file;
    // the images are read in the background.
    bool openJob(const QString &path, QString *error = nullptr);
    // Keeps the images of the list, their crops and the current settings in a job file.
    bool saveJob(const QString &path, QString *error = nullptr) const;

    // The CSV file whose rows are the pieces of photos and grids, read at once; empty for
    // none. A file that cannot be read stays chosen, and the summary says why.
    QString dataFile() const;
    void setDataFile(const QString &path);
    FieldsPanel *fieldsPanel() const { return m_fields; }
    PagePreview *preview() const { return m_preview; }

    // The colour of PDFs: RGB, or CMYK with a built-in profile or a profile file.
    core::ColourSettings colourSettings() const;
    void setColourSettings(const core::ColourSettings &colour);
    // Offers a CMYK profile file among the colours and chooses it; false, with the error,
    // when it is no CMYK printer profile.
    bool chooseProfileFile(const QString &path, QString *error = nullptr);

    // The settings of the job: those every mode shares, each mode's own and the current
    // mode, by their names in the settings file ("paper/margin", "poster/overlap", "mode").
    // The undo history keeps them; the settings file keeps them too, but for what belongs
    // to one job alone, such as the title of a contact sheet.
    QVariantMap jobSettings() const;
    // Shows the settings; values that are missing or no longer valid leave their control
    // as it is.
    void setJobSettings(const QVariantMap &settings);

    // The undo history: changes of the images, of their edits and of the settings, each
    // change of the controls a step once they have settled.
    QUndoStack *undoStack() const { return m_undoStack; }
    void undo();
    void redo();

    // The images of the list as a batch takes them.
    std::vector<batch::BatchImage> batchImages() const;

    // Turns and crop of the current image; every image has its own.
    core::ImageAdjust adjust() const;
    void setAdjust(const core::ImageAdjust &adjust);
    void rotate(int quarterTurns);
    void mirror(Qt::Orientation direction);

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    // Ctrl+Z in a spin box, or in a text field with no typing to take back, undoes a step
    // of the window's history.
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // The parts of the job a step of the undo history keeps.
    enum JobPart { SettingsPart = 1, ImagesPart = 2 };

    void createActions();
    QWidget *createSettingsPanel();
    void fitModeHeight();
    QWidget *createPreviewPane();
    void showSheet(int index);
    void updateSheetControls();
    // The summary and the Export and Print actions, for the layout and the sheets chosen.
    void updateSheetRange();

    // applyPreset() for the panel of the preset's mode.
    void showPreset(const core::LayoutPreset &preset, ModePanel *panel);
    // Lays out the grid on the label sheet with this key (core::applyLabelSheet()), one
    // step of the undo history.
    void applyLabelSheet(const QString &key);
    void updatePresetMenu();
    void savePresetDialog();
    void deletePresetDialog(const QString &name);

    void openImageDialog();
    // openImage() and openJob(), which say in a dialog why a file cannot be opened.
    bool openImageOrWarn(const QString &path);
    bool openJobOrWarn(const QString &path);
    // The files opened last (app/recentfiles.h), in the File menu.
    void updateRecentMenu();
    void addImagesDialog();
    QStringList chooseImages(const QString &title);
    void currentImageChanged();
    void editImage();
    void exportPdf();
    void print();
    void printCalibrationPage();
    void sendToPrinter(QPrinter &printer, const core::Layout &layout,
                       const render::PartSource &images, const QString &title);
    void openBatchDialog();
    void openJobDialog();
    void saveJobDialog();
    void about();
    // Keeps `code` ("" for the system's) as the language for the next start, and says so.
    void chooseLanguage(const QString &code);

    void saveSettings() const;
    void restoreSettings();
    // The settings file's values, or with `job` those of jobSettings().
    QVariantMap settingsValues(bool job) const;

    // Runs `change` as one step of the undo history named `text`, which keeps the parts of
    // the job `parts` names. Within another step, it is part of that one.
    void recordEdit(const QString &text, int parts, const std::function<void()> &change);
    // A control changed: the undo history keeps it once the controls have settled.
    void settingsChanged();
    void noteSettingsChange();
    // Keeps the change of the settings since the last step as a step of its own.
    void recordSettings();
    void recordImageEdit(const ImageListState &before, const QString &text);
    void pushStep(const QString &text, const JobState &before, const JobState &after);
    // The label of the first control that differs, in the order of the controls.
    QString settingsStepName(const QVariantMap &before, const QVariantMap &after) const;
    JobState captureJob(const JobState &parts) const;
    void restoreJob(const JobState &state);
    void updateUndoActions();

    LayoutInput currentInput() const;
    void updatePaperControls();
    void updateColourControls();
    void colourChanged();
    void showProfileFile(const QString &path, const QString &name);
    void chooseProfileFileDialog();
    void updatePrintDpiControls();
    // The print resolution chosen, from the list or as a custom value.
    int printDpi() const;
    // Chooses `dpi` from the list when it is there, otherwise as a custom value.
    void setPrintDpi(int dpi);
    void updateLayout();
    // Reads the data file the fields panel names.
    void readDataFile();
    void chooseDataFileDialog();
    // The pieces of the data file for the current settings: its table, and the pictures its
    // rows name, read again when the picture column changes.
    const batch::JobData &jobData() const;
    // The pictures the data file names, after those of the current mode.
    QStringList dataPicturePaths() const;
    // The fields' boxes on the first piece of each sheet, for the preview to edit.
    void updateFieldBoxes(const LayoutInput &input);
    // A field's box dragged in the preview: one step of the undo history when it is let go.
    void dragField(int field, const QRectF &box);
    void dropField();
    // Images for the preview: thumbnails, or the current image larger; as they print in
    // CMYK when the soft proof is on.
    render::ImageSource previewImages() const;
    // The tones of the images the current mode prints, by the index its layout uses.
    std::vector<core::ImageTones> imageTones() const;
    QImage toned(const QImage &image, const core::ImageTones &tones) const;
    QImage proofed(const QImage &image) const;
    // Image files for export and printing, loaded as large as `layout` needs and passed
    // through `convert`, drawings as vectors where `output` keeps them.
    render::PartSource printImages(const core::Layout &layout,
                                   const render::ImageConversion &convert = {},
                                   render::Output output = render::Output::RgbPdf) const;
    // The most ink each picture of `layout` lays down in the CMYK PDF chosen, by the index
    // its placements call it (core::imageCoverages()): the thumbnails of the list, read at
    // the size the ink is measured at, with their tones, and the data file's pictures read
    // small. Empty for RGB, or a profile that cannot be read.
    std::vector<double> inkCoverages(const core::Layout &layout) const;
    // Whether the current mode has what it needs from the image list.
    bool hasImages() const;

    ImageList *m_images = nullptr;
    QImage m_currentPreview; // the current image, larger than its thumbnail
    QString m_currentPreviewPath;
    QString m_imageDirectory; // where the open dialog starts
    core::LengthUnit m_unit = core::LengthUnit::Millimeter;
    LayoutResult m_result;

    PagePreview *m_preview = nullptr;
    QFormLayout *m_paperForm = nullptr;
    QComboBox *m_paper = nullptr;
    LengthSpinBox *m_paperWidth = nullptr;
    LengthSpinBox *m_paperHeight = nullptr;
    QComboBox *m_orientation = nullptr;
    LengthSpinBox *m_margin = nullptr;
    QComboBox *m_printDpi = nullptr; // the usual resolutions, and Custom
    QSpinBox *m_customDpi = nullptr;  // for Custom; follows the others otherwise
    QSpinBox *m_minimumDpi = nullptr; // images below it are marked as soft
    LengthSpinBox *m_bleed = nullptr;
    QCheckBox *m_cropMarks = nullptr;
    QCheckBox *m_registrationMarks = nullptr;
    QCheckBox *m_cutLines = nullptr;
    TextPanel *m_text = nullptr;
    FieldsPanel *m_fields = nullptr;
    // The data file's table; null without one, or when it cannot be read (m_dataError).
    std::shared_ptr<const core::DataTable> m_table;
    QString m_dataError;
    mutable batch::JobData m_data; // jobData(), for the settings in m_dataKey
    mutable QString m_dataKey;
    // Small copies of the pictures the data file names, for the preview, by path.
    mutable QCache<QString, QImage> m_dataPreviews;
    bool m_draggingField = false;   // a field's box is being dragged in the preview
    QVariantMap m_settingsBeforeDrag; // the settings when the drag began
    QComboBox *m_pdfColour = nullptr;
    int m_pdfColourIndex = 0; // the last colour chosen, for when choosing a file fails
    QComboBox *m_intent = nullptr;
    QCheckBox *m_blackPoint = nullptr;
    // The ink limit, the profile's own unless the user sets another (core/ink.h).
    QSpinBox *m_inkLimit = nullptr;
    QCheckBox *m_reduceInk = nullptr;
    // The CMYK profile chosen; invalid for RGB or a profile file that cannot be read.
    render::OutputProfile m_outputProfile;
    // The ink limit of the profile chosen (or the default one for RGB), which m_inkLimit
    // follows while it shows it; 0 before there is one.
    int m_profileInkLimit = 0;
    // The data file's pictures as small as their ink is measured at, by path; null for
    // those that are not CMYK.
    mutable QHash<QString, QImage> m_inkSamples;
    QAction *m_softProofAction = nullptr;
    QAction *m_gamutWarningAction = nullptr;
    render::ColourConverter m_proof; // valid while the preview shows a soft proof
    // Copies of the preview's pictures as toned and soft-proofed, by the cache key of the
    // picture they come from (and the tones); each costs its size in KiB, so that the
    // large preview of the current image and the thumbnails share one budget.
    mutable QCache<qint64, QImage> m_proofs;
    mutable QCache<QString, QImage> m_toned;
    QTabWidget *m_modes = nullptr;
    QList<ModePanel *> m_panels;
    QSpinBox *m_sheet = nullptr;
    QLabel *m_sheetCount = nullptr;
    QLabel *m_proofLabel = nullptr;
    QLineEdit *m_sheetRange = nullptr; // the sheets to export and print; empty for all
    QAction *m_sheetRangeWarning = nullptr; // in the field, when it asks for too much
    bool m_layoutReady = false; // the layout can be exported and printed
    QAction *m_previousSheet = nullptr;
    QAction *m_nextSheet = nullptr;
    QLabel *m_summary = nullptr;
    QSplitter *m_splitter = nullptr;
    QAction *m_exportAction = nullptr;
    QAction *m_printAction = nullptr;
    QAction *m_batchAction = nullptr;
    QAction *m_saveJobAction = nullptr;
    QList<QAction *> m_imageActions; // need a current image
    QActionGroup *m_unitActions = nullptr;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_presetMenu = nullptr;
    batch::PresetStore m_presetStore;
    bool m_applyingPreset = false; // one layout after all controls changed
    QUndoStack *m_undoStack = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    QTimer *m_settingsTimer = nullptr; // records a change of the controls once they settle
    QVariantMap m_recordedSettings;    // the settings as the undo history last kept them
    bool m_recording = false; // changes of the controls are the user's, for the history
    bool m_editing = false;   // within recordEdit()
};

} // namespace pk::app
