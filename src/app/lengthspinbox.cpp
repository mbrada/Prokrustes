// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/lengthspinbox.h"

#include <QSignalBlocker>

#include <algorithm>

namespace pk::app {
namespace {

// Millimetres need no fraction for a person to read; centimetres and inches do.
int decimalsFor(core::LengthUnit unit)
{
    switch (unit) {
    case core::LengthUnit::Millimeter:
    case core::LengthUnit::Point:
        return 1;
    case core::LengthUnit::Centimeter:
    case core::LengthUnit::Inch:
        return 2;
    }
    return 1;
}

double stepFor(core::LengthUnit unit)
{
    switch (unit) {
    case core::LengthUnit::Millimeter:
    case core::LengthUnit::Point:
        return 1.0;
    case core::LengthUnit::Centimeter:
        return 0.1;
    case core::LengthUnit::Inch:
        return 0.05;
    }
    return 1.0;
}

// Whole millimetres, one decimal of a centimetre, two of an inch; no trailing zeros.
QString number(double points, core::LengthUnit unit)
{
    const int decimals = unit == core::LengthUnit::Inch        ? 2
                         : unit == core::LengthUnit::Centimeter ? 1
                                                                : 0;
    QString text = QString::number(core::fromPoints(points, unit), 'f', decimals);
    if (text.contains(u'.')) {
        while (text.endsWith(u'0'))
            text.chop(1);
        if (text.endsWith(u'.'))
            text.chop(1);
    }
    return text;
}

} // namespace

QString unitSuffix(core::LengthUnit unit)
{
    switch (unit) {
    case core::LengthUnit::Millimeter:
        return QStringLiteral(" mm");
    case core::LengthUnit::Centimeter:
        return QStringLiteral(" cm");
    case core::LengthUnit::Inch:
        return QStringLiteral(" in");
    case core::LengthUnit::Point:
        return QStringLiteral(" pt");
    }
    return {};
}

QString formatLength(double points, core::LengthUnit unit)
{
    return number(points, unit) + unitSuffix(unit);
}

LengthSpinBox *createLengthBox(const QString &name, double minimum, double maximum,
                               double value)
{
    auto *box = new LengthSpinBox;
    box->setObjectName(name);
    box->setPointRange(minimum, maximum);
    box->setPoints(value);
    return box;
}

QString formatSize(QSizeF points, core::LengthUnit unit)
{
    return QStringLiteral("%1 × %2%3")
        .arg(number(points.width(), unit), number(points.height(), unit), unitSuffix(unit));
}

LengthSpinBox::LengthSpinBox(QWidget *parent)
    : QDoubleSpinBox(parent)
{
    setKeyboardTracking(false);
    connect(this, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        if (m_showing)
            return;
        // The box rounds its range to the decimals it shows, 100 mm to 3.94 in: the length
        // stays within the range in points, which presets and the command line share.
        m_points = std::clamp(core::toPoints(value, m_unit), m_minimum,
                              std::max(m_minimum, m_maximum));
        emit pointsChanged(m_points);
    });
    showPoints();
}

void LengthSpinBox::setPoints(double points)
{
    points = std::clamp(points, m_minimum, std::max(m_minimum, m_maximum));
    if (points == m_points)
        return;
    m_points = points;
    showPoints();
    emit pointsChanged(m_points);
}

void LengthSpinBox::setPointRange(double minimum, double maximum)
{
    m_minimum = minimum;
    m_maximum = maximum;
    m_points = std::clamp(m_points, m_minimum, std::max(m_minimum, m_maximum));
    showPoints();
}

void LengthSpinBox::setUnit(core::LengthUnit unit)
{
    m_unit = unit;
    showPoints();
}

void LengthSpinBox::showPoints()
{
    m_showing = true;
    setDecimals(decimalsFor(m_unit));
    setSingleStep(stepFor(m_unit));
    setSuffix(unitSuffix(m_unit));
    setRange(core::fromPoints(m_minimum, m_unit), core::fromPoints(m_maximum, m_unit));
    setValue(core::fromPoints(m_points, m_unit));
    m_showing = false;
}

} // namespace pk::app
