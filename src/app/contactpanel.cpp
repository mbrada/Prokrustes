// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/contactpanel.h"

#include "app/lengthspinbox.h"
#include "core/units.h"

#include <QCheckBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>

namespace pk::app {
namespace {

constexpr int kMaxCells = 30;
constexpr double kDefaultGapMm = 5.0;

QSpinBox *createCountBox(const QString &name, int value)
{
    auto *box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(1, kMaxCells);
    box->setValue(value);
    return box;
}

} // namespace

ContactPanel::ContactPanel(QWidget *parent)
    : ModePanel(parent)
{
    m_columns = createCountBox(QStringLiteral("contactColumns"), 4);
    m_rows = createCountBox(QStringLiteral("contactRows"), 5);
    m_gap = new LengthSpinBox;
    m_gap->setObjectName(QStringLiteral("contactGap"));
    m_gap->setPointRange(0.0, core::mmToPt(50.0));
    m_gap->setPoints(core::mmToPt(kDefaultGapMm));
    m_captions = new QCheckBox(tr("File names under the photos"));
    m_captions->setObjectName(QStringLiteral("contactCaptions"));
    m_captions->setChecked(true);
    m_title = new QLineEdit;
    m_title->setObjectName(QStringLiteral("contactTitle"));
    m_title->setPlaceholderText(tr("The folder's name"));
    m_title->setClearButtonEnabled(true);

    auto *form = new QFormLayout(this);
    form->addRow(tr("Columns:"), m_columns);
    form->addRow(tr("Rows:"), m_rows);
    form->addRow(tr("Gap:"), m_gap);
    form->addRow(tr("Title:"), m_title);
    form->addRow(m_captions);

    for (QSpinBox *box : {m_columns, m_rows})
        connect(box, &QSpinBox::valueChanged, this, &ModePanel::changed);
    connect(m_gap, &LengthSpinBox::pointsChanged, this, &ModePanel::changed);
    connect(m_captions, &QCheckBox::toggled, this, &ModePanel::changed);
    connect(m_title, &QLineEdit::textChanged, this, &ModePanel::changed);
}

QString ContactPanel::key() const
{
    return QStringLiteral("contact");
}

QString ContactPanel::title() const
{
    return tr("Contact Sheet");
}

QString ContactPanel::autoOrientationText() const
{
    return tr("Automatic (largest photos)");
}

bool ContactPanel::usesAllImages() const
{
    return true;
}

MarkSupport ContactPanel::markSupport() const
{
    // An overview is not cut.
    return {false, false, false, false};
}

void ContactPanel::writePreset(core::LayoutPreset &preset) const
{
    preset.mode = core::LayoutMode::Contact;
    core::ContactSettings &contact = preset.contact;
    contact.cells.cells = core::GridCells::Count;
    contact.cells.columns = m_columns->value();
    contact.cells.rows = m_rows->value();
    contact.cells.columnGap = m_gap->points();
    contact.cells.rowGap = m_gap->points();
    contact.captions = m_captions->isChecked();
    contact.title = m_title->text().trimmed();
}

void ContactPanel::readPreset(const core::LayoutPreset &preset)
{
    // Cells of a given size and different gaps come from the command line or a file only;
    // the tab counts cells and has one gap.
    const core::ContactSettings &contact = preset.contact;
    m_columns->setValue(contact.cells.columns);
    m_rows->setValue(contact.cells.rows);
    m_gap->setPoints(contact.cells.columnGap);
    m_captions->setChecked(contact.captions);
    m_title->setText(contact.title);
}

core::ContactPlan ContactPanel::plan(const LayoutInput &input) const
{
    return core::planContactSheet(preset(input), typicalAspectRatio(input));
}

LayoutResult ContactPanel::compute(const LayoutInput &input) const
{
    const core::ContactPlan plan = this->plan(input);
    std::vector<core::GridImage> images = gridImages(input);
    if (m_captions->isChecked()) {
        for (size_t i = 0; i < images.size(); ++i)
            // A drawing's natural size is no pixel count: its name says enough.
            images[i].caption = core::contactCaption(
                input.images[i].name, input.images[i].vector ? QSize() : input.images[i].pixels);
    }
    const QString title = m_title->text().trimmed().isEmpty() ? input.folder
                                                               : m_title->text().trimmed();
    LayoutResult result;
    result.layout = core::contactLayout(plan, images, title);
    // The captions under the photos are the sheet's own.
    core::addPictureText(result.layout, images,
                         core::modeText(core::LayoutMode::Contact, input.text));
    if (!plan.isValid()) {
        result.summary = plan.error();
        return result;
    }
    result.printSize = plan.grid.cellSize;

    const int photos = static_cast<int>(images.size());
    const int sheets = result.layout.sheetCount();
    QString text = tr("%1 × %2 photos per %3 sheet\n")
                       .arg(plan.grid.columns)
                       .arg(plan.grid.rows)
                       .arg(plan.grid.orientation == core::Orientation::Portrait
                                ? tr("portrait")
                                : tr("landscape"));
    text += (photos == 1 ? tr("1 photo") : tr("%1 photos").arg(photos))
            + (sheets == 1 ? tr(" on 1 sheet") : tr(" on %1 sheets").arg(sheets));
    text += unreadImagesNote(input);
    result.summary = text;
    return result;
}

QVariantMap ContactPanel::settings() const
{
    return {
        {QStringLiteral("columns"), m_columns->value()},
        {QStringLiteral("rows"), m_rows->value()},
        {QStringLiteral("gap"), m_gap->points()},
        {QStringLiteral("captions"), m_captions->isChecked()},
    };
}

void ContactPanel::setSettings(const QVariantMap &settings)
{
    if (settings.contains(QStringLiteral("columns")))
        m_columns->setValue(settings.value(QStringLiteral("columns")).toInt());
    if (settings.contains(QStringLiteral("rows")))
        m_rows->setValue(settings.value(QStringLiteral("rows")).toInt());
    if (settings.contains(QStringLiteral("gap")))
        m_gap->setPoints(settings.value(QStringLiteral("gap")).toDouble());
    if (settings.contains(QStringLiteral("captions")))
        m_captions->setChecked(settings.value(QStringLiteral("captions")).toBool());
}

QVariantMap ContactPanel::jobSettings() const
{
    QVariantMap settings = this->settings();
    settings.insert(QStringLiteral("title"), m_title->text());
    return settings;
}

void ContactPanel::setJobSettings(const QVariantMap &settings)
{
    setSettings(settings);
    if (settings.contains(QStringLiteral("title")))
        m_title->setText(settings.value(QStringLiteral("title")).toString());
}

std::vector<SettingName> ContactPanel::settingNames() const
{
    return {
        {QStringLiteral("columns"), labelText(tr("Columns:"))},
        {QStringLiteral("rows"), labelText(tr("Rows:"))},
        {QStringLiteral("gap"), labelText(tr("Gap:"))},
        {QStringLiteral("title"), labelText(tr("Title:"))},
        {QStringLiteral("captions"), labelText(tr("File names under the photos"))},
    };
}

} // namespace pk::app
