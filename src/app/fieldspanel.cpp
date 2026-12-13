// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/fieldspanel.h"

#include "app/lengthspinbox.h"
#include "core/preset.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QToolButton>

#include <algorithm>
#include <initializer_list>
#include <utility>

namespace pk::app {
namespace {

// Rows of the field list shown at once.
constexpr int kListRows = 4;

QWidget *row(std::initializer_list<QWidget *> widgets)
{
    auto *widget = new QWidget;
    auto *layout = new QHBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    for (QWidget *child : widgets)
        layout->addWidget(child, 1);
    return widget;
}

QString fieldKey(int index, const char *name)
{
    return QStringLiteral("field%1/%2").arg(index + 1).arg(QLatin1StringView(name));
}

// The braces of a column's placeholder: "{Name}".
QString placeholder(const QString &column)
{
    return u'{' + column + u'}';
}

} // namespace

FieldsPanel::FieldsPanel(QWidget *parent)
    : QGroupBox(tr("Variable data"), parent)
{
    m_dataFile = new QLineEdit;
    m_dataFile->setObjectName(QStringLiteral("dataFile"));
    m_dataFile->setReadOnly(true);
    m_dataFile->setPlaceholderText(tr("None"));
    m_dataFile->setToolTip(tr("A CSV file whose rows are the pieces: a card of the grid or a "
                              "sheet of the photo for each row, in place of the copies. Its "
                              "first row names the columns, which fields show as {Name}."));
    m_chooseData = new QPushButton(tr("Choose…"));
    m_chooseData->setObjectName(QStringLiteral("chooseData"));
    m_clearData = new QToolButton;
    m_clearData->setObjectName(QStringLiteral("clearData"));
    m_clearData->setIcon(style()->standardIcon(QStyle::SP_LineEditClearButton));
    m_clearData->setToolTip(tr("No data file"));
    auto *dataRow = new QHBoxLayout;
    dataRow->addWidget(m_dataFile, 1);
    dataRow->addWidget(m_chooseData);
    dataRow->addWidget(m_clearData);

    m_pictureColumn = new QComboBox;
    m_pictureColumn->setObjectName(QStringLiteral("pictureColumn"));
    m_pictureColumn->setToolTip(tr("A column naming each row's picture, a file next to the data "
                                   "file or in a folder beside it, such as a guest's photo on "
                                   "a badge. Rows without one show the image of the list."));

    m_numberStart = new QSpinBox;
    m_numberStart->setObjectName(QStringLiteral("numberStart"));
    m_numberStart->setRange(0, core::kMaxNumberStart);
    m_numberStart->setPrefix(tr("from "));
    m_numberStep = new QSpinBox;
    m_numberStep->setObjectName(QStringLiteral("numberStep"));
    m_numberStep->setRange(1, core::kMaxNumberStep);
    m_numberStep->setPrefix(tr("step "));
    m_numberDigits = new QSpinBox;
    m_numberDigits->setObjectName(QStringLiteral("numberDigits"));
    m_numberDigits->setRange(0, core::kMaxNumberDigits);
    m_numberDigits->setPrefix(tr("digits "));
    m_numberDigits->setSpecialValueText(tr("any digits"));
    for (QSpinBox *box : {m_numberStart, m_numberStep, m_numberDigits}) {
        box->setToolTip(tr("The number {n} in a field: the first piece gets the first number, "
                           "each next one a step more, with zeros in front up to the digits, "
                           "as 007. {n:000} gives the zeros in the field itself."));
    }
    const core::Numbering numbering;
    m_numberStart->setValue(numbering.start);
    m_numberStep->setValue(numbering.step);
    m_numberDigits->setValue(numbering.digits);

    m_list = new QListWidget;
    m_list->setObjectName(QStringLiteral("fieldList"));
    m_list->setMaximumHeight(m_list->fontMetrics().height() * (kListRows + 1));
    m_list->setToolTip(tr("Text on every piece. Drag a field in the preview to move it, or its "
                          "edges and corners to resize it."));
    m_add = new QPushButton(tr("Add Field"));
    m_add->setObjectName(QStringLiteral("addField"));
    m_remove = new QPushButton(tr("Remove Field"));
    m_remove->setObjectName(QStringLiteral("removeField"));

    m_text = new QLineEdit;
    m_text->setObjectName(QStringLiteral("fieldText"));
    m_text->setPlaceholderText(tr("Text, such as No. {n} or {Name}"));
    m_text->setToolTip(tr("{n} is the piece's number, {n:000} the number with zeros in front, "
                          "{Name} the value of the data file's column Name; {{ and }} write "
                          "braces."));
    m_insertMenu = new QMenu(this);
    m_insert = new QToolButton;
    m_insert->setObjectName(QStringLiteral("insertPlaceholder"));
    m_insert->setText(tr("Insert"));
    m_insert->setMenu(m_insertMenu);
    m_insert->setPopupMode(QToolButton::InstantPopup);
    m_insert->setToolTip(tr("Insert the number or a column of the data file"));
    auto *textRow = new QHBoxLayout;
    textRow->addWidget(m_text, 1);
    textRow->addWidget(m_insert);

    const core::TextField plain;
    m_x = createLengthBox(QStringLiteral("fieldX"), 0.0, core::kMaxFieldSide, plain.box.x());
    m_y = createLengthBox(QStringLiteral("fieldY"), 0.0, core::kMaxFieldSide, plain.box.y());
    m_width = createLengthBox(QStringLiteral("fieldWidth"), core::kMinFieldSide,
                              core::kMaxFieldSide, plain.box.width());
    m_height = createLengthBox(QStringLiteral("fieldHeight"), core::kMinFieldSide,
                               core::kMaxFieldSide, plain.box.height());
    m_x->setToolTip(tr("From the left and top edges of the piece as it stands upright, also "
                       "when it is turned to fit its cell."));
    m_y->setToolTip(m_x->toolTip());
    m_width->setToolTip(tr("Width and height of the field's box."));
    m_height->setToolTip(m_width->toolTip());

    m_font = new QFontComboBox;
    m_font->setObjectName(QStringLiteral("fieldFont"));
    m_font->setToolTip(tr("Any font of this computer; the PDF carries it. A computer without "
                          "the font prints a job or preset with a default one."));
    m_size = new QDoubleSpinBox;
    m_size->setObjectName(QStringLiteral("fieldSize"));
    m_size->setRange(core::kMinFieldSize, core::kMaxFieldSize);
    m_size->setDecimals(1);
    m_size->setSuffix(tr(" pt"));
    m_size->setValue(plain.size);
    m_bold = new QCheckBox(tr("Bold"));
    m_bold->setObjectName(QStringLiteral("fieldBold"));
    m_italic = new QCheckBox(tr("Italic"));
    m_italic->setObjectName(QStringLiteral("fieldItalic"));
    auto *styleRow = new QHBoxLayout;
    styleRow->addWidget(m_size, 1);
    styleRow->addWidget(m_bold);
    styleRow->addWidget(m_italic);

    m_colourButton = new QPushButton;
    m_colourButton->setObjectName(QStringLiteral("fieldColour"));
    m_colourButton->setToolTip(tr("A PDF for a press prints black in black ink alone and "
                                  "converts other colours with the CMYK profile."));

    m_alignment = new QComboBox;
    m_alignment->setObjectName(QStringLiteral("fieldAlign"));
    for (const QString &key : core::alignmentKeys())
        m_alignment->addItem(alignmentName(*core::alignmentFromKey(key)), key);
    m_fit = new QComboBox;
    m_fit->setObjectName(QStringLiteral("fieldFit"));
    m_fit->addItem(tr("Shrink to fit"), core::textFitKey(core::TextFit::Shrink));
    m_fit->addItem(tr("Wrap, then shrink"), core::textFitKey(core::TextFit::Wrap));
    m_fit->addItem(tr("Cut off"), core::textFitKey(core::TextFit::Clip));
    m_fit->setToolTip(tr("What becomes of text too long for its box: it gets smaller, its "
                         "words wrap onto more lines first, or it keeps its size and is cut "
                         "off at the box."));

    m_form = new QFormLayout(this);
    m_form->addRow(tr("Data file:"), dataRow);
    m_form->addRow(tr("Picture column:"), m_pictureColumn);
    m_form->addRow(tr("Numbering:"), row({m_numberStart, m_numberStep, m_numberDigits}));
    m_form->addRow(tr("Fields:"), m_list);
    m_form->addRow(QString(), row({m_add, m_remove}));
    m_form->addRow(tr("Text:"), textRow);
    m_form->addRow(tr("Position:"), row({m_x, m_y}));
    m_form->addRow(tr("Box:"), row({m_width, m_height}));
    m_form->addRow(tr("Font:"), m_font);
    m_form->addRow(tr("Size:"), styleRow);
    m_form->addRow(tr("Colour:"), m_colourButton);
    m_form->addRow(tr("Alignment:"), m_alignment);
    m_form->addRow(tr("Long text:"), m_fit);
    m_fieldControls = {m_remove, m_text,  m_insert, m_x,     m_y,         m_width,     m_height,
                       m_font,   m_size,  m_bold,   m_italic, m_colourButton, m_alignment, m_fit};

    updateColumns();
    setColour(plain.colour);
    showField();

    connect(m_chooseData, &QPushButton::clicked, this, &FieldsPanel::dataFileRequested);
    connect(m_clearData, &QToolButton::clicked, this, [this] { setDataFile(QString()); });
    connect(m_pictureColumn, &QComboBox::currentIndexChanged, this, &FieldsPanel::changed);
    for (QSpinBox *box : {m_numberStart, m_numberStep, m_numberDigits})
        connect(box, &QSpinBox::valueChanged, this, &FieldsPanel::changed);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int index) {
        showField();
        emit currentFieldChanged(index);
    });
    connect(m_add, &QPushButton::clicked, this, &FieldsPanel::addField);
    connect(m_remove, &QPushButton::clicked, this, &FieldsPanel::removeField);
    connect(m_text, &QLineEdit::textChanged, this, &FieldsPanel::editField);
    for (LengthSpinBox *box : {m_x, m_y, m_width, m_height})
        connect(box, &LengthSpinBox::pointsChanged, this, &FieldsPanel::editField);
    connect(m_font, &QFontComboBox::currentFontChanged, this, &FieldsPanel::editField);
    connect(m_size, &QDoubleSpinBox::valueChanged, this, &FieldsPanel::editField);
    for (QCheckBox *box : {m_bold, m_italic})
        connect(box, &QCheckBox::toggled, this, &FieldsPanel::editField);
    connect(m_colourButton, &QPushButton::clicked, this, &FieldsPanel::chooseColour);
    for (QComboBox *box : {m_alignment, m_fit})
        connect(box, &QComboBox::currentIndexChanged, this, &FieldsPanel::editField);
}

core::FieldSettings FieldsPanel::fieldSettings() const
{
    core::FieldSettings settings;
    settings.fields = m_fields;
    settings.numbering = {m_numberStart->value(), m_numberStep->value(), m_numberDigits->value()};
    settings.pictureColumn = m_pictureColumn->currentData().toString();
    return settings;
}

void FieldsPanel::setFieldSettings(const core::FieldSettings &fields)
{
    const int current = currentField();
    m_fields = fields.fields;
    if (m_fields.size() > static_cast<size_t>(core::kMaxFields))
        m_fields.resize(static_cast<size_t>(core::kMaxFields));
    {
        const QSignalBlocker start(m_numberStart);
        const QSignalBlocker step(m_numberStep);
        const QSignalBlocker digits(m_numberDigits);
        m_numberStart->setValue(fields.numbering.start);
        m_numberStep->setValue(fields.numbering.step);
        m_numberDigits->setValue(fields.numbering.digits);
    }
    {
        const QSignalBlocker blocker(m_pictureColumn);
        updateColumns();
        m_pictureColumn->setCurrentIndex(
            std::max(0, m_pictureColumn->findData(fields.pictureColumn)));
        if (m_pictureColumn->currentData().toString() != fields.pictureColumn) {
            m_pictureColumn->addItem(fields.pictureColumn, fields.pictureColumn);
            m_pictureColumn->setCurrentIndex(m_pictureColumn->count() - 1);
        }
    }
    updateList();
    setCurrentField(std::min(current < 0 ? 0 : current, static_cast<int>(m_fields.size()) - 1));
    showField();
    emit changed();
}

void FieldsPanel::setDataFile(const QString &path)
{
    if (path == m_dataPath)
        return;
    m_dataPath = path;
    m_dataFile->setText(QFileInfo(path).fileName());
    m_dataFile->setToolTip(QDir::toNativeSeparators(path));
    m_clearData->setEnabled(!path.isEmpty());
    emit dataFileChanged();
    emit changed();
}

void FieldsPanel::setColumns(const QStringList &columns)
{
    if (columns == m_columns)
        return;
    m_columns = columns;
    const QString chosen = m_pictureColumn->currentData().toString();
    {
        const QSignalBlocker blocker(m_pictureColumn);
        updateColumns();
        // A column the data does not have stays chosen, as the preset gave it.
        int index = m_pictureColumn->findData(chosen);
        if (index < 0) {
            m_pictureColumn->addItem(chosen, chosen);
            index = m_pictureColumn->count() - 1;
        }
        m_pictureColumn->setCurrentIndex(index);
    }
}

void FieldsPanel::updateColumns()
{
    m_pictureColumn->clear();
    m_pictureColumn->addItem(tr("None"), QString());
    for (const QString &column : std::as_const(m_columns)) {
        if (!column.isEmpty())
            m_pictureColumn->addItem(column, column);
    }
    m_insertMenu->clear();
    m_insertMenu->addAction(tr("Number {n}"), this,
                            [this] { insertPlaceholder(QStringLiteral("{n}")); });
    m_insertMenu->addAction(tr("Number with zeros {n:000}"), this,
                            [this] { insertPlaceholder(QStringLiteral("{n:000}")); });
    m_insertMenu->addSeparator();
    if (m_columns.isEmpty()) {
        m_insertMenu->addAction(tr("Columns of a data file"))->setEnabled(false);
        return;
    }
    for (const QString &column : std::as_const(m_columns)) {
        if (column.isEmpty() || column.contains(u'}'))
            continue;
        QString text = placeholder(column);
        m_insertMenu->addAction(text.replace(u'&', QStringLiteral("&&")), this,
                                [this, column] { insertPlaceholder(placeholder(column)); });
    }
}

void FieldsPanel::insertPlaceholder(const QString &text)
{
    m_text->insert(text);
    m_text->setFocus();
}

void FieldsPanel::setSupport(bool fields)
{
    setEnabled(fields);
    showField(); // the controls of a field only while one is chosen
}

int FieldsPanel::currentField() const
{
    const int row = m_list->currentRow();
    return row >= 0 && row < static_cast<int>(m_fields.size()) ? row : -1;
}

void FieldsPanel::setCurrentField(int index)
{
    if (index >= static_cast<int>(m_fields.size()))
        index = -1;
    if (index != m_list->currentRow())
        m_list->setCurrentRow(index);
}

void FieldsPanel::setFieldBox(int index, const QRectF &box)
{
    if (index < 0 || index >= static_cast<int>(m_fields.size()))
        return;
    core::TextField &field = m_fields[static_cast<size_t>(index)];
    if (field.box == box)
        return;
    field.box = box;
    if (index == currentField())
        showField();
    emit changed();
}

void FieldsPanel::addField()
{
    if (m_fields.size() >= static_cast<size_t>(core::kMaxFields))
        return;
    core::TextField field;
    field.text = m_columns.isEmpty() || m_columns.constFirst().contains(u'}')
                     ? tr("Text")
                     : placeholder(m_columns.constFirst());
    // Each new field below the last one, so that they do not cover each other.
    if (!m_fields.empty()) {
        const QRectF &last = m_fields.back().box;
        field.box.moveTop(last.bottom() + core::mmToPt(2.0));
        field.box.moveLeft(last.left());
    }
    m_fields.push_back(field);
    updateList();
    setCurrentField(static_cast<int>(m_fields.size()) - 1);
    emit changed();
}

void FieldsPanel::removeField()
{
    const int index = currentField();
    if (index < 0)
        return;
    m_fields.erase(m_fields.begin() + index);
    updateList();
    setCurrentField(std::min(index, static_cast<int>(m_fields.size()) - 1));
    showField();
    emit changed();
}

void FieldsPanel::updateList()
{
    const QSignalBlocker blocker(m_list);
    const int current = m_list->currentRow();
    while (m_list->count() > static_cast<int>(m_fields.size()))
        delete m_list->takeItem(m_list->count() - 1);
    while (m_list->count() < static_cast<int>(m_fields.size()))
        m_list->addItem(QString());
    for (int i = 0; i < m_list->count(); ++i) {
        const QString text = m_fields[static_cast<size_t>(i)].text.trimmed();
        m_list->item(i)->setText(text.isEmpty() ? tr("(empty)") : text);
    }
    m_list->setCurrentRow(std::min(current, m_list->count() - 1));
    m_add->setEnabled(m_fields.size() < static_cast<size_t>(core::kMaxFields));
}

void FieldsPanel::showField()
{
    const int index = currentField();
    const bool chosen = index >= 0;
    for (QWidget *control : std::as_const(m_fieldControls))
        control->setEnabled(chosen);
    if (!chosen)
        return;
    const core::TextField &field = m_fields[static_cast<size_t>(index)];
    m_showing = true;
    if (m_text->text() != field.text)
        m_text->setText(field.text);
    m_x->setPoints(field.box.x());
    m_y->setPoints(field.box.y());
    m_width->setPoints(field.box.width());
    m_height->setPoints(field.box.height());
    m_font->setCurrentFont(field.family.isEmpty() ? QFont() : QFont(field.family));
    m_shownFamily = m_font->currentFont().family();
    m_size->setValue(field.size);
    m_bold->setChecked(field.bold);
    m_italic->setChecked(field.italic);
    setColour(field.colour);
    restoreComboData(m_alignment, core::alignmentKey(field.alignment));
    restoreComboData(m_fit, core::textFitKey(field.fit));
    m_showing = false;
}

void FieldsPanel::editField()
{
    const int index = currentField();
    if (m_showing || index < 0)
        return;
    core::TextField &field = m_fields[static_cast<size_t>(index)];
    const core::TextField before = field;
    field.text = m_text->text();
    field.box = QRectF(m_x->points(), m_y->points(), m_width->points(), m_height->points());
    // A field keeps no font, or one missing here, until another one is chosen.
    const QString family = m_font->currentFont().family();
    if (family != m_shownFamily) {
        field.family = family;
        m_shownFamily = family;
    }
    field.size = m_size->value();
    field.bold = m_bold->isChecked();
    field.italic = m_italic->isChecked();
    field.colour = m_colour;
    field.alignment =
        core::alignmentFromKey(m_alignment->currentData().toString()).value_or(field.alignment);
    field.fit = core::textFitFromKey(m_fit->currentData().toString()).value_or(field.fit);
    if (field == before)
        return;
    if (field.text != before.text)
        updateList();
    emit changed();
}

void FieldsPanel::setColour(quint32 rgb)
{
    m_colour = rgb & 0xffffffU;
    const int side = m_colourButton->fontMetrics().height();
    QPixmap swatch(side, side);
    swatch.fill(QColor::fromRgb(static_cast<QRgb>(m_colour) | 0xff000000U));
    QPainter(&swatch).drawRect(0, 0, side - 1, side - 1);
    m_colourButton->setIcon(swatch);
    m_colourButton->setText(core::colourKey(m_colour));
}

void FieldsPanel::chooseColour()
{
    const QColor chosen =
        QColorDialog::getColor(QColor::fromRgb(static_cast<QRgb>(m_colour) | 0xff000000U), this,
                               tr("Field Colour"));
    if (!chosen.isValid())
        return;
    setColour(chosen.rgb() & 0xffffffU);
    editField();
}

QVariantMap FieldsPanel::settings() const
{
    const core::FieldSettings fields = fieldSettings();
    QVariantMap values{
        {QStringLiteral("pictureColumn"), fields.pictureColumn},
        {QStringLiteral("numberStart"), fields.numbering.start},
        {QStringLiteral("numberStep"), fields.numbering.step},
        {QStringLiteral("numberDigits"), fields.numbering.digits},
        {QStringLiteral("fields"), static_cast<int>(m_fields.size())},
    };
    for (int i = 0; i < static_cast<int>(m_fields.size()); ++i) {
        const core::TextField &field = m_fields[static_cast<size_t>(i)];
        values.insert(fieldKey(i, "text"), field.text);
        values.insert(fieldKey(i, "x"), field.box.x());
        values.insert(fieldKey(i, "y"), field.box.y());
        values.insert(fieldKey(i, "width"), field.box.width());
        values.insert(fieldKey(i, "height"), field.box.height());
        values.insert(fieldKey(i, "font"), field.family);
        values.insert(fieldKey(i, "size"), field.size);
        values.insert(fieldKey(i, "bold"), field.bold);
        values.insert(fieldKey(i, "italic"), field.italic);
        values.insert(fieldKey(i, "colour"), core::colourKey(field.colour));
        values.insert(fieldKey(i, "align"), core::alignmentKey(field.alignment));
        values.insert(fieldKey(i, "fit"), core::textFitKey(field.fit));
    }
    return values;
}

void FieldsPanel::setSettings(const QVariantMap &settings)
{
    core::FieldSettings fields = fieldSettings();
    const auto has = [&settings](const QString &name) { return settings.contains(name); };
    const auto value = [&settings](const QString &name) { return settings.value(name); };
    if (has(QStringLiteral("pictureColumn")))
        fields.pictureColumn = value(QStringLiteral("pictureColumn")).toString();
    const auto number = [&](const QString &name, int &target, int minimum, int maximum) {
        if (has(name))
            target = std::clamp(value(name).toInt(), minimum, maximum);
    };
    number(QStringLiteral("numberStart"), fields.numbering.start, 0, core::kMaxNumberStart);
    number(QStringLiteral("numberStep"), fields.numbering.step, 1, core::kMaxNumberStep);
    number(QStringLiteral("numberDigits"), fields.numbering.digits, 0, core::kMaxNumberDigits);
    if (has(QStringLiteral("fields"))) {
        const int count = std::clamp(value(QStringLiteral("fields")).toInt(), 0, core::kMaxFields);
        fields.fields.clear();
        for (int i = 0; i < count; ++i) {
            core::TextField field;
            const auto at = [&](const char *name) { return value(fieldKey(i, name)); };
            const auto length = [&](const char *name, double fallback, double minimum) {
                const QVariant stored = at(name);
                return stored.isValid()
                           ? std::clamp(stored.toDouble(), minimum, core::kMaxFieldSide)
                           : fallback;
            };
            field.text = at("text").toString();
            field.box = QRectF(length("x", field.box.x(), 0.0), length("y", field.box.y(), 0.0),
                               length("width", field.box.width(), core::kMinFieldSide),
                               length("height", field.box.height(), core::kMinFieldSide));
            field.family = at("font").toString();
            if (at("size").isValid())
                field.size =
                    std::clamp(at("size").toDouble(), core::kMinFieldSize, core::kMaxFieldSize);
            field.bold = at("bold").toBool();
            field.italic = at("italic").toBool();
            field.colour = core::colourFromKey(at("colour").toString()).value_or(field.colour);
            field.alignment =
                core::alignmentFromKey(at("align").toString()).value_or(field.alignment);
            field.fit = core::textFitFromKey(at("fit").toString()).value_or(field.fit);
            fields.fields.push_back(field);
        }
    }
    if (fields != fieldSettings())
        setFieldSettings(fields);
}

QVariantMap FieldsPanel::jobSettings() const
{
    QVariantMap values = settings();
    values.insert(QStringLiteral("file"), m_dataPath);
    return values;
}

void FieldsPanel::setJobSettings(const QVariantMap &settings)
{
    setSettings(settings);
    setDataFile(settings.value(QStringLiteral("file")).toString());
}

std::vector<SettingName> FieldsPanel::settingNames() const
{
    std::vector<SettingName> names{
        {QStringLiteral("file"), labelText(tr("Data file:"))},
        {QStringLiteral("pictureColumn"), labelText(tr("Picture column:"))},
        {QStringLiteral("numberStart"), labelText(tr("Numbering:"))},
        {QStringLiteral("numberStep"), labelText(tr("Numbering:"))},
        {QStringLiteral("numberDigits"), labelText(tr("Numbering:"))},
        {QStringLiteral("fields"), labelText(tr("Fields:"))},
    };
    const std::pair<const char *, QString> controls[] = {
        {"text", tr("Text:")},       {"x", tr("Position:")},  {"y", tr("Position:")},
        {"width", tr("Box:")},       {"height", tr("Box:")},  {"font", tr("Font:")},
        {"size", tr("Size:")},       {"bold", tr("Bold")},    {"italic", tr("Italic")},
        {"colour", tr("Colour:")},   {"align", tr("Alignment:")}, {"fit", tr("Long text:")},
    };
    for (int i = 0; i < core::kMaxFields; ++i) {
        for (const auto &[key, label] : controls)
            names.push_back({fieldKey(i, key), labelText(label)});
    }
    return names;
}

} // namespace pk::app
