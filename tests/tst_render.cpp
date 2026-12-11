// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/paper.h"
#include "core/poster.h"
#include "core/units.h"
#include "render/poster_renderer.h"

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

QImage renderSheet(const core::PosterPlan &plan, const QImage &image,
                   const render::PosterRenderOptions &options = {})
{
    const QSize size = (plan.sheetSize * kPixelsPerPoint).toSize();
    QImage sheet(size, QImage::Format_RGB32);
    sheet.fill(Qt::white);
    QPainter painter(&sheet);
    painter.scale(kPixelsPerPoint, kPixelsPerPoint);
    render::paintPosterSheet(painter, image, plan, 0, options);
    return sheet;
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

QSizeF pdfMediaBox(const QByteArray &pdf)
{
    static const QRegularExpression box(
        QStringLiteral(R"(/MediaBox\s*\[\s*0\s+0\s+([\d.]+)\s+([\d.]+)\s*\])"));
    const QRegularExpressionMatch match = box.match(QString::fromLatin1(pdf));
    if (!match.hasMatch())
        return {};
    return {match.captured(1).toDouble(), match.captured(2).toDouble()};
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
    void exportsOnePagePerSheet();
    void printerPathMatchesPdfExport();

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

    render::PosterRenderOptions noMarks;
    noMarks.cropMarks = false;
    QVERIFY(!hasInk(renderSheet(plan, solidImage(Qt::white), noMarks), markArea));
}

void TestRender::exportsOnePagePerSheet()
{
    const core::PosterPlan plan = planOnA4(300.0, 400.0); // 2 x 2 sheets
    QCOMPARE(plan.sheetCount(), 4);

    const QString path = m_dir.filePath(QStringLiteral("poster.pdf"));
    QString error;
    QVERIFY2(render::exportPosterPdf(path, solidImage(Qt::blue), plan, {}, &error),
             qPrintable(error));

    const QByteArray pdf = readFile(path);
    QVERIFY(pdf.startsWith("%PDF-"));
    QCOMPARE(pdfPageCount(pdf), 4);
    const QSizeF media = pdfMediaBox(pdf);
    QVERIFY2(qAbs(media.width() - mmToPt(210.0)) < 1.0, qPrintable(QString::number(media.width())));
    QVERIFY2(qAbs(media.height() - mmToPt(297.0)) < 1.0,
             qPrintable(QString::number(media.height())));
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
    QVERIFY2(render::renderPoster(printer, solidImage(Qt::blue), plan, {}, &error),
             qPrintable(error));
    QVERIFY(printer.fullPage());

    const QByteArray pdf = readFile(path);
    QCOMPARE(pdfPageCount(pdf), 4);
    const QSizeF media = pdfMediaBox(pdf);
    QVERIFY(qAbs(media.width() - mmToPt(210.0)) < 1.0);
    QVERIFY(qAbs(media.height() - mmToPt(297.0)) < 1.0);
}

QTEST_MAIN(TestRender)
#include "tst_render.moc"
