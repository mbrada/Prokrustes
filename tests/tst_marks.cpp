// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/marks.h"

#include <QTest>

#include <algorithm>

using namespace pk::core;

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
    void marksStartPastTheBleed();
    void registrationMarksBesideEachEdge();
    void cutMarksShowEachCutOnce();
    void cutLinesCrossTheArea();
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

void TestMarks::marksStartPastTheBleed()
{
    const QMarginsF bleed(9, 9, 0, 0); // left and top only
    const std::vector<QLineF> lines = cropMarks(kTrim, uniformRoom(50.0), bleed);
    QCOMPARE(lines.size(), size_t(8));
    const double near = 9.0 + kCropMarkOffset;
    QVERIFY(hasLine(lines, QLineF(100.0 - near - kCropMarkLength, 100.0, 100.0 - near, 100.0)));
    // No bleed on the right: the usual gap.
    QVERIFY(hasLine(lines, QLineF(300.0 + kCropMarkOffset, 100.0,
                                  300.0 + kCropMarkOffset + kCropMarkLength, 100.0)));

    // The bleed eats into the room: 12 pt beside the trim leaves no space for a mark.
    QMarginsF room = uniformRoom(50.0);
    room.setLeft(12.0);
    QCOMPARE(cropMarks(kTrim, room, QMarginsF(9, 9, 9, 9)).size(), size_t(6));
}

void TestMarks::registrationMarksBesideEachEdge()
{
    const std::vector<QPointF> marks = registrationMarks(kTrim, uniformRoom(50.0));
    QCOMPARE(marks.size(), size_t(4));
    const double centre = kCropMarkOffset + kRegistrationMarkRadius;
    QVERIFY(std::find(marks.begin(), marks.end(), QPointF(100.0 - centre, 250.0)) != marks.end());
    QVERIFY(std::find(marks.begin(), marks.end(), QPointF(200.0, 400.0 + centre)) != marks.end());

    // Past a 9 pt bleed, a 20 pt margin is too narrow for a whole mark.
    const std::vector<QPointF> tight =
        registrationMarks(kTrim, QMarginsF(20, 50, 50, 50), QMarginsF(9, 9, 9, 9));
    QCOMPARE(tight.size(), size_t(3));
    for (const QPointF &p : tight)
        QVERIFY(p.x() > kTrim.left());
}

void TestMarks::cutMarksShowEachCutOnce()
{
    // Three cuts down a 200 x 100 pt block, two across it.
    const QRectF block(100, 100, 200, 100);
    const double room = 50.0;
    const std::vector<QLineF> marks = cutMarks({100, 200, 300}, {100, 200}, block,
                                               QMarginsF(room, room, room, room));
    QCOMPARE(marks.size(), size_t(3 * 2 + 2 * 2));
    const double start = kCropMarkOffset;
    const double end = kCropMarkOffset + kCropMarkLength;
    // Beside the block for each y, then above and below it for each x.
    QCOMPARE(marks[0], QLineF(100 - end, 100, 100 - start, 100));
    QCOMPARE(marks[3], QLineF(300 + start, 200, 300 + end, 200));
    QCOMPARE(marks[5], QLineF(200, 100 - end, 200, 100 - start));
    QCOMPARE(marks[9], QLineF(300, 200 + start, 300, 200 + end));

    // The block's own edges give the marks of cropMarks().
    const QMarginsF bleed(3, 4, 5, 6);
    QCOMPARE(cutMarks({100, 300}, {100, 200}, block, QMarginsF(room, room, room, room), bleed),
             cropMarks(block, QMarginsF(room, room, room, room), bleed));
}

void TestMarks::cutLinesCrossTheArea()
{
    const QRectF area(10, 20, 100, 50);
    const std::vector<QLineF> lines = cutLines({30, 60}, {40}, area);
    QCOMPARE(lines.size(), size_t(3));
    QCOMPARE(lines[0], QLineF(30, 20, 30, 70));
    QCOMPARE(lines[1], QLineF(60, 20, 60, 70));
    QCOMPARE(lines[2], QLineF(10, 40, 110, 40));
}

QTEST_MAIN(TestMarks)
#include "tst_marks.moc"
