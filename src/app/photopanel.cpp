// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/photopanel.h"

#include "app/lengthspinbox.h"
#include "core/paper.h"
#include "core/units.h"

#include <QComboBox>
#include <QFormLayout>

namespace pk::app {
namespace {

const QString kFit = QStringLiteral("fit");
const QString kFill = QStringLiteral("fill");
const QString kCustom = QStringLiteral("custom");

// Common print sizes: key for parsePaperSize() and label.
struct PrintSize
{
    const char *key;
    const char *label;
};

constexpr PrintSize kPrintSizes[] = {
    {"10x15cm", "10 × 15 cm"}, {"13x18cm", "13 × 18 cm"}, {"15x20cm", "15 × 20 cm"},
    {"20x30cm", "20 × 30 cm"}, {"4x6in", "4 × 6 in"},     {"5x7in", "5 × 7 in"},
    {"8x10in", "8 × 10 in"},
};

constexpr double kDefaultWidthMm = 100.0;
constexpr double kDefaultHeightMm = 150.0;

} // namespace

PhotoPanel::PhotoPanel(QWidget *parent)
    : ModePanel(parent)
{
    m_size = new QComboBox;
    m_size->setObjectName(QStringLiteral("photoSize"));
    m_size->addItem(tr("As large as fits"), kFit);
    m_size->addItem(tr("Fill the sheet"), kFill);
    for (const PrintSize &size : kPrintSizes)
        m_size->addItem(QString::fromUtf8(size.label), QString::fromLatin1(size.key));
    m_size->addItem(tr("Custom size"), kCustom);
    m_size->setToolTip(tr("A print size turns to match the photo; the photo is cut to the "
                          "shape of the print."));

    m_width = createLengthBox(QStringLiteral("photoWidth"), core::kMinPhotoSide,
                              core::kMaxPhotoSide, core::mmToPt(kDefaultWidthMm));
    m_height = createLengthBox(QStringLiteral("photoHeight"), core::kMinPhotoSide,
                               core::kMaxPhotoSide, core::mmToPt(kDefaultHeightMm));

    m_position = new QComboBox;
    m_position->setObjectName(QStringLiteral("photoPosition"));
    // Every position a preset file or the command line can give, the centre first.
    for (const QString &key : core::alignmentKeys()) {
        const Qt::Alignment alignment = *core::alignmentFromKey(key);
        m_position->addItem(alignmentName(alignment), static_cast<int>(alignment));
    }
    m_position->setToolTip(tr("A corner keeps the rest of the sheet in one piece."));

    m_form = new QFormLayout(this);
    m_form->addRow(tr("Print size:"), m_size);
    m_form->addRow(tr("Width:"), m_width);
    m_form->addRow(tr("Height:"), m_height);
    m_form->addRow(tr("Position:"), m_position);
    updateSizeControls();

    connect(m_size, &QComboBox::currentIndexChanged, this, [this] {
        updateSizeControls();
        emit changed();
    });
    connect(m_position, &QComboBox::currentIndexChanged, this, &ModePanel::changed);
    for (LengthSpinBox *box : {m_width, m_height})
        connect(box, &LengthSpinBox::pointsChanged, this, &ModePanel::changed);
}

core::LayoutMode PhotoPanel::mode() const
{
    return core::LayoutMode::Photo;
}

QString PhotoPanel::title() const
{
    return tr("Photo");
}

QString PhotoPanel::autoOrientationText() const
{
    return tr("Automatic (largest print)");
}

void PhotoPanel::updateSizeControls()
{
    const bool custom = m_size->currentData().toString() == kCustom;
    m_form->setRowVisible(m_width, custom);
    m_form->setRowVisible(m_height, custom);
    // Filling the sheet leaves nowhere to move the photo.
    m_position->setEnabled(m_size->currentData().toString() != kFill);
}

void PhotoPanel::writePreset(core::LayoutPreset &preset) const
{
    preset.mode = mode();
    core::PhotoSettings &spec = preset.photo;
    spec.alignment = Qt::Alignment(m_position->currentData().toInt());
    spec.exactSize = QSizeF(m_width->points(), m_height->points());
    const QString size = m_size->currentData().toString();
    if (size == kFit) {
        spec.sizing = core::PhotoSizing::FitPage;
    } else if (size == kFill) {
        spec.sizing = core::PhotoSizing::FillPage;
    } else {
        spec.sizing = core::PhotoSizing::Exact;
        if (size != kCustom)
            spec.exactSize = core::parsePaperSize(size).value_or(QSizeF());
    }
}

void PhotoPanel::readPreset(const core::LayoutPreset &preset)
{
    const core::PhotoSettings &photo = preset.photo;
    restoreComboData(m_position, static_cast<int>(photo.alignment));
    m_width->setPoints(photo.exactSize.width());
    m_height->setPoints(photo.exactSize.height());
    QString size = kCustom;
    if (photo.sizing == core::PhotoSizing::FitPage) {
        size = kFit;
    } else if (photo.sizing == core::PhotoSizing::FillPage) {
        size = kFill;
    } else if (const QString key = sizeKey(kPrintSizes, photo.exactSize, true); !key.isEmpty()) {
        size = key; // a print size turns to match the photo anyway
    }
    restoreComboData(m_size, size);
}

core::PhotoPlan PhotoPanel::plan(const LayoutInput &input) const
{
    return core::planPhoto(preset(input), input.aspectRatio());
}

LayoutResult PhotoPanel::compute(const LayoutInput &input) const
{
    const core::PhotoPlan plan = this->plan(input);
    LayoutResult result;
    result.layout = layout(input);
    result.fromRows = core::laysOutRows(mode(), input.data);
    if (!plan.isValid()) {
        result.summary = plan.error;
        return result;
    }
    if (!result.layout.isValid()) {
        result.summary = result.layout.error + fieldsSummary(input, result.layout);
        return result;
    }
    result.printSize = plan.frame.size();

    const double dpi = currentImageDpi(input, result.layout);
    QString text = tr("Photo %1 on a %2 sheet\n")
                       .arg(formatSize(plan.frame.size(), input.unit),
                            plan.orientation == core::Orientation::Portrait ? tr("portrait")
                                                                            : tr("landscape"));
    text += imageSummary(input, dpi);
    if (result.fromRows) {
        const int sheets = result.layout.sheetCount();
        text += sheets == 1 ? tr("\n1 sheet from %1").arg(input.data.name)
                            : tr("\n%1 sheets from %2").arg(sheets).arg(input.data.name);
    }
    if (plan.cutShare() > core::kNoticeableCut) {
        text += tr("\n%1 % of the image is cut off to fill the print.")
                    .arg(100.0 * plan.cutShare(), 0, 'f', 0);
    }
    text += marksSummary(input, result.layout);
    text += captionDatesNote(input, result.layout);
    text += fieldsSummary(input, result.layout);
    result.summary = text;
    return result;
}

double PhotoPanel::frameAspect(const LayoutInput &input) const
{
    if (m_size->currentData().toString() == kFit)
        return 0.0;
    const core::PhotoPlan plan = this->plan(input);
    return plan.isValid() ? plan.frame.width() / plan.frame.height() : 0.0;
}

QVariantMap PhotoPanel::settings() const
{
    return {
        {QStringLiteral("size"), m_size->currentData()},
        {QStringLiteral("width"), m_width->points()},
        {QStringLiteral("height"), m_height->points()},
        {QStringLiteral("position"), m_position->currentData()},
    };
}

void PhotoPanel::setSettings(const QVariantMap &settings)
{
    restoreComboData(m_size, settings.value(QStringLiteral("size")));
    if (settings.contains(QStringLiteral("width")))
        m_width->setPoints(settings.value(QStringLiteral("width")).toDouble());
    if (settings.contains(QStringLiteral("height")))
        m_height->setPoints(settings.value(QStringLiteral("height")).toDouble());
    restoreComboData(m_position, settings.value(QStringLiteral("position")));
}

std::vector<SettingName> PhotoPanel::settingNames() const
{
    return {
        {QStringLiteral("size"), labelText(tr("Print size:"))},
        {QStringLiteral("width"), labelText(tr("Width:"))},
        {QStringLiteral("height"), labelText(tr("Height:"))},
        {QStringLiteral("position"), labelText(tr("Position:"))},
    };
}

} // namespace pk::app
