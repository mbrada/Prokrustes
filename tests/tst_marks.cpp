// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/marks.h"

#include <QTest>

#include <algorithm>

using namespace bb::core;

namespace {

constexpr double kTolerance = 1e-9;

const QRectF kTrim(100.0, 100.0, 200.0, 300.0);

QMarginsF uniformRoom(double room)
{
    return {room, room, room, room};
}

bool hasLine(const std::vector<QLineF> &lines, const QLineF &wanted)
{
    return std::any_of(lines.begin(), lines.end(), [&](const QLineF &line) {
        return QLineF(line.p1(), wanted.p1()).length() < kTolerance
               && QLineF(line.p2(), wanted.p2()).length() < kTolerance;
    });
}

} // namespace

class TestMarks : public QObject
{
    Q_OBJECT

private slots:
    void twoMarksAtEveryCorner();
    void marksStayOffTheTrim();
    void marksShrinkToTheRoom();
    void sideWithoutRoomHasNoMarks();
};

void TestMarks::twoMarksAtEveryCorner()
{
    const std::vector<QLineF> lines = cropMarks(kTrim, uniformRoom(50.0));
    QCOMPARE(lines.size(), size_t(8));

    const double near = kCropMarkOffset;
    const double far = kCropMarkOffset + kCropMarkLength;
    // Top-left corner: one mark in line with the top edge, one with the left edge.
    QVERIFY(hasLine(lines, QLineF(100.0 - far, 100.0, 100.0 - near, 100.0)));
    QVERIFY(hasLine(lines, QLineF(100.0, 100.0 - far, 100.0, 100.0 - near)));
    // Bottom-right corner.
    QVERIFY(hasLine(lines, QLineF(300.0 + near, 400.0, 300.0 + far, 400.0)));
    QVERIFY(hasLine(lines, QLineF(300.0, 400.0 + near, 300.0, 400.0 + far)));
}

void TestMarks::marksStayOffTheTrim()
{
    for (const QLineF &line : cropMarks(kTrim, uniformRoom(50.0))) {
        QVERIFY(line.dx() == 0.0 || line.dy() == 0.0);
        QCOMPARE(line.length(), kCropMarkLength);
        // Every point of a mark is at least the offset away from the trim rectangle.
        for (const QPointF &p : {line.p1(), line.p2()}) {
            const double dx = std::max({kTrim.left() - p.x(), p.x() - kTrim.right(), 0.0});
            const double dy = std::max({kTrim.top() - p.y(), p.y() - kTrim.bottom(), 0.0});
            QVERIFY(std::max(dx, dy) >= kCropMarkOffset - kTolerance);
        }
    }
}

void TestMarks::marksShrinkToTheRoom()
{
    QMarginsF room = uniformRoom(50.0);
    room.setLeft(kCropMarkOffset + 2.0);
    const std::vector<QLineF> lines = cropMarks(kTrim, room);
    QCOMPARE(lines.size(), size_t(8));
    QVERIFY(hasLine(lines, QLineF(100.0 - kCropMarkOffset - 2.0, 100.0,
                                  100.0 - kCropMarkOffset, 100.0)));
}

void TestMarks::sideWithoutRoomHasNoMarks()
{
    QMarginsF room = uniformRoom(50.0);
    room.setLeft(kCropMarkOffset);
    const std::vector<QLineF> lines = cropMarks(kTrim, room);
    QCOMPARE(lines.size(), size_t(6));
    for (const QLineF &line : lines)
        QVERIFY(std::min(line.x1(), line.x2()) >= kTrim.left() - kTolerance);

    QVERIFY(cropMarks(kTrim, QMarginsF()).empty());
}

QTEST_MAIN(TestMarks)
#include "tst_marks.moc"
