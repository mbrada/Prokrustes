// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/textpanel.h"

#include "core/preset.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>

#include <initializer_list>

namespace pk::app {
namespace {

using Widgets = std::initializer_list<QWidget *>;

QComboBox *createCombo(const QString &name)
{
    auto *box = new QComboBox;
    box->setObjectName(name);
    return box;
}

QString key(const QComboBox *box)
{
    return box->currentData().toString();
}

} // namespace

TextPanel::TextPanel(QWidget *parent)
    : QGroupBox(tr("Text"), parent)
{
    m_caption = createCombo(QStringLiteral("caption"));
    m_caption->addItem(tr("None"), core::captionContentKey(core::CaptionContent::None));
    m_caption->addItem(tr("File name"), core::captionContentKey(core::CaptionContent::FileName));
    m_caption->addItem(tr("Date taken"), core::captionContentKey(core::CaptionContent::DateTaken));
    m_caption->addItem(tr("File name and date"),
                       core::captionContentKey(core::CaptionContent::NameAndDate));
    m_caption->addItem(tr("Your text"), core::captionContentKey(core::CaptionContent::Text));
    m_caption->setToolTip(tr("A line on every photo: its file name, the day it was taken, as "
                             "the camera wrote it in the file, or your own text, such as a "
                             "copyright. Contact sheets have their own captions under the "
                             "photos."));

    m_captionText = new QLineEdit;
    m_captionText->setObjectName(QStringLiteral("captionText"));
    m_captionText->setPlaceholderText(tr("Text on every photo"));
    m_captionText->setClearButtonEnabled(true);

    m_position = createCombo(QStringLiteral("captionPosition"));
    const std::pair<Qt::Alignment, QString> positions[] = {
        {Qt::AlignBottom | Qt::AlignRight, tr("Bottom right")},
        {Qt::AlignBottom | Qt::AlignHCenter, tr("Bottom centre")},
        {Qt::AlignBottom | Qt::AlignLeft, tr("Bottom left")},
        {Qt::AlignTop | Qt::AlignRight, tr("Top right")},
        {Qt::AlignTop | Qt::AlignHCenter, tr("Top centre")},
        {Qt::AlignTop | Qt::AlignLeft, tr("Top left")},
    };
    for (const auto &[alignment, name] : positions)
        m_position->addItem(name, core::alignmentKey(alignment));
    m_position->setToolTip(tr("Where on the photo as it stands upright, also when it is turned "
                              "to fit its cell."));

    m_size = new QDoubleSpinBox;
    m_size->setObjectName(QStringLiteral("captionSize"));
    m_size->setRange(core::kMinCaptionSize, core::kMaxCaptionSize);
    m_size->setDecimals(1);
    m_size->setSingleStep(1.0);
    m_size->setSuffix(tr(" pt"));
    m_size->setValue(core::kDefaultCaptionSize);

    m_captionColour = createCombo(QStringLiteral("captionColour"));
    m_captionColour->addItem(tr("White"), core::textInkKey(core::TextInk::White));
    m_captionColour->addItem(tr("Black"), core::textInkKey(core::TextInk::Black));
    m_captionColour->addItem(tr("Black on white"), core::textInkKey(core::TextInk::BlackOnPaper));
    m_captionColour->setToolTip(tr("Black on white stays readable on any photo. A PDF for a "
                                   "press prints black text in black ink alone."));

    m_watermark = new QLineEdit;
    m_watermark->setObjectName(QStringLiteral("watermark"));
    m_watermark->setPlaceholderText(tr("None"));
    m_watermark->setClearButtonEnabled(true);
    m_watermark->setToolTip(tr("Large text across every photo, corner to corner, such as "
                               "PROOF or your name, so that a proof cannot pass for the print."));

    m_watermarkColour = createCombo(QStringLiteral("watermarkColour"));
    m_watermarkColour->addItem(tr("White"), core::textInkKey(core::TextInk::White));
    m_watermarkColour->addItem(tr("Black"), core::textInkKey(core::TextInk::Black));

    m_opacity = new QSpinBox;
    m_opacity->setObjectName(QStringLiteral("watermarkOpacity"));
    m_opacity->setRange(core::kMinWatermarkOpacity, core::kMaxWatermarkOpacity);
    m_opacity->setSingleStep(5);
    m_opacity->setSuffix(tr(" %"));
    m_opacity->setValue(core::kDefaultWatermarkOpacity);
    m_opacity->setToolTip(tr("How much the watermark covers the photo: at 100 % nothing of the "
                             "photo shows through it."));

    m_form = new QFormLayout(this);
    m_form->addRow(tr("Caption:"), m_caption);
    m_form->addRow(QString(), m_captionText);
    m_form->addRow(tr("Position:"), m_position);
    m_form->addRow(tr("Size:"), m_size);
    m_form->addRow(tr("Caption colour:"), m_captionColour);
    m_form->addRow(tr("Watermark:"), m_watermark);
    m_form->addRow(tr("Watermark colour:"), m_watermarkColour);
    m_form->addRow(tr("Opacity:"), m_opacity);
    updateControls();

    connect(m_caption, &QComboBox::currentIndexChanged, this, [this] {
        updateControls();
        emit changed();
    });
    connect(m_watermark, &QLineEdit::textChanged, this, [this] {
        updateControls();
        emit changed();
    });
    connect(m_captionText, &QLineEdit::textChanged, this, &TextPanel::changed);
    for (QComboBox *box : {m_position, m_captionColour, m_watermarkColour})
        connect(box, &QComboBox::currentIndexChanged, this, &TextPanel::changed);
    connect(m_size, &QDoubleSpinBox::valueChanged, this, &TextPanel::changed);
    connect(m_opacity, &QSpinBox::valueChanged, this, &TextPanel::changed);
}

core::TextSettings TextPanel::textSettings() const
{
    core::TextSettings text;
    core::CaptionSettings &caption = text.caption;
    caption.content = core::captionContentFromKey(key(m_caption)).value_or(caption.content);
    caption.text = m_captionText->text().trimmed();
    caption.alignment = core::alignmentFromKey(key(m_position)).value_or(caption.alignment);
    caption.fontSize = m_size->value();
    caption.ink = core::textInkFromKey(key(m_captionColour)).value_or(caption.ink);
    core::WatermarkSettings &watermark = text.watermark;
    watermark.text = m_watermark->text().trimmed();
    watermark.ink = core::textInkFromKey(key(m_watermarkColour)).value_or(watermark.ink);
    watermark.opacity = m_opacity->value();
    return text;
}

void TextPanel::setTextSettings(const core::TextSettings &text)
{
    const core::CaptionSettings &caption = text.caption;
    restoreComboData(m_caption, core::captionContentKey(caption.content));
    if (caption.content == core::CaptionContent::Text)
        m_captionText->setText(caption.text);
    // A position the list lacks, such as the middle of the photo, keeps the one shown.
    restoreComboData(m_position, core::alignmentKey(caption.alignment));
    m_size->setValue(caption.fontSize);
    restoreComboData(m_captionColour, core::textInkKey(caption.ink));
    const core::WatermarkSettings &watermark = text.watermark;
    m_watermark->setText(watermark.text);
    const core::TextInk ink =
        watermark.ink == core::TextInk::White ? core::TextInk::White : core::TextInk::Black;
    restoreComboData(m_watermarkColour, core::textInkKey(ink));
    m_opacity->setValue(watermark.opacity);
}

void TextPanel::setSupport(bool captions, bool watermark)
{
    for (QWidget *control : Widgets{m_caption, m_captionText, m_position, m_size, m_captionColour})
        control->setEnabled(captions);
    for (QWidget *control : Widgets{m_watermark, m_watermarkColour, m_opacity})
        control->setEnabled(watermark);
}

QVariantMap TextPanel::settings() const
{
    return {
        {QStringLiteral("caption"), key(m_caption)},
        {QStringLiteral("captionText"), m_captionText->text()},
        {QStringLiteral("captionPosition"), key(m_position)},
        {QStringLiteral("captionSize"), m_size->value()},
        {QStringLiteral("captionColour"), key(m_captionColour)},
        {QStringLiteral("watermark"), m_watermark->text()},
        {QStringLiteral("watermarkColour"), key(m_watermarkColour)},
        {QStringLiteral("watermarkOpacity"), m_opacity->value()},
    };
}

void TextPanel::setSettings(const QVariantMap &settings)
{
    const auto has = [&settings](const char *name) {
        return settings.contains(QLatin1StringView(name));
    };
    const auto value = [&settings](const char *name) {
        return settings.value(QLatin1StringView(name));
    };
    restoreComboData(m_caption, value("caption"));
    if (has("captionText"))
        m_captionText->setText(value("captionText").toString());
    restoreComboData(m_position, value("captionPosition"));
    if (has("captionSize"))
        m_size->setValue(value("captionSize").toDouble());
    restoreComboData(m_captionColour, value("captionColour"));
    if (has("watermark"))
        m_watermark->setText(value("watermark").toString());
    restoreComboData(m_watermarkColour, value("watermarkColour"));
    if (has("watermarkOpacity"))
        m_opacity->setValue(value("watermarkOpacity").toInt());
}

std::vector<SettingName> TextPanel::settingNames() const
{
    return {
        {QStringLiteral("caption"), labelText(tr("Caption:"))},
        {QStringLiteral("captionText"), labelText(tr("Caption:"))},
        {QStringLiteral("captionPosition"), labelText(tr("Position:"))},
        {QStringLiteral("captionSize"), labelText(tr("Size:"))},
        {QStringLiteral("captionColour"), labelText(tr("Caption colour:"))},
        {QStringLiteral("watermark"), labelText(tr("Watermark:"))},
        {QStringLiteral("watermarkColour"), labelText(tr("Watermark colour:"))},
        {QStringLiteral("watermarkOpacity"), labelText(tr("Opacity:"))},
    };
}

void TextPanel::updateControls()
{
    const QString content = key(m_caption);
    const bool caption = content != core::captionContentKey(core::CaptionContent::None);
    m_form->setRowVisible(m_captionText,
                          content == core::captionContentKey(core::CaptionContent::Text));
    for (QWidget *row : Widgets{m_position, m_size, m_captionColour})
        m_form->setRowVisible(row, caption);
    const bool watermark = !m_watermark->text().trimmed().isEmpty();
    m_form->setRowVisible(m_watermarkColour, watermark);
    m_form->setRowVisible(m_opacity, watermark);
}

} // namespace pk::app
