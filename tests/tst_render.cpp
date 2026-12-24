// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/duplex.h"
#include "core/paper.h"
#include "core/photo.h"
#include "core/poster.h"
#include "core/units.h"
#include "render/pdf_boxes.h"
#include "render/sheet_renderer.h"
#include "render/tones.h"

#include <QFile>
#include <QFontDatabase>
#include <QPainter>
#include <QPrinter>
#include <QRegularExpression>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <vector>

using namespace pk;
using core::mmToPt;

namespace {

// Raster tests render at 4 px per point, so 0.25 pt marks are a full pixel wide.
constexpr double kPixelsPerPoint = 4.0;

core::PosterPlan planOnA4(double widthMm, double heightMm)
{
    core::PosterSpec spec;
    spec.posterSize = QSizeF(mmToPt(widthMm), mmToPt(heightMm));
    spec.paperSize = core::findPaperFormat(u"A4")->sizePt();
    const double margin = mmToPt(10.0);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.overlap = mmToPt(10.0);
    spec.orientation = core::OrientationMode::Portrait;
    return core::planPoster(spec);
}

QImage solidImage(QColor color)
{
    QImage image(200, 200, QImage::Format_RGB32);
    image.fill(color);
    return image;
}

QImage renderSheet(const core::Sheet &sheet, const QImage &image)
{
    QImage page((sheet.size * kPixelsPerPoint).toSize(), QImage::Format_RGB32);
    page.fill(Qt::white);
    QPainter painter(&page);
    painter.scale(kPixelsPerPoint, kPixelsPerPoint);
    render::paintSheet(painter, sheet, render::singleImage(image));
    return page;
}

// The first sheet of the poster plan.
QImage renderSheet(const core::PosterPlan &plan, const QImage &image,
                   const core::MarkOptions &marks = {})
{
    return renderSheet(core::posterLayout(plan, marks).sheets.front(), image);
}

// Left half red, right half blue.
QImage splitImage(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(Qt::red);
    QPainter(&image).fillRect(width / 2, 0, width - width / 2, height, Qt::blue);
    return image;
}

QPoint toPixel(QPointF points)
{
    return (points * kPixelsPerPoint).toPoint();
}

// True when any pixel in the area (given in points) is clearly dark.
bool hasInk(const QImage &sheet, const QRectF &areaPt)
{
    const QRect area = QRectF(areaPt.topLeft() * kPixelsPerPoint,
                              areaPt.size() * kPixelsPerPoint).toAlignedRect();
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x) {
            if (qGray(sheet.pixel(x, y)) < 160)
                return true;
        }
    }
    return false;
}

int pdfPageCount(const QByteArray &pdf)
{
    static const QRegularExpression page(QStringLiteral(R"(/Type\s*/Page[^s])"));
    return static_cast<int>(QString::fromLatin1(pdf).count(page));
}

// A box of every page, in the order the pages appear in the file, as PDF writes it:
// lower-left and upper-right corners, y up.
QList<QRectF> pdfBoxes(const QByteArray &pdf, const QString &name)
{
    const QString number = QStringLiteral(R"(\s*(-?[\d.]+))");
    const QRegularExpression box(u'/' + name + QStringLiteral(R"(\s*\[)") + number + number
                                 + number + number + QStringLiteral(R"(\s*\])"));
    QList<QRectF> boxes;
    for (const QRegularExpressionMatch &m : box.globalMatch(QString::fromLatin1(pdf))) {
        boxes << QRectF(QPointF(m.captured(1).toDouble(), m.captured(2).toDouble()),
                        QPointF(m.captured(3).toDouble(), m.captured(4).toDouble()));
    }
    return boxes;
}

// Page sizes in the order the pages appear in the file.
QList<QSizeF> pdfMediaBoxes(const QByteArray &pdf)
{
    QList<QSizeF> sizes;
    for (const QRectF &box : pdfBoxes(pdf, QStringLiteral("MediaBox")))
        sizes << box.size();
    return sizes;
}

QSizeF pdfMediaBox(const QByteArray &pdf)
{
    return pdfMediaBoxes(pdf).value(0);
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class TestRender : public QObject
{
    Q_OBJECT

private slots:
    void paintsImageInsideMargins();
    void drawsCropMarksOnlyWhenAsked();
    void sourceIsShareOfAnyResolution();
    void drawsTurnedPlacements_data();
    void drawsTurnedPlacements();
    void drawsIntoTheBleed();
    void drawsStraightenedPlacements();
    void straightenedImageIsDrawnTheSameWay();
    void drawsMirroredPlacements_data();
    void drawsMirroredPlacements();
    void mirroringMirrorsTheStraightenedPicture();
    void tonesChangeThePixels();
    void saturationChangesTheColours();
    void drawsCutLines();
    void fitsLabelsIntoTheirBoxes();
    void putsPaperBehindLabelsOnPictures();
    void drawsTextOverPictures();
    void drawsFields();
    void findsMissingFonts();
    void drawsPartsOfPictures();
    void drawsRegistrationMarks();
    void exportsOnePagePerSheet();
    void pageSizeFollowsEachSheet();
    void printerPathMatchesPdfExport();
    void writesExactPageBoxes();
    void drawsMarksInTheirColours();
    void exportsPdfX4();
    void asksViewersToPrintBothSides();
    void failsWhenImageIsMissing();
    void rejectsEmptyLayout();

private:
    QTemporaryDir m_dir;
};

void TestRender::paintsImageInsideMargins()
{
    const core::PosterPlan plan = planOnA4(100.0, 100.0);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    const QImage sheet = renderSheet(plan, solidImage(Qt::red));

    const QRectF target = plan.tiles.front().target;
    QCOMPARE(QColor(sheet.pixel(toPixel(target.center()))), QColor(Qt::red));
    QCOMPARE(QColor(sheet.pixel(toPixel(QPointF(5.0, 5.0)))), QColor(Qt::white));
    // Right of the 100 mm image, inside the printable area: still paper.
    const QPointF beside(target.right() + mmToPt(20.0), target.center().y());
    QCOMPARE(QColor(sheet.pixel(toPixel(beside))), QColor(Qt::white));
}

void TestRender::drawsCropMarksOnlyWhenAsked()
{
    const core::PosterPlan plan = planOnA4(100.0, 100.0);
    const QRectF target = plan.tiles.front().target;
    // The horizontal mark left of the top-left corner: 1.5 to 6.5 mm out, on the edge line.
    const QRectF markArea(target.left() - mmToPt(5.0), target.top() - 1.0, mmToPt(2.0), 2.0);

    QVERIFY(hasInk(renderSheet(plan, solidImage(Qt::white)), markArea));

    core::MarkOptions noMarks;
    noMarks.cropMarks = false;
    QVERIFY(!hasInk(renderSheet(plan, solidImage(Qt::white), noMarks), markArea));
}

void TestRender::sourceIsShareOfAnyResolution()
{
    // 2 x 1 sheets: the second shows the right, blue part of the image. A small preview
    // copy must give the same picture as the full image.
    const core::PosterPlan plan = planOnA4(300.0, 150.0);
    QCOMPARE(plan.columns, 2);
    const core::Layout layout = core::posterLayout(plan);
    const core::Sheet &second = layout.sheets[1];
    const QPoint centre = toPixel(second.placements.front().trim.center());
    for (const QImage &image : {splitImage(3000, 1500), splitImage(60, 30)}) {
        const QImage page = renderSheet(second, image);
        QCOMPARE(QColor(page.pixel(centre)), QColor(Qt::blue));
    }
}

void TestRender::drawsTurnedPlacements_data()
{
    QTest::addColumn<int>("turns");
    QTest::addColumn<QColor>("top");
    QTest::addColumn<QColor>("left");

    // splitImage() is red on the left, blue on the right.
    QTest::newRow("upright") << 0 << QColor(Qt::red) << QColor(Qt::red);
    QTest::newRow("clockwise") << 1 << QColor(Qt::red) << QColor(Qt::red);
    QTest::newRow("half") << 2 << QColor(Qt::blue) << QColor(Qt::blue);
    QTest::newRow("anticlockwise") << 3 << QColor(Qt::blue) << QColor(Qt::blue);
}

void TestRender::drawsTurnedPlacements()
{
    QFETCH(int, turns);
    QFETCH(QColor, top);
    QFETCH(QColor, left);

    // A 2:1 image turned an odd number of times is 1:2 on the sheet.
    const QSizeF size = turns % 2 ? QSizeF(100, 200) : QSizeF(200, 100);
    core::Sheet sheet;
    sheet.size = QSizeF(300, 300);
    sheet.placements.push_back({0, QRectF(0, 0, 1, 1), QRectF(QPointF(50, 50), size), {}, turns});
    const QImage page = renderSheet(sheet, splitImage(200, 100));

    const QRectF trim = sheet.placements.front().trim;
    if (turns % 2) {
        // Turned clockwise, the left (red) half is on top; anticlockwise, at the bottom.
        QCOMPARE(QColor(page.pixel(toPixel(QPointF(trim.center().x(), trim.top() + 20)))), top);
        const QPointF bottom(trim.center().x(), trim.bottom() - 20);
        QCOMPARE(QColor(page.pixel(toPixel(bottom))),
                 top == QColor(Qt::red) ? QColor(Qt::blue) : QColor(Qt::red));
    } else {
        QCOMPARE(QColor(page.pixel(toPixel(QPointF(trim.left() + 20, trim.center().y())))), left);
    }
    // Nothing outside the trim.
    QCOMPARE(QColor(page.pixel(toPixel(QPointF(trim.right() + 5, trim.center().y())))),
             QColor(Qt::white));
    QCOMPARE(QColor(page.pixel(toPixel(QPointF(trim.center().x(), trim.bottom() + 5)))),
             QColor(Qt::white));
}

namespace {

// 300 x 200 px in quarters: red at the top left, green at the top right, blue at the
// bottom left and yellow at the bottom right.
QImage quarters()
{
    QImage image(300, 200, QImage::Format_RGB32);
    QPainter painter(&image);
    painter.fillRect(0, 0, 150, 100, Qt::red);
    painter.fillRect(150, 0, 150, 100, Qt::green);
    painter.fillRect(0, 100, 150, 100, Qt::blue);
    painter.fillRect(150, 100, 150, 100, Qt::yellow);
    return image;
}

} // namespace

// Straightened clockwise, the picture fills its frame to the corners, and the line
// between the quarters leans: right at the top, left at the bottom.
void TestRender::drawsStraightenedPlacements()
{
    core::Sheet sheet;
    sheet.size = QSizeF(300, 200);
    core::Placement placement;
    placement.source = QRectF(0.0, 0.0, 1.0, 1.0);
    placement.trim = QRectF(0, 0, 300, 200);
    placement.straighten = 10.0;
    sheet.placements.push_back(placement);
    QImage out(300, 200, QImage::Format_RGB32);
    out.fill(Qt::white);
    QPainter painter(&out);
    QVERIFY(render::paintSheet(painter, sheet, render::singleImage(quarters())));
    painter.end();

    for (const QPoint corner : {QPoint(0, 0), QPoint(299, 0), QPoint(0, 199), QPoint(299, 199)})
        QVERIFY2(out.pixel(corner) != qRgb(255, 255, 255), qPrintable(QStringLiteral("%1, %2")
                                                                       .arg(corner.x())
                                                                       .arg(corner.y())));
    QCOMPARE(out.pixel(5, 5), qRgb(255, 0, 0));
    QCOMPARE(out.pixel(294, 194), qRgb(255, 255, 0));
    QCOMPARE(out.pixel(155, 5), qRgb(255, 0, 0));
    QCOMPARE(out.pixel(145, 194), qRgb(255, 255, 0));
}

void TestRender::straightenedImageIsDrawnTheSameWay()
{
    const QImage image = quarters();
    QCOMPARE(render::straightenedImage(image, 0.0).cacheKey(), image.cacheKey());
    const QImage straightened = render::straightenedImage(image, 10.0);
    const QSizeF size = core::straightenedSize(QSizeF(image.size()), 10.0);
    QCOMPARE(straightened.size(), QSize(qRound(size.width()), qRound(size.height())));
    QCOMPARE(straightened.pixel(3, 3), qRgb(255, 0, 0));
    QCOMPARE(straightened.pixel(straightened.width() / 2 + 5, 3), qRgb(255, 0, 0));
}

void TestRender::drawsMirroredPlacements_data()
{
    QTest::addColumn<core::Mirror>("mirror");
    QTest::addColumn<int>("turns");
    QTest::addColumn<QList<QColor>>("corners"); // top left, top right, bottom left, bottom right
    const QColor red(Qt::red);
    const QColor green(Qt::green);
    const QColor blue(Qt::blue);
    const QColor yellow(Qt::yellow);
    QTest::newRow("horizontal") << core::Mirror{true, false} << 0
                                << QList<QColor>{green, red, yellow, blue};
    QTest::newRow("vertical") << core::Mirror{false, true} << 0
                              << QList<QColor>{blue, yellow, red, green};
    QTest::newRow("both") << core::Mirror{true, true} << 0
                          << QList<QColor>{yellow, blue, green, red};
    // Mirrored first, then turned clockwise: the bottom left comes to the top left.
    QTest::newRow("horizontal, turned") << core::Mirror{true, false} << 1
                                        << QList<QColor>{yellow, green, blue, red};
    QTest::newRow("vertical, turned back") << core::Mirror{false, true} << 3
                                           << QList<QColor>{yellow, green, blue, red};
}

void TestRender::drawsMirroredPlacements()
{
    QFETCH(core::Mirror, mirror);
    QFETCH(int, turns);
    QFETCH(QList<QColor>, corners);
    const auto check = [&](const QImage &image, const QRectF &area) {
        const QPointF points[] = {area.topLeft() + QPointF(20, 20),
                                  area.topRight() + QPointF(-20, 20),
                                  area.bottomLeft() + QPointF(20, -20),
                                  area.bottomRight() + QPointF(-20, -20)};
        for (int i = 0; i < 4; ++i)
            QCOMPARE(QColor(image.pixel(points[i].toPoint())), corners[i]);
    };
    const QSizeF size = core::turnedSize(QSizeF(300, 200), turns);
    const QImage image = render::turnedImage(quarters(), turns, mirror);
    QCOMPARE(QSizeF(image.size()), size);
    check(image, QRectF(QPointF(), size));

    core::Sheet sheet;
    sheet.size = QSizeF(400, 400);
    core::Placement placement;
    placement.source = QRectF(0.0, 0.0, 1.0, 1.0);
    placement.trim = QRectF(QPointF(50, 50), size);
    placement.quarterTurns = turns;
    placement.mirror = mirror;
    sheet.placements.push_back(placement);
    QImage out(400, 400, QImage::Format_RGB32);
    out.fill(Qt::white);
    QPainter painter(&out);
    QVERIFY(render::paintSheet(painter, sheet, render::singleImage(quarters())));
    painter.end();
    check(out, placement.trim);
    QCOMPARE(out.pixel(45, 60), qRgb(255, 255, 255));
    QCOMPARE(out.pixel(placement.trim.bottomRight().toPoint() + QPoint(5, 5)),
             qRgb(255, 255, 255));
}

void TestRender::mirroringMirrorsTheStraightenedPicture()
{
    const auto draw = [](const core::Mirror &mirror) {
        core::Sheet sheet;
        sheet.size = QSizeF(300, 200);
        core::Placement placement;
        placement.source = QRectF(0.0, 0.0, 1.0, 1.0);
        placement.trim = QRectF(0, 0, 300, 200);
        placement.straighten = 10.0;
        placement.mirror = mirror;
        sheet.placements.push_back(placement);
        QImage out(300, 200, QImage::Format_RGB32);
        out.fill(Qt::white);
        QPainter painter(&out);
        render::paintSheet(painter, sheet, render::singleImage(quarters()));
        return out;
    };
    const QImage plain = draw({});
    const QImage across = draw({true, false});
    for (const QPoint point : {QPoint(5, 5), QPoint(155, 5), QPoint(145, 194), QPoint(294, 194),
                               QPoint(20, 120), QPoint(280, 80)})
        QCOMPARE(across.pixel(299 - point.x(), point.y()), plain.pixel(point));
}

void TestRender::tonesChangeThePixels()
{
    QImage rgb(2, 1, QImage::Format_RGB32);
    rgb.setPixel(0, 0, qRgb(64, 128, 192));
    rgb.setPixel(1, 0, qRgb(0, 0, 0));
    QCOMPARE(render::withTones(rgb, {}).cacheKey(), rgb.cacheKey());
    QCOMPARE(render::withTones(rgb, {100, 0, 1.0}).pixel(0, 0), qRgb(255, 255, 255));
    const QImage gamma = render::withTones(rgb, {0, 0, 2.0});
    QCOMPARE(gamma.pixel(0, 0), qRgb(128, 181, 221));
    QCOMPARE(gamma.pixel(1, 0), qRgb(0, 0, 0));

    // The alpha stays as it is.
    QImage alpha(1, 1, QImage::Format_ARGB32);
    alpha.setPixel(0, 0, qRgba(100, 100, 100, 77));
    const QImage darker = render::withTones(alpha, {-100, 0, 1.0});
    QCOMPARE(qAlpha(darker.pixel(0, 0)), 77);
    QCOMPARE(qRed(darker.pixel(0, 0)), 0);

    // Grey stays grey; CMYK changes in the light its inks leave, so white has no ink.
    QImage grey(1, 1, QImage::Format_Grayscale8);
    grey.fill(QColor(100, 100, 100));
    const QImage black = render::withTones(grey, {-100, 0, 1.0});
    QCOMPARE(black.format(), QImage::Format_Grayscale8);
    QCOMPARE(qGray(black.pixel(0, 0)), 0);
    QImage cmyk(1, 1, QImage::Format_CMYK8888);
    cmyk.fill(QColor::fromCmyk(50, 100, 150, 200));
    const QImage paper = render::withTones(cmyk, {100, 0, 1.0});
    QCOMPARE(paper.format(), QImage::Format_CMYK8888);
    for (int i = 0; i < 4; ++i)
        QCOMPARE(int(paper.constScanLine(0)[i]), 0);
}

void TestRender::saturationChangesTheColours()
{
    // -100 makes each colour its grey (Rec. 709); greys stay.
    QImage rgb(2, 1, QImage::Format_RGB32);
    rgb.setPixel(0, 0, qRgb(255, 0, 0));
    rgb.setPixel(1, 0, qRgb(90, 90, 90));
    const QImage grey = render::withTones(rgb, {0, 0, 1.0, -100});
    QCOMPARE(grey.pixel(0, 0), qRgb(54, 54, 54));
    QCOMPARE(grey.pixel(1, 0), qRgb(90, 90, 90));

    // 100 doubles the distance from the grey, here 125.
    QImage muted(1, 1, QImage::Format_RGB32);
    muted.setPixel(0, 0, qRgb(150, 120, 100));
    QCOMPARE(render::withTones(muted, {0, 0, 1.0, 100}).pixel(0, 0), qRgb(175, 115, 75));
    // The levels change first: all white has no colour left to saturate.
    QCOMPARE(render::withTones(muted, {100, 0, 1.0, 100}).pixel(0, 0), qRgb(255, 255, 255));

    // The alpha stays as it is.
    QImage alpha(1, 1, QImage::Format_ARGB32);
    alpha.setPixel(0, 0, qRgba(200, 100, 50, 77));
    const QImage faded = render::withTones(alpha, {0, 0, 1.0, -100});
    QCOMPARE(faded.pixel(0, 0), qRgba(118, 118, 118, 77));

    // A grey picture has no colour to saturate and comes back as it is.
    QImage greyscale(1, 1, QImage::Format_Grayscale8);
    greyscale.fill(QColor(100, 100, 100));
    QCOMPARE(render::withTones(greyscale, {0, 0, 1.0, 50}).cacheKey(), greyscale.cacheKey());

    // CMYK mixes its cyan, magenta and yellow and keeps its black.
    QImage cmyk(1, 1, QImage::Format_CMYK8888);
    const std::uint8_t inks[4] = {200, 40, 0, 30};
    std::copy(std::begin(inks), std::end(inks), cmyk.scanLine(0));
    const QImage flat = render::withTones(cmyk, {0, 0, 1.0, -100});
    QCOMPARE(flat.format(), QImage::Format_CMYK8888);
    const std::uint8_t *flatInks = flat.constScanLine(0);
    for (int i = 0; i < 3; ++i)
        QCOMPARE(int(flatInks[i]), 71);
    QCOMPARE(int(flatInks[3]), 30);
}

void TestRender::drawsIntoTheBleed()
{
    core::Sheet sheet;
    sheet.size = QSizeF(300, 300);
    sheet.placements.push_back({0, QRectF(0, 0, 1, 1), QRectF(100, 100, 100, 100),
                                QMarginsF(10, 10, 10, 10), 0});
    const QImage page = renderSheet(sheet, solidImage(Qt::red));
    QCOMPARE(QColor(page.pixel(toPixel(QPointF(95, 150)))), QColor(Qt::red));
    QCOMPARE(QColor(page.pixel(toPixel(QPointF(85, 150)))), QColor(Qt::white));
}

void TestRender::drawsCutLines()
{
    core::Sheet sheet;
    sheet.size = QSizeF(300, 300);
    sheet.placements.push_back({0, QRectF(0, 0, 1, 1), QRectF(50, 50, 200, 200), {}, 0});
    sheet.cutLines = {QLineF(150, 40, 150, 260)};
    const QImage page = renderSheet(sheet, solidImage(Qt::yellow));
    QVERIFY(hasInk(page, QRectF(149.5, 100, 1, 1))); // over the picture
    QVERIFY(hasInk(page, QRectF(149.5, 45, 1, 1)));  // and past it
    QVERIFY(!hasInk(page, QRectF(140, 100, 5, 5)));
}

void TestRender::fitsLabelsIntoTheirBoxes()
{
    core::Sheet sheet;
    sheet.size = QSizeF(300, 300);
    // A long line in a narrow box loses its middle and stays inside the box.
    sheet.labels.push_back({QRectF(100, 50, 60, 20), QStringLiteral("a-very-long-file-name-"
                                                                   "that-will-never-fit.jpg")});
    // Left and right alignment, larger text.
    sheet.labels.push_back({QRectF(20, 200, 260, 20), QStringLiteral("Left"),
                            Qt::AlignLeft | Qt::AlignVCenter, 12.0});
    sheet.labels.push_back({QRectF(20, 250, 260, 20), QStringLiteral("Right"),
                            Qt::AlignRight | Qt::AlignVCenter, 12.0});
    const QImage page = renderSheet(sheet, QImage());
    QVERIFY(hasInk(page, QRectF(100, 50, 60, 20)));
    QVERIFY(!hasInk(page, QRectF(60, 50, 39, 20)));
    QVERIFY(!hasInk(page, QRectF(161, 50, 60, 20)));
    QVERIFY(hasInk(page, QRectF(20, 200, 15, 20)));
    QVERIFY(!hasInk(page, QRectF(200, 200, 80, 20)));
    QVERIFY(hasInk(page, QRectF(265, 250, 15, 20)));
    QVERIFY(!hasInk(page, QRectF(20, 250, 80, 20)));
}

void TestRender::putsPaperBehindLabelsOnPictures()
{
    core::Sheet sheet;
    sheet.size = QSizeF(300, 300);
    sheet.placements.push_back({0, QRectF(0, 0, 1, 1), QRectF(0, 0, 300, 300), {}, 0});
    core::SheetLabel name{QRectF(100, 100, 100, 100), QStringLiteral("B3")};
    name.fontSize = 20.0;
    name.onPicture = true;
    sheet.labels.push_back(name);
    core::SheetLabel plain{QRectF(100, 230, 100, 40), QStringLiteral("B3")};
    plain.fontSize = 20.0;
    sheet.labels.push_back(plain);
    const QImage page = renderSheet(sheet, solidImage(Qt::darkBlue));
    // The share of white round the middle of a label.
    const auto whiteShare = [&](QPointF centre) {
        const QRect area = QRectF((centre - QPointF(15, 10)) * kPixelsPerPoint,
                                  QSizeF(30, 20) * kPixelsPerPoint)
                               .toRect();
        int white = 0;
        for (int y = area.top(); y <= area.bottom(); ++y) {
            for (int x = area.left(); x <= area.right(); ++x)
                white += qGray(page.pixel(x, y)) > 240 ? 1 : 0;
        }
        return double(white) / (area.width() * area.height());
    };
    // Paper behind the text over the picture; a plain label has none.
    QVERIFY2(whiteShare(QPointF(150, 150)) > 0.4, qPrintable(QString::number(whiteShare(QPointF(150, 150)))));
    QCOMPARE(whiteShare(QPointF(150, 250)), 0.0);
    QCOMPARE(whiteShare(QPointF(40, 40)), 0.0); // the picture elsewhere
}

namespace {

// The rectangle, in points, of the pixels more than 60 levels of gray away from `paper`.
QRectF inkBounds(const QImage &page, int paper = 255)
{
    QRect bounds;
    for (int y = 0; y < page.height(); ++y) {
        for (int x = 0; x < page.width(); ++x) {
            if (std::abs(qGray(page.pixel(x, y)) - paper) > 60)
                bounds |= QRect(x, y, 1, 1);
        }
    }
    return QRectF(QPointF(bounds.topLeft()) / kPixelsPerPoint,
                  QSizeF(bounds.size()) / kPixelsPerPoint);
}

} // namespace

// What the text looks like depends on the fonts at hand, so this checks what holds for
// any of them.
void TestRender::drawsPartsOfPictures()
{
    QImage picture(400, 300, QImage::Format_RGB32);
    for (int y = 0; y < picture.height(); ++y) {
        for (int x = 0; x < picture.width(); ++x)
            picture.setPixel(x, y, qRgb(x * 255 / 399, y * 255 / 299, (x + y) * 255 / 698));
    }
    core::Sheet sheet;
    sheet.size = QSizeF(300, 300);
    sheet.placements.push_back({0, QRectF(0.25, 0.3, 0.5, 0.4), QRectF(20, 20, 120, 72), {}, 0});
    sheet.placements.push_back({0, QRectF(0.3, 0.35, 0.4, 0.3), QRectF(160, 20, 72, 120), {}, 1});
    const auto render = [&](const render::PartSource &parts) {
        QImage page((sheet.size * kPixelsPerPoint).toSize(), QImage::Format_RGB32);
        page.fill(Qt::white);
        QPainter painter(&page);
        painter.scale(kPixelsPerPoint, kPixelsPerPoint);
        const bool complete = render::paintSheet(painter, sheet, parts);
        return complete ? page : QImage();
    };
    const QImage fromWhole = render(render::wholePictures(render::singleImage(picture)));
    QVERIFY(!fromWhole.isNull());

    // A part with a few pixels around what the placements show: the same sheet.
    const QRect region(92, 82, 216, 136);
    const QRectF share(0.23, 82 / 300.0, 0.54, 136 / 300.0);
    const QImage fromPart = render([&](const core::Placement &) {
        return render::PicturePart{picture.copy(region), share};
    });
    QVERIFY(!fromPart.isNull());
    int largest = 0;
    for (int y = 0; y < fromWhole.height(); ++y) {
        for (int x = 0; x < fromWhole.width(); ++x) {
            const QRgb one = fromWhole.pixel(x, y);
            const QRgb other = fromPart.pixel(x, y);
            largest = std::max({largest, std::abs(qRed(one) - qRed(other)),
                                std::abs(qGreen(one) - qGreen(other)),
                                std::abs(qBlue(one) - qBlue(other))});
        }
    }
    QVERIFY2(largest <= 2, qPrintable(QString::number(largest)));
    // At any resolution of its own.
    const QImage fromSmallerPart = render([&](const core::Placement &) {
        return render::PicturePart{picture.copy(region).scaled(108, 68), share};
    });
    const QPoint centre = toPixel(sheet.placements[0].trim.center());
    QVERIFY(std::abs(qRed(fromSmallerPart.pixel(centre)) - qRed(fromWhole.pixel(centre))) <= 4);

    // A part that shows nothing leaves the placement empty.
    QVERIFY(render([](const core::Placement &) {
                return render::PicturePart{QImage(10, 10, QImage::Format_RGB32), QRectF()};
            }).isNull());
}

void TestRender::drawsTextOverPictures()
{
    // As large as its box, but never past the picture.
    core::Sheet sheet;
    sheet.size = QSizeF(300, 300);
    const QRectF trim(50, 50, 200, 100);
    sheet.placements.push_back({0, QRectF(0, 0, 1, 1), trim, {}, 0});
    core::PictureText wide;
    wide.text = QStringLiteral("MMMMMMMMMMMM");
    wide.centre = trim.center();
    wide.size = QSizeF(400, 60);
    wide.clip = trim;
    sheet.texts.push_back(wide);
    QImage page = renderSheet(sheet, solidImage(Qt::white));
    QRectF ink = inkBounds(page);
    QVERIFY(!ink.isEmpty());
    QVERIFY2(trim.adjusted(-0.5, -0.5, 0.5, 0.5).contains(ink),
             qPrintable(QStringLiteral("%1 %2 %3 %4")
                            .arg(ink.x()).arg(ink.y()).arg(ink.width()).arg(ink.height())));
    // Cut off on both sides by the picture's edges.
    QVERIFY(ink.left() < trim.left() + 5 && ink.right() > trim.right() - 5);

    // Turned a quarter, it runs down the picture.
    sheet.placements[0].trim = QRectF(50, 50, 100, 200);
    core::PictureText turned = wide;
    turned.centre = QPointF(100, 150);
    turned.size = QSizeF(180, 40);
    turned.angle = 90.0;
    turned.clip = sheet.placements[0].trim;
    sheet.texts = {turned};
    page = renderSheet(sheet, solidImage(Qt::white));
    ink = inkBounds(page);
    QVERIFY(!ink.isEmpty());
    QVERIFY(ink.height() > 2.0 * ink.width());
    QVERIFY(sheet.placements[0].trim.contains(ink));

    // White at 30 % over black lets the picture show through.
    sheet.placements[0].trim = trim;
    core::PictureText faint = wide;
    faint.size = QSizeF(180, 60);
    faint.ink = core::TextInk::White;
    faint.opacity = 0.3;
    faint.bold = true;
    sheet.texts = {faint};
    page = renderSheet(sheet, solidImage(Qt::black));
    int lightest = 0;
    for (int y = 0; y < page.height(); ++y) {
        for (int x = 0; x < page.width(); ++x) {
            if (trim.adjusted(1, 1, -1, -1).contains(QPointF(x, y) / kPixelsPerPoint))
                lightest = std::max(lightest, qGray(page.pixel(x, y)));
        }
    }
    QVERIFY2(lightest > 30 && lightest < 120, qPrintable(QString::number(lightest)));

    // Black text on the picture brings paper with it.
    core::PictureText caption = wide;
    caption.text = QStringLiteral("B3");
    caption.size = QSizeF(180, 30);
    caption.fontSize = 20.0;
    caption.ink = core::TextInk::BlackOnPaper;
    sheet.texts = {caption};
    page = renderSheet(sheet, solidImage(Qt::black));
    const QRectF paper = inkBounds(page.copy(QRectF(trim.topLeft() * kPixelsPerPoint,
                                                    trim.size() * kPixelsPerPoint)
                                                 .toRect()),
                                   0);
    QVERIFY(paper.width() > 5.0 && paper.height() > 5.0);
    QVERIFY(paper.width() < 150.0);
    const double middle = trim.width() / 2.0;
    QVERIFY(paper.left() < middle && paper.right() > middle);
}

namespace {

// Pixels of `page` close to `colour`.
int pixelsOf(const QImage &page, QColor colour)
{
    int count = 0;
    for (int y = 0; y < page.height(); ++y) {
        for (int x = 0; x < page.width(); ++x) {
            const QColor pixel = page.pixelColor(x, y);
            count += std::abs(pixel.red() - colour.red()) < 40
                             && std::abs(pixel.green() - colour.green()) < 40
                             && std::abs(pixel.blue() - colour.blue()) < 40
                         ? 1
                         : 0;
        }
    }
    return count;
}

} // namespace

void TestRender::drawsFields()
{
    core::Sheet sheet;
    sheet.size = QSizeF(300, 300);
    const QRectF trim(50, 50, 200, 100);
    sheet.placements.push_back({0, QRectF(0, 0, 1, 1), trim, {}, 0});
    const auto box = [](const core::PictureText &text) {
        return QRectF(text.centre - QPointF(text.size.width(), text.size.height()) / 2.0,
                      text.size);
    };

    // In its own colour.
    core::PictureText field;
    field.text = QStringLiteral("MMMM");
    field.centre = QPointF(150, 100);
    field.size = QSizeF(180, 60);
    field.fontSize = 40.0;
    field.fit = core::TextFit::Shrink;
    field.colour = 0xff0000;
    field.alignment = Qt::AlignLeft | Qt::AlignVCenter;
    field.clip = trim;
    sheet.texts = {field};
    QImage page = renderSheet(sheet, solidImage(Qt::white));
    QVERIFY(pixelsOf(page, Qt::red) > 100);

    // A long line shrinks into its box, which it fills across.
    field.text = QStringLiteral("MMMMMMMMMMMMMMMMMMMMMMMM");
    field.size = QSizeF(100, 30);
    field.colour = 0x000000;
    sheet.texts = {field};
    page = renderSheet(sheet, solidImage(Qt::white));
    QRectF ink = inkBounds(page);
    QVERIFY2(box(field).adjusted(-1, -1, 1, 1).contains(ink),
             qPrintable(QStringLiteral("%1 %2 %3 %4")
                            .arg(ink.x()).arg(ink.y()).arg(ink.width()).arg(ink.height())));
    QVERIFY(ink.width() > 80.0);
    const double shrunk = ink.height();

    // Clipped, it keeps its size and is cut off at the box.
    field.fit = core::TextFit::Clip;
    sheet.texts = {field};
    page = renderSheet(sheet, solidImage(Qt::white));
    ink = inkBounds(page);
    QVERIFY(box(field).adjusted(-0.5, -0.5, 0.5, 0.5).contains(ink));
    QVERIFY(ink.height() > shrunk);
    // In a box three times as wide the same text starts where it did and runs past the
    // narrow box's edge. (Where the narrow box cuts it depends on the font: its edge may fall
    // between two letters.)
    core::PictureText wide = field;
    wide.size.setWidth(3.0 * field.size.width());
    wide.centre.rx() += field.size.width();
    sheet.texts = {wide};
    const QRectF wideInk = inkBounds(renderSheet(sheet, solidImage(Qt::white)));
    QVERIFY2(std::abs(wideInk.left() - ink.left()) < 1.0
                 && wideInk.right() > box(field).right() + 20.0,
             qPrintable(QStringLiteral("%1 %2, wide %3 %4, box right %5")
                            .arg(ink.left()).arg(ink.right())
                            .arg(wideInk.left()).arg(wideInk.right())
                            .arg(box(field).right())));

    // Words wrap onto lines of their own, and shrink only as far as they must.
    field.text = QStringLiteral("MMM MMM MMM");
    field.size = QSizeF(100, 90);
    field.fontSize = 24.0;
    field.fit = core::TextFit::Wrap;
    sheet.texts = {field};
    page = renderSheet(sheet, solidImage(Qt::white));
    ink = inkBounds(page);
    QVERIFY(box(field).adjusted(-1, -1, 1, 1).contains(ink));
    QVERIFY2(ink.height() > 40.0, qPrintable(QString::number(ink.height())));
    field.fit = core::TextFit::Shrink;
    sheet.texts = {field};
    QVERIFY(inkBounds(renderSheet(sheet, solidImage(Qt::white))).height() < 25.0);

    // Colours go through the output's conversion; black stays ink and white paper.
    field.fit = core::TextFit::Shrink;
    field.colour = 0xff0000;
    render::SheetColours colours;
    colours.ink = Qt::blue;
    colours.convert = [](const QColor &) { return QColor(Qt::green); };
    const auto paint = [&](const core::PictureText &text) {
        core::Sheet one = sheet;
        one.texts = {text};
        QImage image((sheet.size * kPixelsPerPoint).toSize(), QImage::Format_RGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        painter.scale(kPixelsPerPoint, kPixelsPerPoint);
        render::paintSheet(painter, one, render::singleImage(solidImage(Qt::white)), colours);
        return image;
    };
    page = paint(field);
    QVERIFY(pixelsOf(page, Qt::green) > 100);
    QCOMPARE(pixelsOf(page, Qt::red), 0);
    field.colour = 0x000000;
    page = paint(field);
    QVERIFY(pixelsOf(page, Qt::blue) > 100);
    QCOMPARE(pixelsOf(page, Qt::green), 0);
}

void TestRender::findsMissingFonts()
{
    const QString installed = QFontDatabase::families().value(0);
    QVERIFY(!installed.isEmpty());
    core::FieldSettings fields;
    core::TextField field;
    fields.fields = {field, field, field, field};
    fields.fields[1].family = installed;
    fields.fields[2].family = QStringLiteral("Prokrustes Imaginary Sans");
    fields.fields[3].family = QStringLiteral("Prokrustes Imaginary Sans");
    QCOMPARE(render::missingFontFamilies(fields),
             QStringList{QStringLiteral("Prokrustes Imaginary Sans")});
    QVERIFY(render::missingFontFamilies(core::FieldSettings{}).isEmpty());
}

void TestRender::drawsRegistrationMarks()
{
    core::Sheet sheet;
    sheet.size = QSizeF(300, 300);
    sheet.registrationMarks = {QPointF(150, 30)};
    const QImage page = renderSheet(sheet, QImage());
    QVERIFY(hasInk(page, QRectF(149, 22, 2, 16)));   // the vertical bar
    QVERIFY(!hasInk(page, QRectF(130, 10, 5, 5)));    // nothing far off
}

void TestRender::exportsOnePagePerSheet()
{
    const core::PosterPlan plan = planOnA4(300.0, 400.0); // 2 x 2 sheets
    QCOMPARE(plan.sheetCount(), 4);

    const QString path = m_dir.filePath(QStringLiteral("poster.pdf"));
    QString error;
    const render::ImageSource blue = render::singleImage(solidImage(Qt::blue));
    QVERIFY2(render::exportPdf(path, core::posterLayout(plan), blue, {}, &error),
             qPrintable(error));

    const QByteArray pdf = readFile(path);
    QVERIFY(pdf.startsWith("%PDF-"));
    QCOMPARE(pdfPageCount(pdf), 4);
    const QSizeF media = pdfMediaBox(pdf);
    QVERIFY2(qAbs(media.width() - mmToPt(210.0)) < 1.0, qPrintable(QString::number(media.width())));
    QVERIFY2(qAbs(media.height() - mmToPt(297.0)) < 1.0,
             qPrintable(QString::number(media.height())));
}

void TestRender::pageSizeFollowsEachSheet()
{
    // Portrait A4, then landscape A4, then portrait again.
    const QSizeF a4 = core::findPaperFormat(u"A4")->sizePt();
    core::Layout layout;
    for (const QSizeF size : {a4, a4.transposed(), a4}) {
        core::Sheet sheet;
        sheet.size = size;
        const QRectF trim(QPointF(50, 50), size / 2);
        sheet.placements.push_back({0, QRectF(0, 0, 1, 1), trim, {}, 0});
        layout.sheets.push_back(sheet);
    }

    const QString path = m_dir.filePath(QStringLiteral("mixed.pdf"));
    QString error;
    QVERIFY2(
        render::exportPdf(path, layout, render::singleImage(solidImage(Qt::blue)), {}, &error),
        qPrintable(error));

    const QList<QSizeF> boxes = pdfMediaBoxes(readFile(path));
    QCOMPARE(boxes.size(), 3);
    QVERIFY(boxes[0].width() < boxes[0].height());
    QVERIFY(boxes[1].width() > boxes[1].height());
    QVERIFY(boxes[2].width() < boxes[2].height());
}

void TestRender::printerPathMatchesPdfExport()
{
    // QPrinter in PDF mode runs the same code as a real printer up to the driver.
    const core::PosterPlan plan = planOnA4(300.0, 400.0);
    const QString path = m_dir.filePath(QStringLiteral("printer.pdf"));
    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(path);

    QString error;
    QVERIFY2(render::renderLayout(printer, core::posterLayout(plan),
                                  render::singleImage(solidImage(Qt::blue)), &error),
             qPrintable(error));
    QVERIFY(printer.fullPage());

    const QByteArray pdf = readFile(path);
    QCOMPARE(pdfPageCount(pdf), 4);
    const QSizeF media = pdfMediaBox(pdf);
    QVERIFY(qAbs(media.width() - mmToPt(210.0)) < 1.0);
    QVERIFY(qAbs(media.height() - mmToPt(297.0)) < 1.0);
}

void TestRender::writesExactPageBoxes()
{
    if (!render::canWritePageBoxes())
        QSKIP("Built without qpdf (PK_WITH_QPDF=OFF).");

    // A 100 x 150 mm photo with 3 mm of bleed, centred on portrait A4.
    core::PhotoSpec spec;
    spec.paperSize = core::findPaperFormat(u"A4")->sizePt();
    const double margin = mmToPt(10.0);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.orientation = core::OrientationMode::Portrait;
    spec.sizing = core::PhotoSizing::Exact;
    spec.exactSize = QSizeF(mmToPt(100.0), mmToPt(150.0));
    spec.bleed = mmToPt(3.0);
    const core::PhotoPlan plan = core::planPhoto(spec, 2.0 / 3.0);
    QVERIFY2(plan.isValid(), qPrintable(plan.error));

    const QString path = m_dir.filePath(QStringLiteral("boxes.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(path, core::photoLayout(plan),
                               render::singleImage(solidImage(Qt::blue)), {}, &error),
             qPrintable(error));
    const QByteArray pdf = readFile(path);
    QVERIFY(pdf.startsWith("%PDF-"));

    const QList<QRectF> media = pdfBoxes(pdf, QStringLiteral("MediaBox"));
    const QList<QRectF> trim = pdfBoxes(pdf, QStringLiteral("TrimBox"));
    const QList<QRectF> bleed = pdfBoxes(pdf, QStringLiteral("BleedBox"));
    QCOMPARE(media.size(), 1);
    QCOMPARE(trim.size(), 1);
    QCOMPARE(bleed.size(), 1);

    // The whole A4, not 595 x 842, to the precision the file keeps.
    constexpr double kPrecision = 1e-4;
    QVERIFY2(qAbs(media[0].width() - mmToPt(210.0)) < kPrecision,
             qPrintable(QString::number(media[0].width(), 'f', 6)));
    QVERIFY(qAbs(media[0].height() - mmToPt(297.0)) < kPrecision);
    // The trim is the photo: its size, and as far from the sheet's top-left corner as
    // the plan says (PDF counts y from the bottom).
    QVERIFY(qAbs(trim[0].width() - mmToPt(100.0)) < kPrecision);
    QVERIFY(qAbs(trim[0].height() - mmToPt(150.0)) < kPrecision);
    QVERIFY(qAbs(trim[0].left() - media[0].left() - plan.frame.left()) < kPrecision);
    QVERIFY(qAbs(media[0].bottom() - trim[0].bottom() - plan.frame.top()) < kPrecision);
    // The bleed box is 3 mm larger on every side.
    QVERIFY(qAbs(bleed[0].width() - trim[0].width() - 2.0 * mmToPt(3.0)) < kPrecision);
    QVERIFY(qAbs(trim[0].left() - bleed[0].left() - mmToPt(3.0)) < kPrecision);

    // qpdf writes the finished file beside the first one, by its name, in any script, and
    // leaves nothing else behind.
    QTemporaryDir folder(m_dir.filePath(QStringLiteral("Plakáty ž-XXXXXX")));
    QVERIFY(folder.isValid());
    const QString named = folder.filePath(QStringLiteral("Šumava – fotka.pdf"));
    QVERIFY2(render::exportPdf(named, core::photoLayout(plan),
                               render::singleImage(solidImage(Qt::blue)), {}, &error),
             qPrintable(error));
    QCOMPARE(pdfBoxes(readFile(named), QStringLiteral("TrimBox")).size(), 1);
    QCOMPARE(QDir(folder.path()).entryList(QDir::Files), QStringList{QFileInfo(named).fileName()});
}

void TestRender::drawsMarksInTheirColours()
{
    core::MarkOptions marks;
    marks.registrationMarks = true;
    const core::Layout layout = core::posterLayout(planOnA4(500.0, 700.0), marks);
    const core::Sheet &sheet = layout.sheets.front();
    QVERIFY(!sheet.cropMarks.empty());
    QVERIFY(!sheet.labels.empty());

    QImage page((sheet.size * kPixelsPerPoint).toSize(), QImage::Format_RGB32);
    page.fill(Qt::white);
    QPainter painter(&page);
    painter.scale(kPixelsPerPoint, kPixelsPerPoint);
    render::SheetColours colours;
    colours.marks = Qt::red;
    colours.ink = Qt::blue;
    render::paintSheet(painter, sheet, render::singleImage(solidImage(Qt::green)), colours);
    painter.end();

    // Marks in their colour, labels and guides in theirs, and nothing black.
    int red = 0;
    int blue = 0;
    int black = 0;
    for (int y = 0; y < page.height(); ++y) {
        for (int x = 0; x < page.width(); ++x) {
            const QRgb p = page.pixel(x, y);
            red += qRed(p) > 200 && qGreen(p) < 60 && qBlue(p) < 60;
            blue += qBlue(p) > 200 && qRed(p) < 60 && qGreen(p) < 60;
            black += qRed(p) < 40 && qGreen(p) < 40 && qBlue(p) < 40;
        }
    }
    QVERIFY(red > 0);
    QVERIFY(blue > 0);
    QCOMPARE(black, 0);

    // For a press: registration colour for marks, black ink only for text.
    const render::SheetColours press = render::SheetColours::cmyk();
    QCOMPARE(press.marks, QColor::fromCmykF(1, 1, 1, 1));
    QCOMPARE(press.ink, QColor::fromCmykF(0, 0, 0, 1));
    QCOMPARE(press.paper, QColor::fromCmykF(0, 0, 0, 0));
}

void TestRender::exportsPdfX4()
{
    core::PhotoSpec spec;
    spec.paperSize = core::findPaperFormat(u"A4")->sizePt();
    const double margin = mmToPt(10.0);
    spec.margins = QMarginsF(margin, margin, margin, margin);
    spec.sizing = core::PhotoSizing::Exact;
    spec.exactSize = QSizeF(mmToPt(100.0), mmToPt(150.0));
    spec.bleed = mmToPt(3.0);
    const core::PhotoPlan plan = core::planPhoto(spec, 2.0 / 3.0);
    core::MarkOptions marks;
    marks.registrationMarks = true;
    const core::Layout layout = core::photoLayout(plan, marks);

    QString error;
    core::ColourSettings colour;
    colour.cmyk = true;
    const std::optional<render::ColourConverter> cmyk = render::pdfConverter(colour, &error);
    QVERIFY2(cmyk && cmyk->isValid(), qPrintable(error));
    const QString path = m_dir.filePath(QStringLiteral("press.pdf"));
    // The source hands out RGB: the export converts it.
    QVERIFY2(render::exportPdf(path, layout, render::singleImage(solidImage(Qt::red)), *cmyk,
                               &error),
             qPrintable(error));
    const QByteArray pdf = readFile(path);

    QVERIFY(pdf.startsWith("%PDF-1.6"));
    QVERIFY(pdf.contains("/GTS_PDFX"));
    QVERIFY(pdf.contains("pdfxid:GTS_PDFXVersion=\"PDF/X-4\""));
    QVERIFY(pdf.contains("/DestOutputProfile"));
    // "FOGRA39" as QPdfWriter writes text: UTF-16 with a byte order mark, in hex.
    QVERIFY(pdf.contains("<feff0046004f00470052004100330039>"));
    QVERIFY(pdf.contains("/ColorSpace /DeviceCMYK"));
    // The output intent carries the profile once; the pictures do not carry it again.
    QVERIFY(!pdf.contains("ICC_PROFILE"));
    if (render::canWritePageBoxes()) {
        QVERIFY(!pdf.contains("DeviceRGB"));
        QCOMPARE(pdfBoxes(pdf, QStringLiteral("TrimBox")).size(), 1);
        QCOMPARE(pdfBoxes(pdf, QStringLiteral("BleedBox")).size(), 1);
    }

    // The same layout as RGB stays a plain PDF.
    const QString rgbPath = m_dir.filePath(QStringLiteral("office.pdf"));
    QVERIFY(render::exportPdf(rgbPath, layout, render::singleImage(solidImage(Qt::red)), {},
                              &error));
    const QByteArray rgb = readFile(rgbPath);
    QVERIFY(!rgb.contains("/GTS_PDFX"));
    QVERIFY(!rgb.contains("/ColorSpace /DeviceCMYK"));
}

void TestRender::asksViewersToPrintBothSides()
{
    if (!render::canWritePageBoxes())
        QSKIP("Built without qpdf (PK_WITH_QPDF=OFF).");
    // A sheet and its back, turned over on the short edge.
    core::Layout layout;
    core::Sheet front;
    front.size = core::findPaperFormat(u"A4")->sizePt();
    front.placements.push_back({0, QRectF(0, 0, 1, 1), QRectF(100, 100, 200, 100), {}, 0, 0.0});
    core::Sheet back = core::backSheet(front, core::DuplexFlip::ShortEdge, {});
    back.placements = front.placements;
    layout.sheets = {front, back};
    layout.duplex = core::DuplexFlip::ShortEdge;

    const QString path = m_dir.filePath(QStringLiteral("duplex.pdf"));
    QString error;
    const render::ImageSource blue = render::singleImage(solidImage(Qt::blue));
    QVERIFY2(render::exportPdf(path, layout, blue, {}, &error), qPrintable(error));
    const QByteArray pdf = readFile(path);
    QCOMPARE(pdfPageCount(pdf), 2);
    QVERIFY(pdf.startsWith("%PDF-1.7"));
    QVERIFY(pdf.contains("/Duplex /DuplexFlipShortEdge"));

    // One side asks for nothing.
    layout.duplex.reset();
    QVERIFY(render::exportPdf(path, layout, blue, {}, &error));
    QVERIFY(!readFile(path).contains("/Duplex"));

    // Nor does PDF/X for a press, which predates the preference.
    layout.duplex = core::DuplexFlip::LongEdge;
    core::ColourSettings colour;
    colour.cmyk = true;
    const std::optional<render::ColourConverter> cmyk = render::pdfConverter(colour, &error);
    QVERIFY2(cmyk && cmyk->isValid(), qPrintable(error));
    QVERIFY(render::exportPdf(path, layout, blue, *cmyk, &error));
    const QByteArray press = readFile(path);
    QVERIFY(press.startsWith("%PDF-1.6"));
    QVERIFY(!press.contains("/Duplex"));
}

void TestRender::failsWhenImageIsMissing()
{
    const core::Layout layout = core::posterLayout(planOnA4(300.0, 400.0));
    const render::ImageSource nothing = [](int) { return QImage(); };

    QImage page(100, 100, QImage::Format_RGB32);
    QPainter painter(&page);
    QVERIFY(!render::paintSheet(painter, layout.sheets.front(), nothing));
    painter.end();

    QString error;
    QVERIFY(!render::exportPdf(m_dir.filePath(QStringLiteral("missing.pdf")), layout, nothing,
                               {}, &error));
    QVERIFY2(error.contains(QStringLiteral("missing")), qPrintable(error));
}

void TestRender::rejectsEmptyLayout()
{
    QString error;
    QVERIFY(!render::exportPdf(m_dir.filePath(QStringLiteral("empty.pdf")), core::Layout{},
                               render::singleImage(solidImage(Qt::blue)), {}, &error));
    QVERIFY(!error.isEmpty());

    core::Layout failed;
    failed.error = QStringLiteral("no room");
    QVERIFY(!render::exportPdf(m_dir.filePath(QStringLiteral("failed.pdf")), failed,
                               render::singleImage(solidImage(Qt::blue)), {}, &error));
    QCOMPARE(error, QStringLiteral("no room"));
}

QTEST_MAIN(TestRender)
#include "tst_render.moc"
