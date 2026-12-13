// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/bookletpanel.h"

#include "app/lengthspinbox.h"
#include "core/paper.h"
#include "core/resolution.h"
#include "core/units.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

namespace pk::app {
namespace {

const QString kAutoSize = QStringLiteral("auto");
const QString kCustom = QStringLiteral("custom");

// Common booklet pages: key for parsePaperSize() and label.
struct PageSize
{
    const char *key;
    const char *label;
};

constexpr PageSize kPageSizes[] = {
    {"A5", "A5 (148 × 210 mm)"},
    {"A6", "A6 (105 × 148 mm)"},
    {"74x105mm", "A7 (74 × 105 mm)"},
    {"5.5x8.5in", "5.5 × 8.5 in"},
};

constexpr double kDefaultPageWidthMm = 100.0;
constexpr double kDefaultPageHeightMm = 140.0;

} // namespace

BookletPanel::BookletPanel(QWidget *parent)
    : ModePanel(parent)
{
    m_folds = new QComboBox;
    m_folds->setObjectName(QStringLiteral("bookletFolds"));
    m_folds->addItem(tr("Once, 2 pages to each side"), 1);
    m_folds->addItem(tr("Twice, 4 pages to each side (quarto)"), 2);
    m_folds->addItem(tr("Three times, 8 pages to each side (octavo)"), 3);
    m_folds->setToolTip(tr("Each fold halves the sheet across the one before; the last is the "
                           "spine. A sheet folded twice or three times has its top row of pages "
                           "upside down, heads to heads, and is cut open at the head, and at the "
                           "fore-edge, when the booklet is trimmed."));

    m_binding = new QComboBox;
    m_binding->setObjectName(QStringLiteral("bookletBinding"));
    m_binding->addItem(tr("Saddle stitch"), core::bindingKey(core::Binding::SaddleStitch));
    m_binding->addItem(tr("Signatures"), core::bindingKey(core::Binding::Signatures));
    m_binding->setToolTip(tr("Saddle stitch nests every sheet in the next and staples them "
                             "through the fold. Signatures are sections of a few sheets, each "
                             "folded on its own and stacked in order, for sewing or glueing "
                             "into a thicker book."));

    m_sheets = new QSpinBox;
    m_sheets->setObjectName(QStringLiteral("bookletSheets"));
    m_sheets->setRange(1, core::kMaxSheetsPerSignature);
    m_sheets->setValue(core::kDefaultSheetsPerSignature);
    m_sheets->setToolTip(tr("Sheets folded and nested into each signature, each of four, eight "
                            "or sixteen pages by its folds; the last signature has only the "
                            "sheets its pages need."));

    m_edge = new QComboBox;
    m_edge->setObjectName(QStringLiteral("bookletEdge"));
    m_edge->addItem(tr("Left, read left to right"), core::bindingEdgeKey(core::BindingEdge::Left));
    m_edge->addItem(tr("Right, read right to left"),
                    core::bindingEdgeKey(core::BindingEdge::Right));
    m_edge->setToolTip(tr("Books in Hebrew or Arabic, and manga, are bound at the right: their "
                          "pages run the other way, the front cover on the left of the spine."));

    m_pageSize = new QComboBox;
    m_pageSize->setObjectName(QStringLiteral("bookletPageSize"));
    m_pageSize->addItem(tr("As large as fits"), kAutoSize);
    for (const PageSize &size : kPageSizes)
        m_pageSize->addItem(QString::fromUtf8(size.label), QString::fromLatin1(size.key));
    m_pageSize->addItem(tr("Custom size"), kCustom);
    m_pageSize->setToolTip(tr("The trimmed page, turned to match the pages. It lies against the "
                              "spine of the folded sheet, which is trimmed to it at the head, "
                              "the foot and the fore-edge; each page is fitted into it whole."));
    m_pageWidth = createLengthBox(QStringLiteral("bookletPageWidth"), core::kMinBookletPageSide,
                                  core::kMaxBookletPageSide, core::mmToPt(kDefaultPageWidthMm));
    m_pageHeight = createLengthBox(QStringLiteral("bookletPageHeight"), core::kMinBookletPageSide,
                                   core::kMaxBookletPageSide, core::mmToPt(kDefaultPageHeightMm));

    m_thickness = new QDoubleSpinBox;
    m_thickness->setObjectName(QStringLiteral("bookletThickness"));
    m_thickness->setRange(0.0, core::ptToMm(core::kMaxPaperThickness));
    m_thickness->setDecimals(2);
    m_thickness->setSingleStep(0.01);
    m_thickness->setSuffix(QStringLiteral(" mm"));
    m_thickness->setSpecialValueText(tr("None"));
    m_thickness->setToolTip(tr("For creep: folded sheets stick out past the ones around them, "
                               "so the pages of each sheet move toward the spine by this much "
                               "for every fold of paper wrapped round them, and every page "
                               "keeps its outer margin once the edge is trimmed. Office paper "
                               "of 80 g/m² is about 0.1 mm."));

    m_form = new QFormLayout(this);
    m_form->addRow(tr("Folds:"), m_folds);
    m_form->addRow(tr("Binding:"), m_binding);
    m_form->addRow(tr("Sheets per signature:"), m_sheets);
    m_form->addRow(tr("Bound at:"), m_edge);
    m_form->addRow(tr("Page size:"), m_pageSize);
    m_form->addRow(tr("Width:"), m_pageWidth);
    m_form->addRow(tr("Height:"), m_pageHeight);
    m_form->addRow(tr("Paper thickness:"), m_thickness);
    updateControls();

    for (QComboBox *box : {m_binding, m_pageSize}) {
        connect(box, &QComboBox::currentIndexChanged, this, [this] {
            updateControls();
            emit changed();
        });
    }
    for (QComboBox *box : {m_folds, m_edge})
        connect(box, &QComboBox::currentIndexChanged, this, &ModePanel::changed);
    connect(m_sheets, &QSpinBox::valueChanged, this, &ModePanel::changed);
    for (LengthSpinBox *box : {m_pageWidth, m_pageHeight})
        connect(box, &LengthSpinBox::pointsChanged, this, &ModePanel::changed);
    connect(m_thickness, &QDoubleSpinBox::valueChanged, this, &ModePanel::changed);
}

core::LayoutMode BookletPanel::mode() const
{
    return core::LayoutMode::Booklet;
}

QString BookletPanel::title() const
{
    return tr("Booklet");
}

QString BookletPanel::autoOrientationText() const
{
    return tr("Automatic (largest pages)");
}

void BookletPanel::updateControls()
{
    m_form->setRowVisible(m_sheets, binding() == core::Binding::Signatures);
    const bool custom = m_pageSize->currentData().toString() == kCustom;
    m_form->setRowVisible(m_pageWidth, custom);
    m_form->setRowVisible(m_pageHeight, custom);
}

core::Binding BookletPanel::binding() const
{
    return core::bindingFromKey(m_binding->currentData().toString())
        .value_or(core::Binding::SaddleStitch);
}

void BookletPanel::writePreset(core::LayoutPreset &preset) const
{
    preset.mode = mode();
    core::BookletSettings &booklet = preset.booklet;
    booklet.binding = binding();
    booklet.sheetsPerSignature = m_sheets->value();
    booklet.paperThickness = core::mmToPt(m_thickness->value());
    booklet.folds = m_folds->currentData().toInt();
    booklet.edge = core::bindingEdgeFromKey(m_edge->currentData().toString())
                       .value_or(core::BindingEdge::Left);
    const QString size = m_pageSize->currentData().toString();
    if (size == kAutoSize)
        booklet.pageSize = QSizeF();
    else if (size == kCustom)
        booklet.pageSize = QSizeF(m_pageWidth->points(), m_pageHeight->points());
    else
        booklet.pageSize = core::parsePaperSize(size).value_or(QSizeF());
}

void BookletPanel::readPreset(const core::LayoutPreset &preset)
{
    const core::BookletSettings &booklet = preset.booklet;
    restoreComboData(m_binding, core::bindingKey(booklet.binding));
    m_sheets->setValue(booklet.sheetsPerSignature);
    m_thickness->setValue(core::ptToMm(booklet.paperThickness));
    restoreComboData(m_folds, booklet.folds);
    restoreComboData(m_edge, core::bindingEdgeKey(booklet.edge));
    QString size = kAutoSize;
    if (!booklet.pageSize.isEmpty()) {
        m_pageWidth->setPoints(booklet.pageSize.width());
        m_pageHeight->setPoints(booklet.pageSize.height());
        // A page size turns to match the pages anyway.
        const QString key = sizeKey(kPageSizes, booklet.pageSize, true);
        size = key.isEmpty() ? kCustom : key;
    }
    restoreComboData(m_pageSize, size);
}

core::BookletPlan BookletPanel::plan(const LayoutInput &input) const
{
    return core::planBooklet(preset(input), static_cast<int>(input.images.size()),
                             typicalAspectRatio(input));
}

LayoutResult BookletPanel::compute(const LayoutInput &input) const
{
    const core::BookletPlan plan = this->plan(input);
    LayoutResult result;
    result.layout = layout(input);
    if (!plan.isValid()) {
        result.summary = plan.error;
        return result;
    }
    if (!result.layout.isValid()) {
        result.summary = result.layout.error;
        return result;
    }
    result.printSize = plan.pageSize;

    const QString orientation = plan.orientation == core::Orientation::Portrait
                                    ? tr("portrait")
                                    : tr("landscape");
    QString text;
    switch (plan.folds) {
    case 2:
        text = tr("Pages %1, four on each side of a %2 sheet folded twice");
        break;
    case 3:
        text = tr("Pages %1, eight on each side of a %2 sheet folded three times");
        break;
    default:
        text = tr("Pages %1, two on each side of a %2 sheet");
        break;
    }
    text = text.arg(formatSize(plan.pageSize, input.unit), orientation);
    const double lowest = core::lowestResolution(listResolutions(input, result.layout, true));
    if (lowest > 0.0)
        text += tr(", %1 dpi or finer").arg(lowest, 0, 'f', 0);

    text += u'\n' + tr("%1 pages").arg(plan.pageCount());
    const int sheets = plan.sheetCount();
    text += sheets == 1 ? tr(" on 1 sheet") : tr(" on %1 sheets").arg(sheets);
    if (plan.binding == core::Binding::Signatures) {
        const int signatures = plan.signatureCount();
        text += signatures == 1 ? tr(", 1 signature") : tr(", %1 signatures").arg(signatures);
    }
    if (plan.edge == core::BindingEdge::Right)
        text += tr(", bound at the right");
    text += plan.flip() == core::DuplexFlip::ShortEdge
                ? tr(", both sides turned on the short edge")
                : tr(", both sides turned on the long edge");
    if (const int blanks = plan.blankPages(); blanks == 1)
        text += tr("; 1 blank page before the last");
    else if (blanks > 1)
        text += tr("; %1 blank pages before the last").arg(blanks);

    if (lowest > 0.0)
        text += softImagesNote(input, result.layout);
    if (const QString folding = core::foldingNote(plan.folds); !folding.isEmpty())
        text += u'\n' + folding;
    if (const double creep = plan.largestCreep(); creep > 0.0) {
        text += plan.folds == 1
                    ? tr("\nFor creep, the pages of the innermost sheets move %1 mm toward the "
                         "fold.")
                          .arg(core::ptToMm(creep), 0, 'f', 2)
                    : tr("\nFor creep, the pages of the innermost leaves move %1 mm toward the "
                         "spine.")
                          .arg(core::ptToMm(creep), 0, 'f', 2);
    }
    const std::vector<int> shapes = core::pagesOfAnotherShape(plan, gridImages(input));
    if (shapes.size() == 1) {
        text += plan.ownPageSize
                    ? tr("\n1 page has another shape than the page size and prints smaller, "
                         "with paper beside it.")
                    : tr("\n1 page has another shape than the first and prints smaller, with "
                         "paper beside it.");
    } else if (!shapes.empty()) {
        text += (plan.ownPageSize
                     ? tr("\n%1 pages have another shape than the page size and print smaller, "
                          "with paper beside them.")
                     : tr("\n%1 pages have another shape than the first and print smaller, "
                          "with paper beside them."))
                    .arg(shapes.size());
    }
    text += marksSummary(input, result.layout);
    text += unreadImagesNote(input);
    result.summary = text;
    return result;
}

QVariantMap BookletPanel::settings() const
{
    return {
        {QStringLiteral("folds"), m_folds->currentData()},
        {QStringLiteral("binding"), m_binding->currentData()},
        {QStringLiteral("sheetsPerSignature"), m_sheets->value()},
        {QStringLiteral("bindingEdge"), m_edge->currentData()},
        {QStringLiteral("pageSize"), m_pageSize->currentData()},
        {QStringLiteral("pageWidth"), m_pageWidth->points()},
        {QStringLiteral("pageHeight"), m_pageHeight->points()},
        {QStringLiteral("paperThickness"), core::mmToPt(m_thickness->value())},
    };
}

void BookletPanel::setSettings(const QVariantMap &settings)
{
    restoreComboData(m_folds, settings.value(QStringLiteral("folds")));
    restoreComboData(m_binding, settings.value(QStringLiteral("binding")));
    if (settings.contains(QStringLiteral("sheetsPerSignature")))
        m_sheets->setValue(settings.value(QStringLiteral("sheetsPerSignature")).toInt());
    restoreComboData(m_edge, settings.value(QStringLiteral("bindingEdge")));
    if (settings.contains(QStringLiteral("pageWidth")))
        m_pageWidth->setPoints(settings.value(QStringLiteral("pageWidth")).toDouble());
    if (settings.contains(QStringLiteral("pageHeight")))
        m_pageHeight->setPoints(settings.value(QStringLiteral("pageHeight")).toDouble());
    restoreComboData(m_pageSize, settings.value(QStringLiteral("pageSize")));
    if (settings.contains(QStringLiteral("paperThickness")))
        m_thickness->setValue(
            core::ptToMm(settings.value(QStringLiteral("paperThickness")).toDouble()));
}

std::vector<SettingName> BookletPanel::settingNames() const
{
    return {
        {QStringLiteral("folds"), labelText(tr("Folds:"))},
        {QStringLiteral("binding"), labelText(tr("Binding:"))},
        {QStringLiteral("sheetsPerSignature"), labelText(tr("Sheets per signature:"))},
        {QStringLiteral("bindingEdge"), labelText(tr("Bound at:"))},
        {QStringLiteral("pageSize"), labelText(tr("Page size:"))},
        {QStringLiteral("pageWidth"), labelText(tr("Width:"))},
        {QStringLiteral("pageHeight"), labelText(tr("Height:"))},
        {QStringLiteral("paperThickness"), labelText(tr("Paper thickness:"))},
    };
}

} // namespace pk::app
