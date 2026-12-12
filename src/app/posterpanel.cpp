// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/posterpanel.h"

#include "app/lengthspinbox.h"
#include "core/units.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>

namespace bb::app {
namespace {

constexpr double kDefaultPosterWidthMm = 841.0; // A0
constexpr int kDefaultSheetsAcross = 3;
constexpr int kDefaultSheetsDown = 3;
constexpr int kMaxSheetsPerDirection = 50;
constexpr double kDefaultOverlapMm = 10.0;

// 0 shows as "any": that direction is not limited.
QSpinBox *createSheetCountBox(const QString &name, int value)
{
    auto *box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(0, kMaxSheetsPerDirection);
    box->setSpecialValueText(PosterPanel::tr("any"));
    box->setValue(value);
    box->setKeyboardTracking(false);
    return box;
}

} // namespace

PosterPanel::PosterPanel(QWidget *parent)
    : ModePanel(parent)
{
    m_sizeMode = new QComboBox;
    m_sizeMode->setObjectName(QStringLiteral("sizeMode"));
    m_sizeMode->addItem(tr("Poster width"), static_cast<int>(core::PosterSizing::Width));
    m_sizeMode->addItem(tr("Poster height"), static_cast<int>(core::PosterSizing::Height));
    m_sizeMode->addItem(tr("Fit to sheets"), static_cast<int>(core::PosterSizing::Sheets));
    m_sizeMode->setToolTip(tr("“Fit to sheets” makes the poster as large as fits on the "
                              "given number of sheets, without a half-empty last row."));

    m_posterWidth = new LengthSpinBox;
    m_posterWidth->setObjectName(QStringLiteral("posterWidth"));
    m_posterWidth->setPointRange(core::mmToPt(10.0), core::mmToPt(100000.0));
    m_posterWidth->setPoints(core::mmToPt(kDefaultPosterWidthMm));

    m_sheetsAcross = createSheetCountBox(QStringLiteral("sheetsAcross"), kDefaultSheetsAcross);
    m_sheetsDown = createSheetCountBox(QStringLiteral("sheetsDown"), kDefaultSheetsDown);

    m_overlap = new LengthSpinBox;
    m_overlap->setObjectName(QStringLiteral("overlap"));
    m_overlap->setPointRange(0.0, core::mmToPt(200.0));
    m_overlap->setPoints(core::mmToPt(kDefaultOverlapMm));
    m_overlap->setToolTip(tr("How far neighbouring sheets overlap, for gluing."));

    m_assemblySheet = new QCheckBox(tr("Assembly sheet"));
    m_assemblySheet->setObjectName(QStringLiteral("assemblySheet"));
    m_assemblySheet->setToolTip(tr("Adds a last sheet with the whole poster small and the name "
                                   "of every sheet on it, to show how they go together."));

    m_form = new QFormLayout(this);
    m_form->addRow(tr("Size:"), m_sizeMode);
    m_form->addRow(tr("Poster width:"), m_posterWidth);
    m_form->addRow(tr("Sheets across:"), m_sheetsAcross);
    m_form->addRow(tr("Sheets down:"), m_sheetsDown);
    m_form->addRow(tr("Overlap:"), m_overlap);
    m_form->addRow(QString(), m_assemblySheet);
    updateSizeControls();

    connect(m_sizeMode, &QComboBox::currentIndexChanged, this, [this] {
        // The poster keeps the size it had: the box shows that size's side.
        if (m_lastSize.isValid() && sizing() != core::PosterSizing::Sheets) {
            const QSignalBlocker blocker(m_posterWidth);
            m_posterWidth->setPoints(sizing() == core::PosterSizing::Width ? m_lastSize.width()
                                                                           : m_lastSize.height());
        }
        updateSizeControls();
        emit changed();
    });
    for (LengthSpinBox *box : {m_posterWidth, m_overlap})
        connect(box, &LengthSpinBox::pointsChanged, this, &ModePanel::changed);
    for (QSpinBox *box : {m_sheetsAcross, m_sheetsDown})
        connect(box, &QSpinBox::valueChanged, this, &ModePanel::changed);
    connect(m_assemblySheet, &QCheckBox::toggled, this, &ModePanel::changed);
}

QString PosterPanel::key() const
{
    return QStringLiteral("poster");
}

QString PosterPanel::title() const
{
    return tr("Poster");
}

QString PosterPanel::autoOrientationText() const
{
    return sizing() == core::PosterSizing::Sheets ? tr("Automatic (largest poster)")
                                                  : tr("Automatic (fewest sheets)");
}

core::PosterSizing PosterPanel::sizing() const
{
    return static_cast<core::PosterSizing>(m_sizeMode->currentData().toInt());
}

void PosterPanel::updateSizeControls()
{
    const bool fit = sizing() == core::PosterSizing::Sheets;
    if (auto *label = qobject_cast<QLabel *>(m_form->labelForField(m_posterWidth))) {
        label->setText(sizing() == core::PosterSizing::Height ? tr("Poster height:")
                                                              : tr("Poster width:"));
    }
    m_form->setRowVisible(m_posterWidth, !fit);
    m_form->setRowVisible(m_sheetsAcross, fit);
    m_form->setRowVisible(m_sheetsDown, fit);
}

void PosterPanel::writePreset(core::LayoutPreset &preset) const
{
    preset.mode = core::LayoutMode::Poster;
    core::PosterSettings &poster = preset.poster;
    poster.sizing = sizing();
    poster.length = m_posterWidth->points();
    poster.columns = m_sheetsAcross->value();
    poster.rows = m_sheetsDown->value();
    poster.overlap = m_overlap->points();
    poster.assemblySheet = m_assemblySheet->isChecked();
}

void PosterPanel::readPreset(const core::LayoutPreset &preset)
{
    const core::PosterSettings &poster = preset.poster;
    m_lastSize = QSizeF();
    m_posterWidth->setPoints(poster.length);
    m_sheetsAcross->setValue(poster.columns);
    m_sheetsDown->setValue(poster.rows);
    m_overlap->setPoints(poster.overlap);
    m_assemblySheet->setChecked(poster.assemblySheet);
    restoreComboData(m_sizeMode, static_cast<int>(poster.sizing));
}

core::PosterPlan PosterPanel::plan(const LayoutInput &input) const
{
    return core::planPoster(preset(input), input.aspectRatio());
}

LayoutResult PosterPanel::compute(const LayoutInput &input) const
{
    const core::PosterPlan plan = this->plan(input);
    LayoutResult result;
    result.layout =
        core::posterLayout(plan, input.marks, input.adjust, m_assemblySheet->isChecked());
    if (!plan.isValid()) {
        result.summary = plan.error;
        return result;
    }
    result.printSize = plan.posterSize;

    const double dpi = currentImageDpi(input, result.layout);
    QString text = tr("Poster %1\n%2 × %3 = %4 sheets, %5\n")
                       .arg(formatSize(plan.posterSize, input.unit))
                       .arg(plan.columns)
                       .arg(plan.rows)
                       .arg(plan.sheetCount())
                       .arg(plan.orientation == core::Orientation::Portrait ? tr("portrait")
                                                                            : tr("landscape"));
    text += imageSummary(input, dpi);
    if (m_assemblySheet->isChecked())
        text += tr("\nAn assembly sheet comes last.");

    const QString fitHint = sizing() != core::PosterSizing::Sheets
                                ? tr(" “Fit to sheets” avoids that.")
                                : QString();
    if (plan.lastColumnUsage() < core::kThinStripUsage) {
        const auto &tile = plan.tiles[static_cast<size_t>(plan.columns - 1)];
        text += tr("\nThe last column is only %1 wide.%2")
                    .arg(formatLength(tile.source.width(), input.unit), fitHint);
    }
    if (plan.lastRowUsage() < core::kThinStripUsage) {
        text += tr("\nThe last row is only %1 tall.%2")
                    .arg(formatLength(plan.tiles.back().source.height(), input.unit), fitHint);
    }
    text += marksSummary(input, result.layout);
    result.summary = text;
    return result;
}

void PosterPanel::adopt(const LayoutResult &result)
{
    if (!result.layout.isValid() || !result.printSize.isValid())
        return;
    m_lastSize = result.printSize;
    // Keep the width box in step, so switching back to "Poster width" keeps the size.
    if (sizing() == core::PosterSizing::Sheets) {
        const QSignalBlocker blocker(m_posterWidth);
        m_posterWidth->setPoints(result.printSize.width());
    }
}

MarkSupport PosterPanel::markSupport() const
{
    // The guides line the sheets up, and the overlap is cut by eye.
    MarkSupport support;
    support.registrationMarks = false;
    support.cutLines = false;
    return support;
}

QVariantMap PosterPanel::settings() const
{
    return {
        {QStringLiteral("sizing"), static_cast<int>(sizing())},
        {QStringLiteral("width"), m_posterWidth->points()},
        {QStringLiteral("sheetsAcross"), m_sheetsAcross->value()},
        {QStringLiteral("sheetsDown"), m_sheetsDown->value()},
        {QStringLiteral("overlap"), m_overlap->points()},
        {QStringLiteral("assemblySheet"), m_assemblySheet->isChecked()},
    };
}

void PosterPanel::setSettings(const QVariantMap &settings)
{
    if (settings.contains(QStringLiteral("fitToSheets"))) { // before presets
        const bool fit = settings.value(QStringLiteral("fitToSheets")).toBool();
        restoreComboData(m_sizeMode, static_cast<int>(fit ? core::PosterSizing::Sheets
                                                           : core::PosterSizing::Width));
    }
    restoreComboData(m_sizeMode, settings.value(QStringLiteral("sizing")));
    if (settings.contains(QStringLiteral("width")))
        m_posterWidth->setPoints(settings.value(QStringLiteral("width")).toDouble());
    if (settings.contains(QStringLiteral("sheetsAcross")))
        m_sheetsAcross->setValue(settings.value(QStringLiteral("sheetsAcross")).toInt());
    if (settings.contains(QStringLiteral("sheetsDown")))
        m_sheetsDown->setValue(settings.value(QStringLiteral("sheetsDown")).toInt());
    if (settings.contains(QStringLiteral("overlap")))
        m_overlap->setPoints(settings.value(QStringLiteral("overlap")).toDouble());
    if (settings.contains(QStringLiteral("assemblySheet")))
        m_assemblySheet->setChecked(settings.value(QStringLiteral("assemblySheet")).toBool());
}

std::vector<SettingName> PosterPanel::settingNames() const
{
    return {
        {QStringLiteral("sizing"), labelText(tr("Size:"))},
        {QStringLiteral("sheetsAcross"), labelText(tr("Sheets across:"))},
        {QStringLiteral("sheetsDown"), labelText(tr("Sheets down:"))},
        {QStringLiteral("overlap"), labelText(tr("Overlap:"))},
        {QStringLiteral("assemblySheet"), labelText(tr("Assembly sheet"))},
        // Last: fitted to sheets, the width follows the other settings.
        {QStringLiteral("width"), labelText(sizing() == core::PosterSizing::Height
                                                ? tr("Poster height:")
                                                : tr("Poster width:"))},
    };
}

} // namespace bb::app
