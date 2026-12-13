// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/gridpanel.h"

#include "app/lengthspinbox.h"
#include "core/fit.h"
#include "core/labels.h"
#include "core/paper.h"
#include "core/resolution.h"
#include "core/units.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>

#include <algorithm>

namespace pk::app {
namespace {

const QString kCount = QStringLiteral("count");
const QString kNoBacks = QStringLiteral("none");
const QString kCustom = QStringLiteral("custom");
const QString kPlaced = QStringLiteral("placed");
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
    {"85x55mm", "8.5 × 5.5 cm (business card)"},
    {"4x6in", "4 × 6 in"},     {"5x7in", "5 × 7 in"},
    {"3.5x2in", "3.5 × 2 in (business card)"},
};

constexpr double kDefaultCellWidthMm = 90.0;
constexpr double kDefaultCellHeightMm = 130.0;

QSpinBox *createCountBox(const QString &name, int value)
{
    auto *box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(1, core::kMaxGridCells);
    box->setValue(value);
    return box;
}

} // namespace

GridPanel::GridPanel(QWidget *parent)
    : ModePanel(parent)
{
    // Shows the sheet whose labels the settings lay out, which choosing one sets, or none.
    m_labelSheet = new QComboBox;
    m_labelSheet->setObjectName(QStringLiteral("gridLabelSheet"));
    m_labelSheet->setPlaceholderText(tr("None", "label sheet"));
    // The names are long: the box stays as narrow as the others, its list shows them whole.
    m_labelSheet->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_labelSheet->setMinimumContentsLength(16);
    const char *paper = nullptr;
    for (const core::LabelSheet &sheet : core::labelSheets()) {
        if (paper && qstrcmp(paper, sheet.paper) != 0)
            m_labelSheet->insertSeparator(m_labelSheet->count());
        paper = sheet.paper;
        const QString name = core::labelSheetName(sheet);
        m_labelSheet->addItem(name, sheet.key());
        m_labelSheet->setItemData(m_labelSheet->count() - 1,
                                  tr("%1\nSheets laid out alike: %2")
                                      .arg(name, sheet.codeList().join(QStringLiteral(", "))),
                                  Qt::ToolTipRole);
    }
    m_labelSheet->view()->setMinimumWidth(m_labelSheet->view()->sizeHintForColumn(0));
    m_labelSheet->setCurrentIndex(-1);
    m_labelSheet->setToolTip(tr("A sheet of labels: sets the paper, the margin, the cells and "
                                "the gaps between them to where its labels are, with no bleed "
                                "and no marks. Settings that lay out no listed sheet show "
                                "None."));

    m_cells = new QComboBox;
    m_cells->setObjectName(QStringLiteral("gridCells"));
    m_cells->addItem(tr("Columns and rows"), kCount);
    for (const CellSize &size : kCellSizes)
        m_cells->addItem(QString::fromUtf8(size.label), QString::fromLatin1(size.key));
    m_cells->addItem(tr("Custom size"), kCustom);
    m_cells->addItem(tr("Size and place (labels)"), kPlaced);
    m_cells->setToolTip(tr("Columns and rows share the sheet; a print size fits on it as "
                           "often as it can; size and place puts columns and rows of cells "
                           "of a size where a sheet of labels has its labels."));

    m_columns = createCountBox(QStringLiteral("gridColumns"), 2);
    m_rows = createCountBox(QStringLiteral("gridRows"), 2);
    m_cellWidth = createLengthBox(QStringLiteral("gridCellWidth"), core::kMinCellSide,
                                  core::kMaxCellSide, core::mmToPt(kDefaultCellWidthMm));
    m_cellHeight = createLengthBox(QStringLiteral("gridCellHeight"), core::kMinCellSide,
                                   core::kMaxCellSide, core::mmToPt(kDefaultCellHeightMm));
    m_columnGap = createLengthBox(QStringLiteral("gridGap"), 0.0, core::kMaxGridGap, 0.0);
    m_rowGap = createLengthBox(QStringLiteral("gridRowGap"), 0.0, core::kMaxGridGap, 0.0);
    for (LengthSpinBox *box : {m_columnGap, m_rowGap}) {
        box->setToolTip(tr("Paper between photos. With none, one cut separates two photos; "
                           "with a bleed, a gap needs at least twice the bleed."));
    }
    m_firstLeft = createLengthBox(QStringLiteral("gridFirstLeft"), 0.0, core::kMaxCellOffset,
                                  core::mmToPt(10.0));
    m_firstTop = createLengthBox(QStringLiteral("gridFirstTop"), 0.0, core::kMaxCellOffset,
                                 core::mmToPt(10.0));
    m_firstLeft->setToolTip(tr("From the sheet's left edge to the first column of cells."));
    m_firstTop->setToolTip(tr("From the sheet's top edge to the first row of cells."));
    m_firstCell = new QWidget;
    auto *firstRow = new QHBoxLayout(m_firstCell);
    firstRow->setContentsMargins(0, 0, 0, 0);
    firstRow->addWidget(m_firstLeft, 1);
    firstRow->addWidget(new QLabel(tr("from left")));
    firstRow->addWidget(m_firstTop, 1);
    firstRow->addWidget(new QLabel(tr("from top")));

    m_sizing = new QComboBox;
    m_sizing->setObjectName(QStringLiteral("gridSizing"));
    m_sizing->addItem(tr("Fill the cell"), kFill);
    m_sizing->addItem(tr("Whole photo"), kFit);
    m_sizing->setToolTip(tr("Filling cuts each photo to the shape of its cell; the whole "
                            "photo leaves paper beside it."));

    m_copies = new QSpinBox;
    m_copies->setObjectName(QStringLiteral("gridCopies"));
    m_copies->setRange(1, core::kMaxCopies);
    m_copies->setToolTip(tr("How many cells each photo gets: more than one for business "
                            "cards, labels or ID photos."));
    m_fillSheets = new QCheckBox(tr("A sheet of each"));
    m_fillSheets->setObjectName(QStringLiteral("gridFillSheets"));
    m_fillSheets->setToolTip(tr("Fills a whole sheet with each photo."));
    auto *copiesRow = new QHBoxLayout;
    copiesRow->addWidget(m_copies);
    copiesRow->addWidget(m_fillSheets, 1);

    m_autoRotate = new QCheckBox(tr("Turn photos to fit"));
    m_autoRotate->setObjectName(QStringLiteral("gridAutoRotate"));
    m_autoRotate->setChecked(true);
    m_autoRotate->setToolTip(tr("Turns a photo that lies the other way than its cell, and "
                                "lets cells of a print size lie either way to fit more."));
    m_mixed = new QCheckBox(tr("Mix portrait and landscape cells"));
    m_mixed->setObjectName(QStringLiteral("gridMixed"));
    m_mixed->setToolTip(tr("Lays some cells the other way, in a second grid beside the first, "
                           "when that fits more on a sheet. A cut across the sheet parts the "
                           "two grids. For cells of a print size, with photos turning to fit."));

    m_backs = new QComboBox;
    m_backs->setObjectName(QStringLiteral("gridBacks"));
    m_backs->addItem(tr("None"), kNoBacks);
    m_backs->addItem(tr("The last image on every back"),
                     core::backImagesKey(core::BackImages::Last));
    m_backs->addItem(tr("Every second image (front, back, …)"),
                     core::backImagesKey(core::BackImages::Pairs));
    m_backs->setToolTip(tr("Prints a back behind every photo, on the other side of the paper: "
                           "one picture for all of them, such as the back of a business card, "
                           "or each photo's next one in the list, such as the pages of a PDF "
                           "with front and back."));
    m_flip = new QComboBox;
    m_flip->setObjectName(QStringLiteral("gridFlip"));
    m_flip->addItem(tr("Long edge"), core::duplexFlipKey(core::DuplexFlip::LongEdge));
    m_flip->addItem(tr("Short edge"), core::duplexFlipKey(core::DuplexFlip::ShortEdge));
    m_flip->setToolTip(tr("The edge the printer turns the paper over on for its second side, "
                          "as its two-sided printing calls it. Each back lies behind its photo "
                          "and reads upright when the cut piece is turned over sideways, as "
                          "business cards are."));
    m_backRight = createLengthBox(QStringLiteral("gridBackRight"), -core::kMaxBackOffset,
                                  core::kMaxBackOffset, 0.0);
    m_backDown = createLengthBox(QStringLiteral("gridBackDown"), -core::kMaxBackOffset,
                                 core::kMaxBackOffset, 0.0);
    m_backRight->setToolTip(tr("Moves everything on the backs to the right, as you look at "
                               "the back; a negative length moves it to the left. For a "
                               "printer that prints the second side off."));
    m_backDown->setToolTip(tr("Moves everything on the backs down, as you look at the back; "
                              "a negative length moves it up. For a printer that prints the "
                              "second side off."));
    m_backOffset = new QWidget;
    auto *offsetRow = new QHBoxLayout(m_backOffset);
    offsetRow->setContentsMargins(0, 0, 0, 0);
    offsetRow->addWidget(m_backRight, 1);
    offsetRow->addWidget(new QLabel(tr("right")));
    offsetRow->addWidget(m_backDown, 1);
    offsetRow->addWidget(new QLabel(tr("down")));

    m_form = new QFormLayout(this);
    m_form->addRow(tr("Label sheet:"), m_labelSheet);
    m_form->addRow(tr("Cells:"), m_cells);
    m_form->addRow(tr("Columns:"), m_columns);
    m_form->addRow(tr("Rows:"), m_rows);
    m_form->addRow(tr("Width:"), m_cellWidth);
    m_form->addRow(tr("Height:"), m_cellHeight);
    m_form->addRow(tr("Between columns:"), m_columnGap);
    m_form->addRow(tr("Between rows:"), m_rowGap);
    m_form->addRow(tr("First cell:"), m_firstCell);
    m_form->addRow(tr("Photo:"), m_sizing);
    m_form->addRow(tr("Copies:"), copiesRow);
    m_form->addRow(m_autoRotate);
    m_form->addRow(m_mixed);
    m_form->addRow(tr("Backs:"), m_backs);
    m_form->addRow(tr("Turn over on:"), m_flip);
    m_form->addRow(tr("Move backs:"), m_backOffset);
    updateCellControls();
    updateBackControls();

    connect(m_labelSheet, &QComboBox::activated, this, [this](int index) {
        const QString key = m_labelSheet->itemData(index).toString();
        if (!key.isEmpty())
            emit labelSheetChosen(key);
    });
    connect(m_cells, &QComboBox::currentIndexChanged, this, [this] {
        updateCellControls();
        emit changed();
    });
    for (QSpinBox *box : {m_columns, m_rows, m_copies})
        connect(box, &QSpinBox::valueChanged, this, &ModePanel::changed);
    for (LengthSpinBox *box :
         {m_cellWidth, m_cellHeight, m_columnGap, m_rowGap, m_firstLeft, m_firstTop})
        connect(box, &LengthSpinBox::pointsChanged, this, &ModePanel::changed);
    connect(m_sizing, &QComboBox::currentIndexChanged, this, &ModePanel::changed);
    connect(m_fillSheets, &QCheckBox::toggled, this, [this](bool fill) {
        m_copies->setEnabled(!fill && m_fillSheets->isEnabled());
        emit changed();
    });
    connect(m_autoRotate, &QCheckBox::toggled, this, [this] {
        updateCellControls();
        emit changed();
    });
    connect(m_mixed, &QCheckBox::toggled, this, &ModePanel::changed);
    connect(m_backs, &QComboBox::currentIndexChanged, this, [this] {
        updateBackControls();
        emit changed();
    });
    connect(m_flip, &QComboBox::currentIndexChanged, this, &ModePanel::changed);
    for (LengthSpinBox *box : {m_backRight, m_backDown})
        connect(box, &LengthSpinBox::pointsChanged, this, &ModePanel::changed);
}

core::LayoutMode GridPanel::mode() const
{
    return core::LayoutMode::Grid;
}

QString GridPanel::title() const
{
    return tr("Grid");
}

QString GridPanel::autoOrientationText() const
{
    return tr("Automatic (most photos)");
}

void GridPanel::updateCellControls()
{
    const QString cells = m_cells->currentData().toString();
    const bool placed = cells == kPlaced;
    m_form->setRowVisible(m_columns, cells == kCount || placed);
    m_form->setRowVisible(m_rows, cells == kCount || placed);
    m_form->setRowVisible(m_cellWidth, cells == kCustom || placed);
    m_form->setRowVisible(m_cellHeight, cells == kCustom || placed);
    m_form->setRowVisible(m_firstCell, placed);
    // Placed cells lie where they are put, as counted ones share the sheet.
    m_mixed->setEnabled(cells != kCount && !placed && m_autoRotate->isChecked());
}

void GridPanel::updateBackControls()
{
    const bool on = m_backs->currentData().toString() != kNoBacks;
    m_form->setRowVisible(m_flip, on);
    m_form->setRowVisible(m_backOffset, on);
}

int GridPanel::copies() const
{
    return m_fillSheets->isChecked() ? core::kFillSheet : m_copies->value();
}

core::BackSettings GridPanel::backs() const
{
    core::BackSettings backs;
    backs.images = core::backImagesFromKey(m_backs->currentData().toString())
                       .value_or(core::BackImages::None);
    backs.flip = core::duplexFlipFromKey(m_flip->currentData().toString())
                     .value_or(core::DuplexFlip::LongEdge);
    backs.offset = QPointF(m_backRight->points(), m_backDown->points());
    return backs;
}

void GridPanel::writePreset(core::LayoutPreset &preset) const
{
    preset.mode = mode();
    core::GridSettings &grid = preset.grid;
    grid.cells.columnGap = m_columnGap->points();
    grid.cells.rowGap = m_rowGap->points();
    grid.copies = copies();
    grid.sizing = m_sizing->currentData().toString() == kFit ? core::CellSizing::Fit
                                                             : core::CellSizing::Fill;
    grid.autoRotate = m_autoRotate->isChecked();
    grid.mixedOrientation = m_mixed->isChecked();
    grid.backs = backs();
    grid.cells.columns = m_columns->value();
    grid.cells.rows = m_rows->value();
    grid.cells.firstCell = QPointF(m_firstLeft->points(), m_firstTop->points());
    const QString cells = m_cells->currentData().toString();
    grid.cells.cells = cells == kCount    ? core::GridCells::Count
                       : cells == kPlaced ? core::GridCells::Placed
                                          : core::GridCells::Size;
    grid.cells.cellSize = cells == kCount || cells == kCustom || cells == kPlaced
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
    m_columnGap->setPoints(grid.cells.columnGap);
    m_rowGap->setPoints(grid.cells.rowGap);
    m_firstLeft->setPoints(grid.cells.firstCell.x());
    m_firstTop->setPoints(grid.cells.firstCell.y());
    m_fillSheets->setChecked(grid.copies == core::kFillSheet);
    if (grid.copies != core::kFillSheet)
        m_copies->setValue(grid.copies);
    restoreComboData(m_sizing, grid.sizing == core::CellSizing::Fit ? kFit : kFill);
    m_autoRotate->setChecked(grid.autoRotate);
    m_mixed->setChecked(grid.mixedOrientation);
    restoreComboData(m_backs, core::backImagesKey(grid.backs.images));
    restoreComboData(m_flip, core::duplexFlipKey(grid.backs.flip));
    m_backRight->setPoints(grid.backs.offset.x());
    m_backDown->setPoints(grid.backs.offset.y());
    QString cells = grid.cells.cells == core::GridCells::Placed ? kPlaced : kCount;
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
    const core::BackSettings backs = this->backs();
    LayoutResult result;
    result.layout = layout(input);
    if (!plan.isValid()) {
        result.summary = plan.error;
        return result;
    }
    result.fromRows = core::laysOutRows(mode(), input.data);
    const core::DuplexImages sides =
        core::duplexImages(static_cast<int>(images.size()), backs.images);
    if (backs.isOn()) {
        for (size_t i = 0; i < images.size(); ++i) {
            if (std::find(sides.fronts.begin(), sides.fronts.end(), static_cast<int>(i))
                == sides.fronts.end())
                result.backImages.push_back(static_cast<int>(i));
        }
    }
    if (!result.layout.isValid()) {
        result.summary = result.layout.error + fieldsSummary(input, result.layout);
        return result;
    }
    result.printSize = plan.cellSize;

    const int photos = static_cast<int>(sides.fronts.size());
    // A sheet printed on both sides is two sheets of the layout.
    const int sheets = result.layout.sheetCount() / (backs.isOn() ? 2 : 1);
    const QString orientation = plan.orientation == core::Orientation::Portrait
                                    ? tr("portrait")
                                    : tr("landscape");
    QString text;
    if (plan.mixesOrientations()) {
        const core::GridBlock &turned = plan.blocks[1];
        text = tr("Cells %1, %2 × %3 and %4 × %5 turned on a %6 sheet\n")
                   .arg(formatSize(plan.cellSize, input.unit))
                   .arg(plan.columns)
                   .arg(plan.rows)
                   .arg(turned.columns)
                   .arg(turned.rows)
                   .arg(orientation);
    } else {
        text = tr("Cells %1, %2 × %3 on a %4 sheet\n")
                   .arg(formatSize(plan.cellSize, input.unit))
                   .arg(plan.columns)
                   .arg(plan.rows)
                   .arg(orientation);
    }
    if (result.fromRows) {
        // "24 cards from names.csv": the copies have no say.
        const int rows = input.data.rowCount();
        text += rows == 1 ? tr("1 card from %1").arg(input.data.name)
                          : tr("%1 cards from %2").arg(rows).arg(input.data.name);
    } else {
        text += photos == 1 ? tr("1 photo") : tr("%1 photos").arg(photos);
        if (const int each = core::copiesPerImage(plan, copies()); each > 1)
            text += tr(", %1 copies each,").arg(each);
    }
    text += sheets == 1 ? tr(" on 1 sheet") : tr(" on %1 sheets").arg(sheets);
    if (backs.isOn())
        text += tr(", backs on the other side");

    if (const double lowest =
            core::lowestResolution(listResolutions(input, result.layout, true));
        lowest > 0.0) {
        text += tr(", %1 dpi or finer").arg(lowest, 0, 'f', 0);
        text += softImagesNote(input, result.layout);
    }
    text += marksSummary(input, result.layout);
    if (!result.fromRows && core::lastBackMissing(static_cast<int>(images.size()), backs.images))
        text += tr("\nThe last photo has no back: add its back after it.");
    text += fieldsSummary(input, result.layout);
    text += captionDatesNote(input, result.layout);
    text += unreadImagesNote(input);
    result.summary = text;
    return result;
}

void GridPanel::adoptInput(const LayoutInput &input)
{
    const core::LabelSheet *sheet = core::labelSheetOf(preset(input));
    const QSignalBlocker blocker(m_labelSheet);
    m_labelSheet->setCurrentIndex(sheet ? m_labelSheet->findData(sheet->key()) : -1);
}

void GridPanel::adopt(const LayoutResult &result)
{
    // Each row of a data file is one card: the copies have no say then.
    m_fillSheets->setEnabled(!result.fromRows);
    m_copies->setEnabled(!result.fromRows && !m_fillSheets->isChecked());
    const QString rows = tr("Each row of the data file is one card.");
    m_copies->setToolTip(result.fromRows ? rows
                                         : tr("How many cells each photo gets: more than one "
                                              "for business cards, labels or ID photos."));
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

QVariantMap GridPanel::settings() const
{
    return {
        {QStringLiteral("cells"), m_cells->currentData()},
        {QStringLiteral("columns"), m_columns->value()},
        {QStringLiteral("rows"), m_rows->value()},
        {QStringLiteral("cellWidth"), m_cellWidth->points()},
        {QStringLiteral("cellHeight"), m_cellHeight->points()},
        {QStringLiteral("gap"), m_columnGap->points()},
        {QStringLiteral("rowGap"), m_rowGap->points()},
        {QStringLiteral("firstLeft"), m_firstLeft->points()},
        {QStringLiteral("firstTop"), m_firstTop->points()},
        {QStringLiteral("sizing"), m_sizing->currentData()},
        {QStringLiteral("copies"), m_copies->value()},
        {QStringLiteral("fillSheets"), m_fillSheets->isChecked()},
        {QStringLiteral("autoRotate"), m_autoRotate->isChecked()},
        {QStringLiteral("mixedOrientation"), m_mixed->isChecked()},
        {QStringLiteral("backs"), m_backs->currentData()},
        {QStringLiteral("flip"), m_flip->currentData()},
        {QStringLiteral("backRight"), m_backRight->points()},
        {QStringLiteral("backDown"), m_backDown->points()},
    };
}

void GridPanel::setSettings(const QVariantMap &settings)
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
        m_columnGap->setPoints(settings.value(QStringLiteral("gap")).toDouble());
    // Versions before rowGap had one gap for both.
    m_rowGap->setPoints(
        settings.value(QStringLiteral("rowGap"), m_columnGap->points()).toDouble());
    if (settings.contains(QStringLiteral("firstLeft")))
        m_firstLeft->setPoints(settings.value(QStringLiteral("firstLeft")).toDouble());
    if (settings.contains(QStringLiteral("firstTop")))
        m_firstTop->setPoints(settings.value(QStringLiteral("firstTop")).toDouble());
    restoreComboData(m_sizing, settings.value(QStringLiteral("sizing")));
    if (settings.contains(QStringLiteral("copies")))
        m_copies->setValue(settings.value(QStringLiteral("copies")).toInt());
    if (settings.contains(QStringLiteral("fillSheets")))
        m_fillSheets->setChecked(settings.value(QStringLiteral("fillSheets")).toBool());
    if (settings.contains(QStringLiteral("autoRotate")))
        m_autoRotate->setChecked(settings.value(QStringLiteral("autoRotate")).toBool());
    if (settings.contains(QStringLiteral("mixedOrientation")))
        m_mixed->setChecked(settings.value(QStringLiteral("mixedOrientation")).toBool());
    restoreComboData(m_backs, settings.value(QStringLiteral("backs")));
    restoreComboData(m_flip, settings.value(QStringLiteral("flip")));
    if (settings.contains(QStringLiteral("backRight")))
        m_backRight->setPoints(settings.value(QStringLiteral("backRight")).toDouble());
    if (settings.contains(QStringLiteral("backDown")))
        m_backDown->setPoints(settings.value(QStringLiteral("backDown")).toDouble());
}

std::vector<SettingName> GridPanel::settingNames() const
{
    return {
        {QStringLiteral("cells"), labelText(tr("Cells:"))},
        {QStringLiteral("columns"), labelText(tr("Columns:"))},
        {QStringLiteral("rows"), labelText(tr("Rows:"))},
        {QStringLiteral("cellWidth"), labelText(tr("Width:"))},
        {QStringLiteral("cellHeight"), labelText(tr("Height:"))},
        {QStringLiteral("gap"), labelText(tr("Between columns:"))},
        {QStringLiteral("rowGap"), labelText(tr("Between rows:"))},
        {QStringLiteral("firstLeft"), labelText(tr("First cell:"))},
        {QStringLiteral("firstTop"), labelText(tr("First cell:"))},
        {QStringLiteral("sizing"), labelText(tr("Photo:"))},
        {QStringLiteral("copies"), labelText(tr("Copies:"))},
        {QStringLiteral("fillSheets"), labelText(tr("A sheet of each"))},
        {QStringLiteral("autoRotate"), labelText(tr("Turn photos to fit"))},
        {QStringLiteral("mixedOrientation"), labelText(tr("Mix portrait and landscape cells"))},
        {QStringLiteral("backs"), labelText(tr("Backs:"))},
        {QStringLiteral("flip"), labelText(tr("Turn over on:"))},
        {QStringLiteral("backRight"), labelText(tr("Move backs:"))},
        {QStringLiteral("backDown"), labelText(tr("Move backs:"))},
    };
}

} // namespace pk::app
