// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/gridpanel.h"

#include "app/lengthspinbox.h"
#include "core/fit.h"
#include "core/paper.h"
#include "core/resolution.h"
#include "core/units.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QSettings>
#include <QSpinBox>

#include <algorithm>
#include <cmath>
#include <limits>

namespace bb::app {
namespace {

const QString kCount = QStringLiteral("count");
const QString kCustom = QStringLiteral("custom");
const QString kFill = QStringLiteral("fill");
const QString kFit = QStringLiteral("fit");

// Common print sizes for cells: key for parsePaperSize() and label.
struct CellSize
{
    const char *key;
    const char *label;
};

constexpr CellSize kCellSizes[] = {
    {"9x13cm", "9 × 13 cm"},   {"10x15cm", "10 × 15 cm"}, {"13x18cm", "13 × 18 cm"},
    {"15x20cm", "15 × 20 cm"}, {"35x45mm", "3.5 × 4.5 cm (passport)"},
    {"4x6in", "4 × 6 in"},     {"5x7in", "5 × 7 in"},
};

constexpr int kMaxCells = 50;
constexpr double kDefaultCellWidthMm = 90.0;
constexpr double kDefaultCellHeightMm = 130.0;

QSpinBox *createCountBox(const QString &name, int value)
{
    auto *box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(1, kMaxCells);
    box->setValue(value);
    return box;
}

LengthSpinBox *createLengthBox(const QString &name, double minimumMm, double maximumMm,
                               double valueMm)
{
    auto *box = new LengthSpinBox;
    box->setObjectName(name);
    box->setPointRange(core::mmToPt(minimumMm), core::mmToPt(maximumMm));
    box->setPoints(core::mmToPt(valueMm));
    return box;
}

} // namespace

GridPanel::GridPanel(QWidget *parent)
    : ModePanel(parent)
{
    m_cells = new QComboBox;
    m_cells->setObjectName(QStringLiteral("gridCells"));
    m_cells->addItem(tr("Columns and rows"), kCount);
    for (const CellSize &size : kCellSizes)
        m_cells->addItem(QString::fromUtf8(size.label), QString::fromLatin1(size.key));
    m_cells->addItem(tr("Custom size"), kCustom);
    m_cells->setToolTip(tr("Columns and rows share the sheet; a print size fits on it as "
                           "often as it can."));

    m_columns = createCountBox(QStringLiteral("gridColumns"), 2);
    m_rows = createCountBox(QStringLiteral("gridRows"), 2);
    m_cellWidth = createLengthBox(QStringLiteral("gridCellWidth"), 5.0, 2000.0,
                                  kDefaultCellWidthMm);
    m_cellHeight = createLengthBox(QStringLiteral("gridCellHeight"), 5.0, 2000.0,
                                   kDefaultCellHeightMm);
    m_gap = createLengthBox(QStringLiteral("gridGap"), 0.0, 100.0, 0.0);
    m_gap->setToolTip(tr("Paper between photos. With none, one cut separates two photos; "
                         "with a bleed, a gap needs at least twice the bleed."));

    m_sizing = new QComboBox;
    m_sizing->setObjectName(QStringLiteral("gridSizing"));
    m_sizing->addItem(tr("Fill the cell"), kFill);
    m_sizing->addItem(tr("Whole photo"), kFit);
    m_sizing->setToolTip(tr("Filling cuts each photo to the shape of its cell; the whole "
                            "photo leaves paper beside it."));

    m_autoRotate = new QCheckBox(tr("Turn photos to fit"));
    m_autoRotate->setObjectName(QStringLiteral("gridAutoRotate"));
    m_autoRotate->setChecked(true);
    m_autoRotate->setToolTip(tr("Turns a photo that lies the other way than its cell, and "
                                "lets cells of a print size lie either way to fit more."));

    m_form = new QFormLayout(this);
    m_form->addRow(tr("Cells:"), m_cells);
    m_form->addRow(tr("Columns:"), m_columns);
    m_form->addRow(tr("Rows:"), m_rows);
    m_form->addRow(tr("Width:"), m_cellWidth);
    m_form->addRow(tr("Height:"), m_cellHeight);
    m_form->addRow(tr("Gap:"), m_gap);
    m_form->addRow(tr("Photo:"), m_sizing);
    m_form->addRow(m_autoRotate);
    updateCellControls();

    connect(m_cells, &QComboBox::currentIndexChanged, this, [this] {
        updateCellControls();
        emit changed();
    });
    for (QSpinBox *box : {m_columns, m_rows})
        connect(box, &QSpinBox::valueChanged, this, &ModePanel::changed);
    for (LengthSpinBox *box : {m_cellWidth, m_cellHeight, m_gap})
        connect(box, &LengthSpinBox::pointsChanged, this, &ModePanel::changed);
    connect(m_sizing, &QComboBox::currentIndexChanged, this, &ModePanel::changed);
    connect(m_autoRotate, &QCheckBox::toggled, this, &ModePanel::changed);
}

QString GridPanel::key() const
{
    return QStringLiteral("grid");
}

QString GridPanel::title() const
{
    return tr("Grid");
}

QString GridPanel::autoOrientationText() const
{
    return tr("Automatic (most photos)");
}

bool GridPanel::usesAllImages() const
{
    return true;
}

void GridPanel::updateCellControls()
{
    const QString cells = m_cells->currentData().toString();
    m_form->setRowVisible(m_columns, cells == kCount);
    m_form->setRowVisible(m_rows, cells == kCount);
    m_form->setRowVisible(m_cellWidth, cells == kCustom);
    m_form->setRowVisible(m_cellHeight, cells == kCustom);
}

void GridPanel::writePreset(core::LayoutPreset &preset) const
{
    preset.mode = core::LayoutMode::Grid;
    core::GridSettings &grid = preset.grid;
    grid.cells.gap = m_gap->points();
    grid.sizing = m_sizing->currentData().toString() == kFit ? core::CellSizing::Fit
                                                             : core::CellSizing::Fill;
    grid.autoRotate = m_autoRotate->isChecked();
    grid.cells.columns = m_columns->value();
    grid.cells.rows = m_rows->value();
    const QString cells = m_cells->currentData().toString();
    grid.cells.cells = cells == kCount ? core::GridCells::Count : core::GridCells::Size;
    grid.cells.cellSize = cells == kCount || cells == kCustom
                              ? QSizeF(m_cellWidth->points(), m_cellHeight->points())
                              : core::parsePaperSize(cells).value_or(QSizeF());
}

void GridPanel::readPreset(const core::LayoutPreset &preset)
{
    const core::GridSettings &grid = preset.grid;
    m_columns->setValue(grid.cells.columns);
    m_rows->setValue(grid.cells.rows);
    m_cellWidth->setPoints(grid.cells.cellSize.width());
    m_cellHeight->setPoints(grid.cells.cellSize.height());
    m_gap->setPoints(grid.cells.gap);
    restoreComboData(m_sizing, grid.sizing == core::CellSizing::Fit ? kFit : kFill);
    m_autoRotate->setChecked(grid.autoRotate);
    QString cells = kCount;
    if (grid.cells.cells == core::GridCells::Size) {
        // Without auto-rotation a cell lies as given, so it must match that way.
        const QString key = sizeKey(kCellSizes, grid.cells.cellSize, grid.autoRotate);
        cells = key.isEmpty() ? kCustom : key;
    }
    restoreComboData(m_cells, cells);
}

core::GridPlan GridPanel::plan(const LayoutInput &input) const
{
    return core::planGrid(preset(input), typicalAspectRatio(input));
}

LayoutResult GridPanel::compute(const LayoutInput &input) const
{
    const core::GridPlan plan = this->plan(input);
    const std::vector<core::GridImage> images = gridImages(input);
    LayoutResult result;
    result.layout = core::gridLayout(plan, images, input.marks);
    if (!plan.isValid()) {
        result.summary = plan.error;
        return result;
    }
    result.printSize = plan.cellSize;

    const int photos = static_cast<int>(images.size());
    const int sheets = result.layout.sheetCount();
    QString text = tr("Cells %1, %2 × %3 on a %4 sheet\n")
                       .arg(formatSize(plan.cellSize, input.unit))
                       .arg(plan.columns)
                       .arg(plan.rows)
                       .arg(plan.orientation == core::Orientation::Portrait ? tr("portrait")
                                                                            : tr("landscape"));
    text += (photos == 1 ? tr("1 photo") : tr("%1 photos").arg(photos))
            + (sheets == 1 ? tr(" on 1 sheet") : tr(" on %1 sheets").arg(sheets));

    double lowest = std::numeric_limits<double>::infinity();
    bool missingMarks = false;
    for (const core::Sheet &sheet : result.layout.sheets) {
        for (const core::Placement &placement : sheet.placements) {
            const QSizeF pixels = images[static_cast<size_t>(placement.image)].size;
            lowest = std::min(lowest, core::placementDpi(placement, pixels));
        }
        missingMarks |= input.marks.cropMarks && !sheet.placements.empty()
                        && sheet.cropMarks.empty();
    }
    if (std::isfinite(lowest)) {
        text += tr(", %1 dpi or finer").arg(lowest, 0, 'f', 0);
        text += lowResolutionNote(lowest);
    }
    if (missingMarks)
        text += tr("\nThe grid leaves no room for crop marks in the margins: try cut lines.");
    text += unreadImagesNote(input);
    result.summary = text;
    return result;
}

double GridPanel::frameAspect(const LayoutInput &input) const
{
    if (m_sizing->currentData().toString() == kFit)
        return 0.0;
    const core::GridPlan plan = this->plan(input);
    if (!plan.isValid())
        return 0.0;
    // The cell as the current photo will lie in it.
    const QSizeF cell = plan.cellSize;
    const double aspect = input.aspectRatio();
    const bool turned = plan.autoRotate && aspect > 0.0 && core::orientationsDiffer(aspect, cell);
    return turned ? cell.height() / cell.width() : cell.width() / cell.height();
}

void GridPanel::saveSettings(QSettings &settings) const
{
    settings.setValue(QStringLiteral("cells"), m_cells->currentData());
    settings.setValue(QStringLiteral("columns"), m_columns->value());
    settings.setValue(QStringLiteral("rows"), m_rows->value());
    settings.setValue(QStringLiteral("cellWidth"), m_cellWidth->points());
    settings.setValue(QStringLiteral("cellHeight"), m_cellHeight->points());
    settings.setValue(QStringLiteral("gap"), m_gap->points());
    settings.setValue(QStringLiteral("sizing"), m_sizing->currentData());
    settings.setValue(QStringLiteral("autoRotate"), m_autoRotate->isChecked());
}

void GridPanel::restoreSettings(const QSettings &settings)
{
    restoreComboData(m_cells, settings.value(QStringLiteral("cells")));
    if (settings.contains(QStringLiteral("columns")))
        m_columns->setValue(settings.value(QStringLiteral("columns")).toInt());
    if (settings.contains(QStringLiteral("rows")))
        m_rows->setValue(settings.value(QStringLiteral("rows")).toInt());
    if (settings.contains(QStringLiteral("cellWidth")))
        m_cellWidth->setPoints(settings.value(QStringLiteral("cellWidth")).toDouble());
    if (settings.contains(QStringLiteral("cellHeight")))
        m_cellHeight->setPoints(settings.value(QStringLiteral("cellHeight")).toDouble());
    if (settings.contains(QStringLiteral("gap")))
        m_gap->setPoints(settings.value(QStringLiteral("gap")).toDouble());
    restoreComboData(m_sizing, settings.value(QStringLiteral("sizing")));
    if (settings.contains(QStringLiteral("autoRotate")))
        m_autoRotate->setChecked(settings.value(QStringLiteral("autoRotate")).toBool());
}

} // namespace bb::app
