// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/modepanel.h"
#include "core/fields.h"

#include <QGroupBox>
#include <QRectF>
#include <QStringList>
#include <QVariantMap>

#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFontComboBox;
class QFormLayout;
class QLineEdit;
class QListWidget;
class QMenu;
class QPushButton;
class QSpinBox;
class QToolButton;

namespace pk::app {

class LengthSpinBox;

// Variable data, which photos and grids share: a data file whose rows are the pieces, the
// column naming each row's picture, how pieces are numbered, and the text fields on every
// piece with the settings of the one chosen in the list.
class FieldsPanel : public QGroupBox
{
    Q_OBJECT

public:
    explicit FieldsPanel(QWidget *parent = nullptr);

    // The fields, their numbering and the picture column; the data file is the job's.
    core::FieldSettings fieldSettings() const;
    void setFieldSettings(const core::FieldSettings &fields);

    // The CSV file whose rows are the pieces; empty for none.
    QString dataFile() const { return m_dataPath; }
    void setDataFile(const QString &path);
    // The columns of the data file, offered as the picture column and to insert into a
    // field's text.
    void setColumns(const QStringList &columns);

    // Whether the current mode prints fields (core::printsFields()); the controls are
    // disabled otherwise.
    void setSupport(bool fields);

    // The field chosen in the list, whose settings the controls show; -1 for none.
    int currentField() const;
    void setCurrentField(int index);
    // Moves and resizes a field, as dragging it in the preview does: its box on the piece
    // standing upright, in points.
    void setFieldBox(int index, const QRectF &box);
    void addField();
    void removeField();

    // The settings by name, as the window keeps them between runs, and their labels in the
    // order of the controls, for the undo history; jobSettings() with the data file, which
    // belongs to one job.
    QVariantMap settings() const;
    void setSettings(const QVariantMap &settings);
    QVariantMap jobSettings() const;
    void setJobSettings(const QVariantMap &settings);
    std::vector<SettingName> settingNames() const;

signals:
    void changed();
    void dataFileChanged();
    void currentFieldChanged(int index);
    // Choose… was clicked: the window asks for a file.
    void dataFileRequested();

private:
    // Shows the current field in the controls, and the list as the fields are.
    void showField();
    void updateList();
    // The controls into the current field.
    void editField();
    void setColour(quint32 rgb);
    void chooseColour();
    void insertPlaceholder(const QString &text);
    void updateColumns();

    std::vector<core::TextField> m_fields;
    quint32 m_colour = 0x000000; // of the current field, as the colour button shows it
    QString m_shownFamily; // the font the font box shows for the current field
    QString m_dataPath;
    QStringList m_columns; // of the data file
    bool m_showing = false; // the controls are being set from a field, not by the user

    QFormLayout *m_form = nullptr;
    QLineEdit *m_dataFile = nullptr;
    QPushButton *m_chooseData = nullptr;
    QToolButton *m_clearData = nullptr;
    QComboBox *m_pictureColumn = nullptr;
    QSpinBox *m_numberStart = nullptr;
    QSpinBox *m_numberStep = nullptr;
    QSpinBox *m_numberDigits = nullptr;
    QListWidget *m_list = nullptr;
    QPushButton *m_add = nullptr;
    QPushButton *m_remove = nullptr;
    QLineEdit *m_text = nullptr;
    QToolButton *m_insert = nullptr;
    QMenu *m_insertMenu = nullptr;
    LengthSpinBox *m_x = nullptr;
    LengthSpinBox *m_y = nullptr;
    LengthSpinBox *m_width = nullptr;
    LengthSpinBox *m_height = nullptr;
    QFontComboBox *m_font = nullptr;
    QDoubleSpinBox *m_size = nullptr;
    QCheckBox *m_bold = nullptr;
    QCheckBox *m_italic = nullptr;
    QPushButton *m_colourButton = nullptr;
    QComboBox *m_alignment = nullptr;
    QComboBox *m_fit = nullptr;
    QList<QWidget *> m_fieldControls; // enabled while a field is chosen
};

} // namespace pk::app
