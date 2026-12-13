// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/units.h"

#include <QDoubleSpinBox>
#include <QSizeF>
#include <QString>

namespace pk::app {

// " mm", " cm", " in" or " pt".
QString unitSuffix(core::LengthUnit unit);

// "150 × 100 mm" in the unit, with the precision a person reads.
QString formatSize(QSizeF points, core::LengthUnit unit);
QString formatLength(double points, core::LengthUnit unit);

class LengthSpinBox;

// A length box named `name` (for tests and settings), from `minimum` to `maximum` and set
// to `value`, all in points.
LengthSpinBox *createLengthBox(const QString &name, double minimum, double maximum,
                               double value);

// Edits a length that the program keeps in points, shown in the unit the user
// prefers. Switching the unit only changes the display: the length stays exact.
class LengthSpinBox : public QDoubleSpinBox
{
    Q_OBJECT

public:
    explicit LengthSpinBox(QWidget *parent = nullptr);

    double points() const { return m_points; }
    void setPoints(double points);
    void setPointRange(double minimum, double maximum);

    core::LengthUnit unit() const { return m_unit; }
    void setUnit(core::LengthUnit unit);

signals:
    // When the user or setPoints() changes the length, not when only the unit changes.
    void pointsChanged(double points);

private:
    void showPoints();

    double m_points = 0.0;
    double m_minimum = 0.0;
    double m_maximum = 0.0;
    core::LengthUnit m_unit = core::LengthUnit::Millimeter;
    bool m_showing = false;
};

} // namespace pk::app
