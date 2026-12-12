// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/printing.h"

#include "core/units.h"

#include <QCoreApplication>
#include <QString>

#include <algorithm>
#include <cmath>

namespace bb::core {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(bb::core::Calibration)
};

// Paper kept free around the page, and room for the scale, the title and the text.
constexpr double kPageMarginMm = 10.0;
constexpr double kScaleRoomMm = 10.0;
constexpr double kTitleMm = 12.0;
constexpr double kTextMm = 30.0;
constexpr double kTitleFontSize = 12.0;
constexpr double kTextFontSize = 8.0;
constexpr double kScaleFontSize = 6.0;

// Ticks every millimetre, longer every 5 and 10, as on a ruler.
double tickLengthMm(int mm)
{
    if (mm % 10 == 0)
        return 4.0;
    if (mm % 5 == 0)
        return 2.5;
    return 1.5;
}

} // namespace

QMarginsF printerMargins(const QMarginsF &hardware, Orientation orientation, double margin)
{
    QMarginsF sides = hardware;
    if (orientation == Orientation::Landscape) {
        // Upright top and bottom become left and right, in one order or the other.
        const double across = std::max(hardware.top(), hardware.bottom());
        const double along = std::max(hardware.left(), hardware.right());
        sides = QMarginsF(across, along, across, along);
    }
    return QMarginsF(std::max(margin, sides.left()), std::max(margin, sides.top()),
                     std::max(margin, sides.right()), std::max(margin, sides.bottom()));
}

double calibrationSquareSide(QSizeF paperSize)
{
    const QSizeF paper = portraitSize(paperSize);
    for (const double sideMm : {100.0, 50.0}) {
        const double width = sideMm + 2.0 * (kPageMarginMm + kScaleRoomMm);
        const double height =
            sideMm + 2.0 * kPageMarginMm + kTitleMm + kScaleRoomMm + kTextMm;
        if (paper.width() >= mmToPt(width) - 1e-6 && paper.height() >= mmToPt(height) - 1e-6)
            return mmToPt(sideMm);
    }
    return 0.0;
}

Layout calibrationLayout(QSizeF paperSize)
{
    Layout layout;
    const double side = calibrationSquareSide(paperSize);
    if (side <= 0.0) {
        layout.error = Tr::tr("The paper is too small for a calibration page.");
        return layout;
    }
    Sheet sheet;
    sheet.size = portraitSize(paperSize);
    const double width = sheet.size.width();
    const double height = sheet.size.height();
    const int sideMm = static_cast<int>(std::lround(ptToMm(side)));

    // In the middle, unless the title and the scale above it need the room.
    const double left = (width - side) / 2.0;
    const double top =
        std::max((height - side) / 2.0, mmToPt(kPageMarginMm + kTitleMm + kScaleRoomMm));
    const QRectF square(left, top, side, side);
    sheet.cutLines = {QLineF(square.topLeft(), square.topRight()),
                      QLineF(square.topRight(), square.bottomRight()),
                      QLineF(square.bottomRight(), square.bottomLeft()),
                      QLineF(square.bottomLeft(), square.topLeft())};

    const double numberWidth = mmToPt(10.0);
    const double numberHeight = mmToPt(3.0);
    const double gap = mmToPt(1.0);
    for (int mm = 0; mm <= sideMm; ++mm) {
        const double at = mmToPt(mm);
        const double length = mmToPt(tickLengthMm(mm));
        sheet.cutLines.emplace_back(QPointF(left + at, top), QPointF(left + at, top - length));
        sheet.cutLines.emplace_back(QPointF(left, top + at), QPointF(left - length, top + at));
        if (mm % 10 != 0)
            continue;
        const QString number = QString::number(mm);
        sheet.labels.push_back({QRectF(left + at - numberWidth / 2.0,
                                       top - length - gap - numberHeight, numberWidth,
                                       numberHeight),
                                number, Qt::AlignHCenter | Qt::AlignBottom, kScaleFontSize});
        sheet.labels.push_back({QRectF(left - length - gap - numberWidth,
                                       top + at - numberHeight / 2.0, numberWidth, numberHeight),
                                number, Qt::AlignRight | Qt::AlignVCenter, kScaleFontSize});
    }

    const double textLeft = mmToPt(kPageMarginMm);
    const double textWidth = width - 2.0 * textLeft;
    sheet.labels.push_back(
        {QRectF(textLeft, top - mmToPt(kScaleRoomMm + kTitleMm), textWidth, mmToPt(kTitleMm)),
         Tr::tr("Calibration page: %1 × %1 mm").arg(sideMm), Qt::AlignCenter, kTitleFontSize});
    sheet.labels.push_back(
        {QRectF(textLeft, square.bottom() + mmToPt(6.0), textWidth, mmToPt(kTextMm - 6.0)),
         Tr::tr("Measure the square with a ruler:\n"
            "each side must be exactly %1 mm.\n"
            "If it is smaller, the printer scales pages:\n"
            "choose actual size or 100 % in the print\n"
            "dialog instead of fit to page.")
             .arg(sideMm),
         Qt::AlignHCenter | Qt::AlignTop, kTextFontSize});
    layout.sheets.push_back(std::move(sheet));
    return layout;
}

} // namespace bb::core
