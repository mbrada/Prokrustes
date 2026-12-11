// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/units.h"

#include <QRegularExpression>
#include <QString>

namespace bb::core {

double toPoints(double value, LengthUnit unit)
{
    switch (unit) {
    case LengthUnit::Point:
        return value;
    case LengthUnit::Millimeter:
        return mmToPt(value);
    case LengthUnit::Centimeter:
        return mmToPt(value * 10.0);
    case LengthUnit::Inch:
        return inToPt(value);
    }
    return value;
}

double fromPoints(double points, LengthUnit unit)
{
    return points / toPoints(1.0, unit);
}

std::optional<double> parseLength(QStringView text, LengthUnit defaultUnit)
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(^\s*(\d+(?:[.,]\d+)?)\s*(mm|cm|in|pt|")?\s*$)"),
        QRegularExpression::CaseInsensitiveOption);

    const QRegularExpressionMatch match = pattern.match(text.toString());
    if (!match.hasMatch())
        return std::nullopt;

    QString number = match.captured(1);
    number.replace(u',', u'.');
    bool ok = false;
    const double value = number.toDouble(&ok); // always the C locale
    if (!ok)
        return std::nullopt;

    const QString suffix = match.captured(2).toLower();
    LengthUnit unit = defaultUnit;
    if (suffix == u"mm")
        unit = LengthUnit::Millimeter;
    else if (suffix == u"cm")
        unit = LengthUnit::Centimeter;
    else if (suffix == u"in" || suffix == u"\"")
        unit = LengthUnit::Inch;
    else if (suffix == u"pt")
        unit = LengthUnit::Point;

    return toPoints(value, unit);
}

} // namespace bb::core
