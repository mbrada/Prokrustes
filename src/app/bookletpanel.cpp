// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/bookletpanel.h"

#include "app/lengthspinbox.h"
#include "core/resolution.h"
#include "core/units.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

namespace pk::app {

BookletPanel::BookletPanel(QWidget *parent)
    : ModePanel(parent)
{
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
    m_sheets->setToolTip(tr("Sheets folded together into each signature, four pages each; the "
                            "last signature has only the sheets its pages need."));

    m_thickness = new QDoubleSpinBox;
    m_thickness->setObjectName(QStringLiteral("bookletThickness"));
    m_thickness->setRange(0.0, core::ptToMm(core::kMaxPaperThickness));
    m_thickness->setDecimals(2);
    m_thickness->setSingleStep(0.01);
    m_thickness->setSuffix(QStringLiteral(" mm"));
    m_thickness->setSpecialValueText(tr("None"));
    m_thickness->setToolTip(tr("For creep: folded sheets stick out past the ones around them, "
                               "so the pages of each sheet move toward the fold by this much "
                               "for every sheet outside it, and every page keeps its outer "
                               "margin once the edge is trimmed. Office paper of 80 g/m² is "
                               "about 0.1 mm."));

    m_form = new QFormLayout(this);
    m_form->addRow(tr("Binding:"), m_binding);
    m_form->addRow(tr("Sheets per signature:"), m_sheets);
    m_form->addRow(tr("Paper thickness:"), m_thickness);
    updateControls();

    connect(m_binding, &QComboBox::currentIndexChanged, this, [this] {
        updateControls();
        emit changed();
    });
    connect(m_sheets, &QSpinBox::valueChanged, this, &ModePanel::changed);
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
}

void BookletPanel::readPreset(const core::LayoutPreset &preset)
{
    const core::BookletSettings &booklet = preset.booklet;
    restoreComboData(m_binding, core::bindingKey(booklet.binding));
    m_sheets->setValue(booklet.sheetsPerSignature);
    m_thickness->setValue(core::ptToMm(booklet.paperThickness));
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
    QString text = tr("Pages %1, two on each side of a %2 sheet")
                       .arg(formatSize(plan.pageSize, input.unit), orientation);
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
    text += plan.flip() == core::DuplexFlip::ShortEdge
                ? tr(", both sides turned on the short edge")
                : tr(", both sides turned on the long edge");
    if (const int blanks = plan.blankPages(); blanks == 1)
        text += tr("; 1 blank page before the last");
    else if (blanks > 1)
        text += tr("; %1 blank pages before the last").arg(blanks);

    if (lowest > 0.0)
        text += softImagesNote(input, result.layout);
    if (const double creep = plan.largestCreep(); creep > 0.0) {
        text += tr("\nFor creep, the pages of the innermost sheets move %1 mm toward the fold.")
                    .arg(core::ptToMm(creep), 0, 'f', 2);
    }
    const std::vector<int> shapes = core::pagesOfAnotherShape(plan, gridImages(input));
    if (shapes.size() == 1) {
        text += tr("\n1 page has another shape than the first and prints smaller, with paper "
                   "beside it.");
    } else if (!shapes.empty()) {
        text += tr("\n%1 pages have another shape than the first and print smaller, with "
                   "paper beside them.")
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
        {QStringLiteral("binding"), m_binding->currentData()},
        {QStringLiteral("sheetsPerSignature"), m_sheets->value()},
        {QStringLiteral("paperThickness"), core::mmToPt(m_thickness->value())},
    };
}

void BookletPanel::setSettings(const QVariantMap &settings)
{
    restoreComboData(m_binding, settings.value(QStringLiteral("binding")));
    if (settings.contains(QStringLiteral("sheetsPerSignature")))
        m_sheets->setValue(settings.value(QStringLiteral("sheetsPerSignature")).toInt());
    if (settings.contains(QStringLiteral("paperThickness")))
        m_thickness->setValue(
            core::ptToMm(settings.value(QStringLiteral("paperThickness")).toDouble()));
}

std::vector<SettingName> BookletPanel::settingNames() const
{
    return {
        {QStringLiteral("binding"), labelText(tr("Binding:"))},
        {QStringLiteral("sheetsPerSignature"), labelText(tr("Sheets per signature:"))},
        {QStringLiteral("paperThickness"), labelText(tr("Paper thickness:"))},
    };
}

} // namespace pk::app
