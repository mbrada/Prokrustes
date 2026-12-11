// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/paper.h"
#include "core/poster.h"
#include "core/units.h"
#include "render/sheet_renderer.h"

#include <QFile>
#include <QPainter>
#include <QPrinter>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using namespace bb;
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

// Page sizes in the order the pages appear in the file.
QList<QSizeF> pdfMediaBoxes(const QByteArray &pdf)
{
    static const QRegularExpression box(
        QStringLiteral(R"(/MediaBox\s*\[\s*0\s+0\s+([\d.]+)\s+([\d.]+)\s*\])"));
    QList<QSizeF> sizes;
    for (const QRegularExpressionMatch &match : box.globalMatch(QString::fromLatin1(pdf)))
        sizes << QSizeF(match.captured(1).toDouble(), match.captured(2).toDouble());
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
    void drawsRegistrationMarks();
    void exportsOnePagePerSheet();
    void pageSizeFollowsEachSheet();
    void printerPathMatchesPdfExport();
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
    QVERIFY2(render::exportPdf(path, core::posterLayout(plan), blue, &error), qPrintable(error));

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
    QVERIFY2(render::exportPdf(path, layout, render::singleImage(solidImage(Qt::blue)), &error),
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
                               &error));
    QVERIFY2(error.contains(QStringLiteral("missing")), qPrintable(error));
}

void TestRender::rejectsEmptyLayout()
{
    QString error;
    QVERIFY(!render::exportPdf(m_dir.filePath(QStringLiteral("empty.pdf")), core::Layout{},
                               render::singleImage(solidImage(Qt::blue)), &error));
    QVERIFY(!error.isEmpty());

    core::Layout failed;
    failed.error = QStringLiteral("no room");
    QVERIFY(!render::exportPdf(m_dir.filePath(QStringLiteral("failed.pdf")), failed,
                               render::singleImage(solidImage(Qt::blue)), &error));
    QCOMPARE(error, QStringLiteral("no room"));
}

QTEST_MAIN(TestRender)
#include "tst_render.moc"
