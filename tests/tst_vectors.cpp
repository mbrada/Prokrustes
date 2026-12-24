// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

// Drawings printed as vectors: SVG drawings through Qt SVG, pages of PDF files as form
// XObjects (docs/adr/0005-vector-sources.md).

#include "batch/batch.h"
#include "batch/presetstore.h"
#include "core/adjust.h"
#include "render/colour.h"
#include "render/drawing.h"
#include "render/imageio.h"
#include "render/imageregion.h"
#include "render/pdf_boxes.h"
#include "render/pdf_pages.h"
#include "render/printimages.h"
#include "render/sheet_renderer.h"
#include "render/vectoroutput.h"
#include "render/vectorpicture.h"

#include <QDir>
#include <QFile>
#include <QPainter>
#include <QPrinter>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace pk;

namespace {

// Output pages are rendered at 4 px per point, so hairlines and guides cover whole pixels.
constexpr double kPixelsPerPoint = 4.0;

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

// How many objects of the subtype the PDF holds: "/Image" for pictures, "/Form" for form
// XObjects. qpdf and QPdfWriter both write dictionaries uncompressed.
qsizetype countSubtype(const QByteArray &pdf, const char *subtype)
{
    const QRegularExpression key(QStringLiteral(R"(/Subtype\s*%1(?![\w#]))")
                                     .arg(QLatin1StringView(subtype)));
    return QString::fromLatin1(pdf).count(key);
}

// A PDF of one page written by hand: `keys` go into its page dictionary beside /Type,
// /Parent, /Resources and /Contents, `content` is its content stream, and `more` are
// further objects, numbered from 5.
QByteArray handMadePdf(const QByteArray &keys, const QByteArray &content,
                       const QList<QByteArray> &more = {})
{
    QList<QByteArray> objects = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /Resources << >> /Contents 4 0 R " + keys + " >>",
        "<< /Length " + QByteArray::number(content.size()) + " >>\nstream\n" + content
            + "\nendstream",
    };
    objects += more;
    QByteArray pdf = "%PDF-1.4\n";
    QList<qsizetype> offsets;
    for (qsizetype i = 0; i < objects.size(); ++i) {
        offsets << pdf.size();
        pdf += QByteArray::number(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const qsizetype xref = pdf.size();
    pdf += "xref\n0 " + QByteArray::number(objects.size() + 1) + "\n0000000000 65535 f \n";
    for (const qsizetype offset : offsets)
        pdf += QByteArray::number(offset).rightJustified(10, '0') + " 00000 n \n";
    pdf += "trailer\n<< /Size " + QByteArray::number(objects.size() + 1)
           + " /Root 1 0 R >>\nstartxref\n" + QByteArray::number(xref) + "\n%%EOF\n";
    return pdf;
}

// `data` compressed as gzip, as .svgz files are.
QByteArray gzip(const QByteArray &data)
{
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 16 + MAX_WBITS, 8,
                     Z_DEFAULT_STRATEGY)
        != Z_OK)
        return {};
    QByteArray out(static_cast<qsizetype>(deflateBound(&stream, static_cast<uLong>(data.size()))),
                   '\0');
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = static_cast<uInt>(data.size());
    stream.next_out = reinterpret_cast<Bytef *>(out.data());
    stream.avail_out = static_cast<uInt>(out.size());
    const int status = deflate(&stream, Z_FINISH);
    out.resize(static_cast<qsizetype>(stream.total_out));
    deflateEnd(&stream);
    return status == Z_STREAM_END ? out : QByteArray();
}

core::Placement placement(QRectF source, QRectF trim, double bleed = 0.0, int turns = 0,
                          double straighten = 0.0, core::Mirror mirror = {})
{
    core::Placement placed;
    placed.source = source;
    placed.trim = trim;
    placed.bleed = QMarginsF(bleed, bleed, bleed, bleed);
    placed.quarterTurns = turns;
    placed.straighten = straighten;
    placed.mirror = mirror;
    return placed;
}

// Sheets of 400 x 300 pt, each with one picture, which a guide crosses in the middle and a
// cut line along its trim: as it is, cropped with a bleed, turned and straightened, turned
// the other way and straightened back, mirrored with a turn and straightened.
core::Layout testLayout()
{
    const std::vector<core::Placement> placements = {
        placement(QRectF(0.0, 0.0, 1.0, 1.0), QRectF(60, 30, 150, 240)),
        placement(QRectF(0.1, 0.05, 0.8, 0.9), QRectF(100, 40, 160, 200), 8.0),
        placement(QRectF(0.05, 0.05, 0.9, 0.9), QRectF(60, 60, 250, 150), 5.0, 1, 9.0),
        placement(QRectF(0.1, 0.1, 0.8, 0.8), QRectF(80, 50, 240, 160), 6.0, 3, -12.0),
        placement(QRectF(0.05, 0.1, 0.8, 0.8), QRectF(80, 50, 240, 160), 6.0, 1, 8.0,
                  {true, false}),
    };
    core::Layout layout;
    for (const core::Placement &placed : placements) {
        core::Sheet sheet;
        sheet.size = QSizeF(400, 300);
        sheet.placements = {placed};
        const QRectF trim = placed.trim;
        sheet.guides = {QLineF(0.0, trim.center().y(), 400.0, trim.center().y())};
        sheet.cutLines = {QLineF(trim.left(), 0.0, trim.left(), 300.0)};
        sheet.trimBox = trim;
        sheet.bleedBox = placed.drawn();
        layout.sheets.push_back(sheet);
    }
    return layout;
}

// The source with every drawing rendered, as without vectors.
render::PartSource rasterOnly(const render::PartSource &parts)
{
    return [parts](const core::Placement &placed) {
        render::PicturePart part = parts(placed);
        if (part.vector) {
            part.image = part.vector->raster();
            part.share = QRectF(0.0, 0.0, 1.0, 1.0);
            part.vector.reset();
        }
        return part;
    };
}

// Page `page` of the PDF at `path`, rendered by Qt PDF at kPixelsPerPoint.
QImage renderPage(const QString &path, int page)
{
    return render::loadDrawing(path, page, [](QSizeF natural) {
               return (natural * kPixelsPerPoint).toSize();
           }).image.convertToFormat(QImage::Format_RGB32);
}

// The share of pixels that differ by more than `tolerance` in a channel.
double differingShare(const QImage &a, const QImage &b, int tolerance = 40)
{
    if (a.size() != b.size() || a.isNull())
        return 1.0;
    qint64 differing = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto *p = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        const auto *q = reinterpret_cast<const QRgb *>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            const int d = std::max({std::abs(qRed(p[x]) - qRed(q[x])),
                                    std::abs(qGreen(p[x]) - qGreen(q[x])),
                                    std::abs(qBlue(p[x]) - qBlue(q[x]))});
            differing += d > tolerance;
        }
    }
    return double(differing) / (double(a.width()) * a.height());
}

QPoint toPixel(QPointF points)
{
    return (points * kPixelsPerPoint).toPoint();
}

// Whether the guide across the picture lies over it: the paper under its dashes shows
// along the row, which the pictures here never are, and its dashes are black: darker than
// `black` (Qt PDF shows the black ink of a CMYK PDF as a dark grey).
bool guideShows(const QImage &page, const core::Sheet &sheet, int black = 30)
{
    const QRectF trim = sheet.placements.front().trim;
    const int y = toPixel(QPointF(0.0, trim.center().y())).y();
    int white = 0;
    int dark = 0;
    int total = 0;
    for (int x = toPixel(trim.topLeft()).x() + 4; x < toPixel(trim.topRight()).x() - 4; ++x) {
        const int grey = qGray(page.pixel(x, y));
        white += grey > 200;
        dark += grey < black;
        ++total;
    }
    return total > 0 && white > total / 10 && dark > total / 3;
}

QColor colourAt(const QImage &page, QPointF points)
{
    return page.pixelColor(toPixel(points));
}

bool similar(QColor a, QColor b)
{
    return std::abs(a.red() - b.red()) < 24 && std::abs(a.green() - b.green()) < 24
           && std::abs(a.blue() - b.blue()) < 24;
}

// The converter of CMYK PDFs for a press, with the default profile.
render::ColourConverter pressConverter()
{
    core::ColourSettings colour;
    colour.cmyk = true;
    const std::optional<render::ColourConverter> cmyk = render::pdfConverter(colour);
    return cmyk ? *cmyk : render::ColourConverter();
}

// A layout of one 400 x 300 pt sheet with the picture whole in `trim`.
core::Layout singleSheet(QRectF trim)
{
    core::Sheet sheet;
    sheet.size = QSizeF(400, 300);
    sheet.placements = {placement(QRectF(0, 0, 1, 1), trim)};
    core::Layout layout;
    layout.sheets = {sheet};
    return layout;
}

} // namespace

class TestVectors : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void pictureTransformFillsTheDrawnRectangle_data();
    void pictureTransformFillsTheDrawnRectangle();
    void pictureTransformStraightens();
    void pdfPageTransformTurnsWithRotate_data();
    void pdfPageTransformTurnsWithRotate();
    void pageRotationIsReadAsViewersDo();
    void svgFeaturesThatNeedPixels();
    void svgStaysVectorInPdf();
    void svgWithFiltersIsRendered();
    void pdfPageIsAFormXObject();
    void pdfPageKeepsItsCropAndTurn();
    void pdfPageAnnotationsArePrinted();
    void printersGetSvgAsVectorsAndPdfPagesRendered();
    void tonesAreRendered();
    void cmykRendersSvgAndRgbPages();
    void outputsDecideWhatStaysVectors();
    void cmykPdfPageIsAFormXObject();
    void cmykPdfPageKeepsItsInks();
    void cmykPageWithRgbIsRendered();
    void cmykSpotColoursAgreeAcrossPages();
    void missingPdfPageFailsTheExport();
    void batchesKeepVectors();

private:
    QTemporaryDir m_dir;
    QString m_svg;
    QString m_cards;
    QString m_cmyk; // CMYK, grey and a spot colour only, with a shading, a picture and a form
    QString m_turned; // a page with a CropBox inside an offset MediaBox and /Rotate 270
};

void TestVectors::initTestCase()
{
    QVERIFY(m_dir.isValid());
    m_svg = QFINDTESTDATA("data/vector/drawing.svg");
    m_cards = QFINDTESTDATA("data/vector/cards.pdf");
    m_cmyk = QFINDTESTDATA("data/vector/cmyk.pdf");
    QVERIFY(!m_svg.isEmpty());
    QVERIFY(!m_cards.isEmpty());
    QVERIFY(!m_cmyk.isEmpty());
    // Black all over the MediaBox, green over the CropBox (250 x 150 pt), red in its
    // upper-left corner, blue in its lower-right one; shown turned anticlockwise, upright.
    m_turned = m_dir.filePath(QStringLiteral("turned.pdf"));
    QVERIFY(writeFile(m_turned, handMadePdf("/MediaBox [-50 -30 250 170] /CropBox [-20 0 230 150] "
                                            "/Rotate 270",
                                            "0 0 0 rg -50 -30 300 200 re f\n"
                                            "0.2 0.7 0.3 rg -20 0 250 150 re f\n"
                                            "0.9 0.1 0.1 rg -20 100 80 50 re f\n"
                                            "0.1 0.2 0.9 rg 150 0 80 40 re f\n")));
}

void TestVectors::pictureTransformFillsTheDrawnRectangle_data()
{
    // Where the share's top-left and bottom-right corners land in the drawn rectangle,
    // 95, 45 to 305, 155: turned clockwise with the placement.
    QTest::addColumn<int>("turns");
    QTest::addColumn<QPointF>("topLeft");
    QTest::addColumn<QPointF>("bottomRight");
    QTest::newRow("upright") << 0 << QPointF(95, 45) << QPointF(305, 155);
    QTest::newRow("quarter") << 1 << QPointF(305, 45) << QPointF(95, 155);
    QTest::newRow("half") << 2 << QPointF(305, 155) << QPointF(95, 45);
    QTest::newRow("three quarters") << 3 << QPointF(95, 155) << QPointF(305, 45);
}

void TestVectors::pictureTransformFillsTheDrawnRectangle()
{
    QFETCH(int, turns);
    QFETCH(QPointF, topLeft);
    QFETCH(QPointF, bottomRight);
    // A share of a 400 x 300 picture: 100, 30 to 300, 270.
    const core::Placement placed =
        placement(QRectF(0.25, 0.1, 0.5, 0.8), QRectF(100, 50, 200, 100), 5.0, turns);
    const QTransform transform = render::pictureTransform(placed, QSizeF(400, 300));
    const auto same = [](QPointF a, QPointF b) { return QLineF(a, b).length() < 1e-9; };
    QVERIFY(same(transform.map(QPointF(100, 30)), topLeft));
    QVERIFY(same(transform.map(QPointF(300, 270)), bottomRight));
    QVERIFY(same(transform.map(QPointF(200, 150)), QPointF(200, 100)));
    // Any unit of the picture: the same placement of a picture twice as large.
    QVERIFY(same(render::pictureTransform(placed, QSizeF(800, 600)).map(QPointF(200, 60)),
                  topLeft));
}

void TestVectors::pictureTransformStraightens()
{
    // The whole of a 400 x 300 picture straightened by 10 degrees into 200 x 150 pt.
    const QSizeF size(400, 300);
    const core::Placement placed =
        placement(QRectF(0.0, 0.0, 1.0, 1.0), QRectF(50, 50, 200, 150), 0.0, 0, 10.0);
    const QTransform transform = render::pictureTransform(placed, size);
    const auto same = [](QPointF a, QPointF b) { return QLineF(a, b).length() < 1e-6; };
    // The middle stays in the middle.
    QVERIFY(same(transform.map(QPointF(200, 150)), QPointF(150, 125)));
    // Turned clockwise: the top-left corner rises above the drawn rectangle, the top-right
    // one drops into it.
    QVERIFY(transform.map(QPointF(0, 0)).y() < 50.0);
    QVERIFY(transform.map(QPointF(400, 0)).y() > 50.0);
    // The drawn rectangle lies within the picture: no corner is left empty.
    const QTransform back = transform.inverted();
    for (const QPointF corner : {QPointF(50, 50), QPointF(250, 50), QPointF(50, 200),
                                 QPointF(250, 200)}) {
        const QPointF inPicture = back.map(corner);
        QVERIFY(QRectF(QPointF(), size).contains(inPicture));
    }
    // The straightened picture's scale: its width, straightenScale() of the stored one,
    // fills the 200 pt.
    const double scale = core::straightenScale(size, 10.0);
    QVERIFY(std::abs(std::hypot(transform.m11(), transform.m12()) * 400.0 * scale - 200.0)
            < 1e-6);
}

void TestVectors::pdfPageTransformTurnsWithRotate_data()
{
    // A page showing 10, 20 to 210, 120 of its user space (y up). Where its upper-left and
    // lower-left corners go in the picture, which is 200 x 100 or 100 x 200 as shown.
    QTest::addColumn<int>("rotate");
    QTest::addColumn<QSizeF>("size");
    QTest::addColumn<QPointF>("upperLeft");
    QTest::addColumn<QPointF>("lowerLeft");
    QTest::newRow("upright") << 0 << QSizeF(200, 100) << QPointF(0, 0) << QPointF(0, 100);
    QTest::newRow("90") << 90 << QSizeF(100, 200) << QPointF(100, 0) << QPointF(0, 0);
    QTest::newRow("180") << 180 << QSizeF(200, 100) << QPointF(200, 100) << QPointF(200, 0);
    QTest::newRow("270") << 270 << QSizeF(100, 200) << QPointF(0, 200) << QPointF(100, 200);
    QTest::newRow("-90") << -90 << QSizeF(100, 200) << QPointF(0, 200) << QPointF(100, 200);
    // Scaled to the size the picture has.
    QTest::newRow("scaled") << 0 << QSizeF(400, 50) << QPointF(0, 0) << QPointF(0, 50);
}

void TestVectors::pdfPageTransformTurnsWithRotate()
{
    QFETCH(int, rotate);
    QFETCH(QSizeF, size);
    QFETCH(QPointF, upperLeft);
    QFETCH(QPointF, lowerLeft);
    const QTransform transform = render::pdfPageTransform(QRectF(10, 20, 200, 100), rotate, size);
    const auto same = [](QPointF a, QPointF b) { return QLineF(a, b).length() < 1e-9; };
    QVERIFY(same(transform.map(QPointF(10, 120)), upperLeft));
    QVERIFY(same(transform.map(QPointF(10, 20)), lowerLeft));
    QVERIFY(same(transform.map(QPointF(110, 70)), QPointF(size.width(), size.height()) / 2));
}

void TestVectors::pageRotationIsReadAsViewersDo()
{
    QCOMPARE(render::normalizedPageRotation(0), 0);
    QCOMPARE(render::normalizedPageRotation(90), 90);
    QCOMPARE(render::normalizedPageRotation(-90), 270);
    QCOMPARE(render::normalizedPageRotation(450), 90);
    QCOMPARE(render::normalizedPageRotation(-180), 180);
    QCOMPARE(render::normalizedPageRotation(360), 0);
    // Not a quarter turn: cut down to the whole ones, as PDFium does.
    QCOMPARE(render::normalizedPageRotation(100), 90);
}

void TestVectors::svgFeaturesThatNeedPixels()
{
    using render::svgTextNeedsPixels;
    QVERIFY(!svgTextNeedsPixels(readFile(m_svg)));
    QVERIFY(!svgTextNeedsPixels("<svg><rect style=\"opacity:1;fill:#fff\" fill-opacity=\"0.5\""
                                " stroke-opacity='0.2'/><stop stop-opacity=\"0\"/></svg>"));
    QVERIFY(!svgTextNeedsPixels("<svg><g opacity=\"1.0\"><rect/></g></svg>"));
    QVERIFY(svgTextNeedsPixels("<svg><filter id=\"f\"><feGaussianBlur/></filter></svg>"));
    QVERIFY(svgTextNeedsPixels("<svg:svg><svg:mask id=\"m\"/></svg:svg>"));
    QVERIFY(svgTextNeedsPixels("<svg><pattern\nid=\"p\"/></svg>"));
    QVERIFY(svgTextNeedsPixels("<svg><g opacity=\"0.5\"><rect/><rect/></g></svg>"));
    QVERIFY(svgTextNeedsPixels("<svg><g style=\"fill:red; opacity: .3\"/></svg>"));
    QVERIFY(svgTextNeedsPixels("<svg><style>g { opacity: 50% }</style></svg>"));

    // Compressed drawings are read through.
    const QByteArray filtered = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" "
                                "height=\"10\"><filter id=\"f\"/><rect width=\"10\" "
                                "height=\"10\" filter=\"url(#f)\"/></svg>";
    const QString svgz = m_dir.filePath(QStringLiteral("filtered.svgz"));
    QVERIFY(writeFile(svgz, gzip(filtered)));
    QVERIFY(render::svgNeedsPixels(svgz));
    const QString plain = m_dir.filePath(QStringLiteral("plain.svgz"));
    QVERIFY(writeFile(plain, gzip(readFile(m_svg))));
    QVERIFY(!render::svgNeedsPixels(plain));
    QVERIFY(!render::svgNeedsPixels(m_svg));
    // What cannot be read prints rendered, and says why there.
    QVERIFY(render::svgNeedsPixels(m_dir.filePath(QStringLiteral("missing.svg"))));
    const QString broken = m_dir.filePath(QStringLiteral("broken.svgz"));
    QVERIFY(writeFile(broken, gzip(filtered).left(20)));
    QVERIFY(render::svgNeedsPixels(broken));
}

void TestVectors::svgStaysVectorInPdf()
{
    const core::Layout layout = testLayout();
    const render::PartSource parts = render::printImages({m_svg}, layout, 300.0);
    const render::PicturePart part = parts(layout.sheets.front().placements.front());
    QVERIFY(part.vector);
    QVERIFY(part.image.isNull());
    QVERIFY(!part.isNull());
    QCOMPARE(part.vector->page, 0);
    QCOMPARE(part.vector->size, QSizeF(60, 40));

    const QString vector = m_dir.filePath(QStringLiteral("svg-vector.pdf"));
    const QString raster = m_dir.filePath(QStringLiteral("svg-raster.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(vector, layout, parts, {}, &error), qPrintable(error));
    QVERIFY2(render::exportPdf(raster, layout, rasterOnly(parts), {}, &error), qPrintable(error));
    const QByteArray pdf = readFile(vector);
    QCOMPARE(countSubtype(pdf, "/Image"), 0);
    QCOMPARE(countSubtype(readFile(raster), "/Image"), layout.sheetCount());
    // Far smaller than the pictures at 300 dpi.
    QVERIFY(pdf.size() * 4 < readFile(raster).size());

    if (!render::canReadPdf())
        QSKIP("built without Qt PDF, which renders the PDFs to compare them");
    for (int sheet = 0; sheet < layout.sheetCount(); ++sheet) {
        const QImage drawn = renderPage(vector, sheet + 1);
        const QImage rendered = renderPage(raster, sheet + 1);
        QVERIFY(!drawn.isNull());
        const double share = differingShare(drawn, rendered);
        QVERIFY2(share < 0.01, qPrintable(QStringLiteral("sheet %1: %2 % of the pixels differ")
                                              .arg(sheet + 1)
                                              .arg(share * 100.0)));
        // The guide lies over the picture, in both.
        QVERIFY(guideShows(drawn, layout.sheets[static_cast<size_t>(sheet)]));
        QVERIFY(guideShows(rendered, layout.sheets[static_cast<size_t>(sheet)]));
    }
    // The bleed is picture, and beyond it is paper.
    const QImage cropped = renderPage(vector, 2);
    QVERIFY(similar(colourAt(cropped, QPointF(95, 100)), QColor(0x1d, 0x4e, 0x89)));
    QCOMPARE(colourAt(cropped, QPointF(90, 100)), QColor(Qt::white));
}

void TestVectors::svgWithFiltersIsRendered()
{
    const QString blurred = m_dir.filePath(QStringLiteral("blurred.svg"));
    QVERIFY(writeFile(blurred, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"60\" "
                               "height=\"40\"><filter id=\"b\"><feGaussianBlur "
                               "stdDeviation=\"2\"/></filter><rect width=\"60\" height=\"40\" "
                               "fill=\"#1d4e89\"/><circle cx=\"30\" cy=\"20\" r=\"12\" "
                               "fill=\"#d9541a\" filter=\"url(#b)\"/></svg>"));
    const core::Layout layout = testLayout();
    const render::PartSource parts = render::printImages({blurred}, layout, 300.0);
    QVERIFY(!parts(layout.sheets.front().placements.front()).vector);
    const QString path = m_dir.filePath(QStringLiteral("blurred.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(path, layout, parts, {}, &error), qPrintable(error));
    QCOMPARE(countSubtype(readFile(path), "/Image"), layout.sheetCount());
}

void TestVectors::pdfPageIsAFormXObject()
{
    if (!render::canReadPdf())
        QSKIP("built without Qt PDF");
    // The front of the business card, cropped to its TrimBox as the image list crops it,
    // with its 3 mm of bleed (8.5 pt) around it.
    const QString front = render::pageSource(m_cards, 1);
    const std::optional<QRectF> trim = render::sourceTrim(front);
    core::Layout layout = testLayout();
    const QRectF cardTrim(40, 40, 240.95, 155.91);
    core::Sheet card;
    card.size = QSizeF(400, 300);
    const QRectF share = trim ? *trim : QRectF(0, 0, 1, 1);
    const QMarginsF bleed(8.5, 8.5, 8.5, 8.5);
    card.placements = {placement(core::bleedShare(share, cardTrim.size(), bleed,
                                                  QRectF(0, 0, 1, 1)),
                                 cardTrim, 8.5)};
    card.guides = {QLineF(0, 118, 400, 118)};
    layout.sheets.push_back(card);

    const render::PartSource parts = render::printImages({front}, layout, 300.0);
    const render::PicturePart part = parts(layout.sheets.front().placements.front());
    const QString vector = m_dir.filePath(QStringLiteral("pdf-vector.pdf"));
    const QString raster = m_dir.filePath(QStringLiteral("pdf-raster.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(vector, layout, parts, {}, &error), qPrintable(error));
    QVERIFY2(render::exportPdf(raster, layout, rasterOnly(parts), {}, &error), qPrintable(error));
    const QByteArray pdf = readFile(vector);
    if (!render::canWritePageBoxes()) {
        // Without qpdf a PDF page is rendered, as before.
        QVERIFY(!part.vector);
        QVERIFY(countSubtype(pdf, "/Image") > 0);
        return;
    }
    QVERIFY(part.vector);
    QCOMPARE(part.vector->page, 1);
    QCOMPARE(countSubtype(pdf, "/Image"), 0);
    // The page once, however often it is placed.
    QCOMPARE(countSubtype(pdf, "/Form"), 1);
    QVERIFY(pdf.contains("/BBox"));

    for (int sheet = 0; sheet < layout.sheetCount(); ++sheet) {
        const QImage drawn = renderPage(vector, sheet + 1);
        const QImage rendered = renderPage(raster, sheet + 1);
        const double differing = differingShare(drawn, rendered);
        QVERIFY2(differing < 0.01, qPrintable(QStringLiteral("sheet %1: %2 % of the pixels differ")
                                                  .arg(sheet + 1)
                                                  .arg(differing * 100.0)));
    }
    // Cut at the TrimBox, the card's blue frame in the bleed and white inside it, and the
    // guide over it.
    const QImage cut = renderPage(vector, layout.sheetCount());
    const QColor blue(0x1c, 0x4f, 0x8a);
    QVERIFY(similar(colourAt(cut, QPointF(35, 100)), blue));
    QVERIFY(similar(colourAt(cut, QPointF(45, 100)), Qt::white));
    QCOMPARE(colourAt(cut, QPointF(30, 100)), QColor(Qt::white));
    QVERIFY(similar(colourAt(cut, QPointF(160, 118)), Qt::black)
            || similar(colourAt(cut, QPointF(162, 118)), Qt::black));
}

void TestVectors::pdfPageKeepsItsCropAndTurn()
{
    if (!render::canReadPdf() || !render::canWritePageBoxes())
        QSKIP("built without Qt PDF or qpdf");
    // What Qt PDF shows: the CropBox, turned upright.
    QCOMPARE(render::readImageSize(m_turned), QSize(150, 250));
    const std::optional<QSizeF> shown = render::pdfPageSize(m_turned, 1);
    QVERIFY(shown);
    QCOMPARE(*shown, QSizeF(150, 250));
    QVERIFY(!render::pdfPageSize(m_turned, 2));
    QVERIFY(!render::pdfPageSize(m_dir.filePath(QStringLiteral("missing.pdf")), 1));

    const core::Layout layout = testLayout();
    const render::PartSource parts = render::printImages({m_turned}, layout, 300.0);
    QVERIFY(parts(layout.sheets.front().placements.front()).vector);
    const QString vector = m_dir.filePath(QStringLiteral("turned-vector.pdf"));
    const QString raster = m_dir.filePath(QStringLiteral("turned-raster.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(vector, layout, parts, {}, &error), qPrintable(error));
    QVERIFY2(render::exportPdf(raster, layout, rasterOnly(parts), {}, &error), qPrintable(error));
    QCOMPARE(countSubtype(readFile(vector), "/Image"), 0);
    QCOMPARE(countSubtype(readFile(vector), "/Form"), 1);

    for (int sheet = 0; sheet < layout.sheetCount(); ++sheet) {
        const QImage drawn = renderPage(vector, sheet + 1);
        const QImage rendered = renderPage(raster, sheet + 1);
        const double differing = differingShare(drawn, rendered);
        QVERIFY2(differing < 0.01, qPrintable(QStringLiteral("sheet %1: %2 % of the pixels differ")
                                                  .arg(sheet + 1)
                                                  .arg(differing * 100.0)));
        QVERIFY(guideShows(drawn, layout.sheets[static_cast<size_t>(sheet)]));
    }
    // Upright on the first sheet (60, 30 to 210, 270): the red corner turned to the bottom
    // left, the blue one to the top right, and nothing of the black beyond the CropBox.
    const QImage upright = renderPage(vector, 1);
    QVERIFY(similar(colourAt(upright, QPointF(70, 260)), QColor::fromRgbF(0.9f, 0.1f, 0.1f)));
    QVERIFY(similar(colourAt(upright, QPointF(200, 40)), QColor::fromRgbF(0.1f, 0.2f, 0.9f)));
    QVERIFY(similar(colourAt(upright, QPointF(135, 120)), QColor::fromRgbF(0.2f, 0.7f, 0.3f)));
    QVERIFY(similar(colourAt(upright, QPointF(61, 31)), QColor::fromRgbF(0.2f, 0.7f, 0.3f)));
}

void TestVectors::pdfPageAnnotationsArePrinted()
{
    if (!render::canReadPdf() || !render::canWritePageBoxes())
        QSKIP("built without Qt PDF or qpdf");
    // A green page with a red square drawn by an annotation's appearance, as a filled-in
    // form field is, and a hidden one in blue.
    const QByteArray appearance = "1 0 0 rg 0 0 60 40 re f";
    const QByteArray hidden = "0 0 1 rg 0 0 20 20 re f";
    const QString path = m_dir.filePath(QStringLiteral("annotated.pdf"));
    QVERIFY(writeFile(
        path,
        handMadePdf("/MediaBox [0 0 100 80] /Annots [<< /Type /Annot /Subtype /Square "
                    "/Rect [20 20 80 60] /F 4 /AP << /N 5 0 R >> >> << /Type /Annot "
                    "/Subtype /Square /Rect [0 0 20 20] /F 6 /AP << /N 6 0 R >> >>]",
                    "0.2 0.7 0.3 rg 0 0 100 80 re f",
                    {"<< /Type /XObject /Subtype /Form /BBox [0 0 60 40] /Length "
                         + QByteArray::number(appearance.size()) + " >>\nstream\n"
                         + appearance + "\nendstream",
                     "<< /Type /XObject /Subtype /Form /BBox [0 0 20 20] /Length "
                         + QByteArray::number(hidden.size()) + " >>\nstream\n" + hidden
                         + "\nendstream"})));
    core::Layout layout;
    core::Sheet sheet;
    sheet.size = QSizeF(200, 160);
    sheet.placements = {placement(QRectF(0, 0, 1, 1), QRectF(0, 0, 200, 160))};
    layout.sheets = {sheet};
    const render::PartSource parts = render::printImages({path}, layout, 300.0);
    QVERIFY(parts(sheet.placements.front()).vector);
    const QString vector = m_dir.filePath(QStringLiteral("annotated-vector.pdf"));
    const QString raster = m_dir.filePath(QStringLiteral("annotated-raster.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(vector, layout, parts, {}, &error), qPrintable(error));
    QVERIFY2(render::exportPdf(raster, layout, rasterOnly(parts), {}, &error), qPrintable(error));
    const QImage drawn = renderPage(vector, 1);
    QVERIFY(differingShare(drawn, renderPage(raster, 1)) < 0.01);
    QVERIFY(similar(colourAt(drawn, QPointF(100, 80)), Qt::red));
    QVERIFY(similar(colourAt(drawn, QPointF(10, 150)), QColor::fromRgbF(0.2f, 0.7f, 0.3f)));
}

void TestVectors::printersGetSvgAsVectorsAndPdfPagesRendered()
{
    // QPrinter in PDF mode runs the code of a real printer up to the driver.
    const core::Layout layout = testLayout();
    QString error;
    const auto print = [&](const QString &picture, const QString &name) {
        const QString path = m_dir.filePath(name);
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(path);
        if (!render::renderLayout(printer, layout, render::printImages({picture}, layout, 300.0),
                                  &error))
            return QByteArray();
        return readFile(path);
    };
    const QByteArray svg = print(m_svg, QStringLiteral("printed-svg.pdf"));
    QVERIFY2(!svg.isEmpty(), qPrintable(error));
    QCOMPARE(countSubtype(svg, "/Image"), 0);
    if (!render::canReadPdf())
        return;
    // Qt cannot paint a PDF page's vectors.
    const QByteArray pdf = print(render::pageSource(m_cards, 1), QStringLiteral("printed-pdf.pdf"));
    QVERIFY2(!pdf.isEmpty(), qPrintable(error));
    QCOMPARE(countSubtype(pdf, "/Image"), layout.sheetCount());
    QCOMPARE(countSubtype(pdf, "/Form"), 0);

    // A raster painter gets pixels too.
    QImage page(400, 300, QImage::Format_RGB32);
    page.fill(Qt::white);
    QPainter painter(&page);
    QVERIFY(render::paintSheet(painter, layout.sheets.front(),
                               render::printImages({m_turned}, layout, 72.0)));
    painter.end();
    QVERIFY(similar(page.pixelColor(135, 120), QColor::fromRgbF(0.2f, 0.7f, 0.3f)));
}

void TestVectors::tonesAreRendered()
{
    const core::Layout layout = testLayout();
    core::ImageTones tones;
    tones.brightness = 20;
    const QString path = m_dir.filePath(QStringLiteral("toned.pdf"));
    QString error;
    QStringList pictures{m_svg};
    if (render::canReadPdf())
        pictures << render::pageSource(m_cards, 1);
    for (const QString &picture : pictures) {
        const render::PartSource parts =
            render::printImages({picture}, layout, 300.0, 2, {}, {tones});
        QVERIFY(!parts(layout.sheets.front().placements.front()).vector);
        QVERIFY2(render::exportPdf(path, layout, parts, {}, &error), qPrintable(error));
        const QByteArray pdf = readFile(path);
        QCOMPARE(countSubtype(pdf, "/Image"), layout.sheetCount());
        QCOMPARE(countSubtype(pdf, "/Form"), 0);
    }
}

void TestVectors::cmykRendersSvgAndRgbPages()
{
    const core::Layout layout = testLayout();
    QString error;
    const render::ColourConverter cmyk = pressConverter();
    QVERIFY(cmyk.isValid());
    // SVG drawings, whose colours are RGB, and the business card, which paints in
    // DeviceRGB, are rendered and converted.
    QStringList pictures{m_svg};
    if (render::canReadPdf())
        pictures << render::pageSource(m_cards, 1);
    for (const QString &picture : pictures) {
        // As the window, batches and the command line export it, and from a source that
        // hands out vectors all the same.
        const render::PartSource converted =
            render::printImages({picture}, layout, 300.0, 2, render::cmykConversion(cmyk));
        QVERIFY(!converted(layout.sheets.front().placements.front()).vector);
        for (const render::PartSource &parts :
             {converted, render::printImages({picture}, layout, 300.0)}) {
            const QString path = m_dir.filePath(QStringLiteral("press.pdf"));
            QVERIFY2(render::exportPdf(path, layout, parts, cmyk, &error), qPrintable(error));
            const QByteArray pdf = readFile(path);
            QVERIFY(pdf.startsWith("%PDF-1.6"));
            QCOMPARE(countSubtype(pdf, "/Image"), layout.sheetCount());
            QCOMPARE(countSubtype(pdf, "/Form"), 0);
            QVERIFY(pdf.contains("/ColorSpace /DeviceCMYK"));
            if (render::canWritePageBoxes())
                QVERIFY(!pdf.contains("DeviceRGB"));
        }
    }
}

// keepsVectors() decides for printImages() and for the summaries alike.
void TestVectors::outputsDecideWhatStaysVectors()
{
    using render::Output;
    const core::ImageTones neutral;
    core::ImageTones toned;
    toned.contrast = 10;

    const render::DrawingVectors svg = render::drawingVectors(m_svg);
    QVERIFY(!svg.pdfPage);
    QVERIFY(svg.canKeep);
    QVERIFY(render::keepsVectors(svg, neutral, Output::RgbPdf));
    QVERIFY(!render::keepsVectors(svg, neutral, Output::CmykPdf));
    QVERIFY(render::keepsVectors(svg, neutral, Output::Printer));
    for (const Output output : {Output::RgbPdf, Output::CmykPdf, Output::Printer})
        QVERIFY(!render::keepsVectors(svg, toned, output));
    QVERIFY(render::keepsVectors(m_svg, neutral, Output::RgbPdf));
    QCOMPARE(render::pdfOutput({}), Output::RgbPdf);
    core::ColourSettings press;
    press.cmyk = true;
    QCOMPARE(render::pdfOutput(press), Output::CmykPdf);

    // A drawing that Qt SVG paints through pixels may be kept as far as the output goes,
    // but not as far as its file goes; a photo never.
    const QString masked = m_dir.filePath(QStringLiteral("masked.svg"));
    QVERIFY(writeFile(masked, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"60\" "
                              "height=\"40\"><mask id=\"m\"><rect width=\"30\" height=\"40\" "
                              "fill=\"white\"/></mask><rect width=\"60\" height=\"40\" "
                              "fill=\"#1d4e89\" mask=\"url(#m)\"/></svg>"));
    QVERIFY(!render::drawingVectors(masked).canKeep);
    QVERIFY(render::mayKeepVectors(masked, neutral, Output::RgbPdf));
    QVERIFY(!render::keepsVectors(masked, neutral, Output::RgbPdf));
    const QString photo = QFINDTESTDATA("data/sample.png");
    QVERIFY(!render::drawingVectors(photo).canKeep);
    QVERIFY(!render::mayKeepVectors(photo, neutral, Output::RgbPdf));
    QVERIFY(!render::drawingVectors(m_dir.filePath(QStringLiteral("missing.svg"))).canKeep);

    // Printers draw SVG drawings as vectors: printImages() hands them out so.
    const core::Layout layout = testLayout();
    const core::Placement &first = layout.sheets.front().placements.front();
    const auto printed = [&](const QString &picture) {
        return render::printImages({picture}, layout, 300.0, 2, {}, {}, render::kWholePictureBytes,
                                   Output::Printer)(first);
    };
    QVERIFY(printed(m_svg).vector);
    if (!render::canReadPdf())
        return;

    // A PDF page goes into RGB PDFs as vectors, where qpdf places it, and nowhere else.
    const QString page = render::pageSource(m_cards, 2);
    const render::DrawingVectors pdf = render::drawingVectors(page);
    QVERIFY(pdf.pdfPage);
    QCOMPARE(pdf.canKeep, render::canWritePageBoxes());
    QCOMPARE(render::keepsVectors(pdf, neutral, Output::RgbPdf), render::canWritePageBoxes());
    QVERIFY(!render::keepsVectors(pdf, neutral, Output::CmykPdf)); // it paints in RGB
    QVERIFY(!render::keepsVectors(pdf, neutral, Output::Printer));
    QVERIFY(!render::mayKeepVectors(page, neutral, Output::Printer));
    const render::PicturePart part = printed(page);
    QVERIFY(!part.vector);
    QVERIFY(!part.image.isNull());
    // The natural size given saves reading the page, and has to be the one qpdf reads.
    QCOMPARE(render::drawingVectors(page, render::loadDrawing(m_cards, 2).size).canKeep,
             render::canWritePageBoxes());
    QVERIFY(!render::drawingVectors(page, QSizeF(100, 100)).canKeep);

    // A page that paints only in CMYK, grey and a spot colour goes into a PDF/X-4 as it is;
    // the business card paints in DeviceRGB.
    const render::DrawingVectors cmykPage = render::drawingVectors(m_cmyk);
    QVERIFY(cmykPage.pdfPage);
    QCOMPARE(cmykPage.cmyk, render::canWritePageBoxes());
    QVERIFY(!pdf.cmyk);
    QCOMPARE(render::keepsVectors(cmykPage, neutral, Output::CmykPdf), render::canWritePageBoxes());
    QCOMPARE(render::keepsVectors(cmykPage, neutral, Output::RgbPdf), render::canWritePageBoxes());
    QVERIFY(!render::keepsVectors(cmykPage, toned, Output::CmykPdf));
    QVERIFY(!render::keepsVectors(cmykPage, neutral, Output::Printer));
    QCOMPARE(cmykPage.spots.count("PANTONE 185 C"), size_t(render::canWritePageBoxes() ? 1 : 0));
    QVERIFY(render::mayKeepVectors(page, neutral, Output::CmykPdf));
    QVERIFY(!render::mayKeepVectors(m_svg, neutral, Output::CmykPdf));
    QCOMPARE(render::keepsVectors(m_cmyk, neutral, Output::CmykPdf), render::canWritePageBoxes());
    QVERIFY(!render::keepsVectors(page, neutral, Output::CmykPdf));
}

void TestVectors::cmykPdfPageIsAFormXObject()
{
    if (!render::canReadPdf() || !render::canWritePageBoxes())
        QSKIP("built without Qt PDF or qpdf");
    const render::ColourConverter cmyk = pressConverter();
    const core::Layout layout = testLayout();
    const render::PartSource parts =
        render::printImages({m_cmyk}, layout, 300.0, 2, render::cmykConversion(cmyk));
    const render::PicturePart part = parts(layout.sheets.front().placements.front());
    QVERIFY(part.vector);
    QVERIFY(part.vector->cmyk);
    QCOMPARE(part.vector->page, 1);
    // An RGB PDF takes it as vectors too, without asking.
    const render::PicturePart rgb = render::printImages({m_cmyk}, layout, 300.0)(
        layout.sheets.front().placements.front());
    QVERIFY(rgb.vector);
    QVERIFY(!rgb.vector->cmyk);

    const QString vector = m_dir.filePath(QStringLiteral("cmyk-vector.pdf"));
    const QString raster = m_dir.filePath(QStringLiteral("cmyk-raster.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(vector, layout, parts, cmyk, &error), qPrintable(error));
    QVERIFY2(render::exportPdf(raster, layout, rasterOnly(parts), cmyk, &error),
             qPrintable(error));
    const QByteArray pdf = readFile(vector);
    QVERIFY(pdf.startsWith("%PDF-1.6"));
    QVERIFY(pdf.contains("/GTS_PDFX"));
    QVERIFY(!pdf.contains("DeviceRGB"));
    // The page once, with the form it draws, its picture of 2 x 2 pixels and its spot
    // colour; rendered, four pictures of the page.
    QCOMPARE(countSubtype(pdf, "/Form"), 2);
    QCOMPARE(countSubtype(pdf, "/Image"), 1);
    QVERIFY(pdf.contains("/PANTONE#20185#20C"));
    const QByteArray rendered = readFile(raster);
    QCOMPARE(countSubtype(rendered, "/Form"), 0);
    QCOMPARE(countSubtype(rendered, "/Image"), layout.sheetCount());
    QVERIFY(!rendered.contains("/Separation"));

    // The same geometry: the rendered page went through the output profile, whose colours
    // Qt PDF shows a little otherwise than the page's own.
    for (int sheet = 0; sheet < layout.sheetCount(); ++sheet) {
        const QImage drawn = renderPage(vector, sheet + 1);
        const double differing = differingShare(drawn, renderPage(raster, sheet + 1), 64);
        QVERIFY2(differing < 0.01, qPrintable(QStringLiteral("sheet %1: %2 % of the pixels differ")
                                                  .arg(sheet + 1)
                                                  .arg(differing * 100.0)));
        QVERIFY(guideShows(drawn, layout.sheets[static_cast<size_t>(sheet)], 64));
    }
}

void TestVectors::cmykPdfPageKeepsItsInks()
{
    if (!render::canReadPdf() || !render::canWritePageBoxes())
        QSKIP("built without Qt PDF or qpdf");
    QString ghostscript = QStandardPaths::findExecutable(QStringLiteral("gs"));
    if (ghostscript.isEmpty())
        ghostscript = QStandardPaths::findExecutable(QStringLiteral("gswin64c"));
    if (ghostscript.isEmpty())
        QSKIP("Ghostscript, which separates the inks, is not installed");
    // The page, 200 x 150 pt, at its own size, so that a point of it is a pixel at 72 dpi.
    const QRectF trim(100, 75, 200, 150);
    const core::Layout layout = singleSheet(trim);
    const render::ColourConverter cmyk = pressConverter();
    const QString path = m_dir.filePath(QStringLiteral("inks.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(path, layout,
                               render::printImages({m_cmyk}, layout, 300.0, 2,
                                                   render::cmykConversion(cmyk)),
                               cmyk, &error),
             qPrintable(error));

    // Each ink on a plate of its own, the spot colour as well; 255 is no ink.
    QProcess separate;
    separate.start(ghostscript, {QStringLiteral("-q"), QStringLiteral("-dNOPAUSE"),
                                 QStringLiteral("-dBATCH"), QStringLiteral("-dSAFER"),
                                 QStringLiteral("-sDEVICE=tiffsep"), QStringLiteral("-r72"),
                                 QStringLiteral("-sOutputFile=") + m_dir.filePath(
                                     QStringLiteral("inks.tif")),
                                 path});
    QVERIFY(separate.waitForFinished(120000));
    QCOMPARE(separate.exitCode(), 0);
    const QStringList plates = {QStringLiteral("Cyan"), QStringLiteral("Magenta"),
                                QStringLiteral("Yellow"), QStringLiteral("Black"),
                                QStringLiteral("PANTONE 185 C")};
    std::vector<QImage> images;
    for (const QString &plate : plates) {
        const QString file = m_dir.filePath(QStringLiteral("inks(%1).tif").arg(plate));
        QImage image = render::readImageRegion(file, QRect(0, 0, 4000, 4000));
        QVERIFY2(!image.isNull(), qPrintable(file));
        images.push_back(image.convertToFormat(QImage::Format_Grayscale8));
    }
    using Inks = std::array<int, 5>; // cyan, magenta, yellow, black, the spot colour
    const auto inksAt = [&](QPointF onPage) {
        // The page's user space has y up.
        const QPoint pixel = (trim.topLeft() + QPointF(onPage.x(), 150.0 - onPage.y())).toPoint();
        Inks inks{};
        for (size_t i = 0; i < images.size(); ++i)
            inks[i] = 255 - qGray(images[i].pixel(pixel));
        return inks;
    };
    const auto same = [](const Inks &a, const Inks &b) {
        for (size_t i = 0; i < a.size(); ++i) {
            if (std::abs(a[i] - b[i]) > 1)
                return false;
        }
        return true;
    };
    const auto print = [](const Inks &inks) {
        return QStringLiteral("%1 %2 %3 %4 %5")
            .arg(inks[0])
            .arg(inks[1])
            .arg(inks[2])
            .arg(inks[3])
            .arg(inks[4]);
    };
    const std::vector<std::pair<QPointF, Inks>> expected = {
        {QPointF(50, 110), {153, 51, 0, 51, 0}},  // 0.6 0.2 0 0.2 k
        {QPointF(150, 110), {0, 0, 0, 153, 0}},   // 0.4 g: black ink only
        {QPointF(50, 40), {0, 0, 0, 0, 204}},     // the spot colour at 0.8, on its own plate
        {QPointF(130, 50), {255, 0, 0, 0, 0}},    // the picture's pixels, as they are
        {QPointF(150, 50), {0, 255, 0, 0, 0}},
        {QPointF(130, 30), {0, 0, 255, 0, 0}},
        {QPointF(150, 30), {0, 0, 0, 255, 0}},
        {QPointF(100, 75), {0, 0, 0, 0, 0}},      // paper
    };
    for (const auto &[point, inks] : expected) {
        const Inks found = inksAt(point);
        QVERIFY2(same(found, inks), qPrintable(QStringLiteral("%1, %2: %3 instead of %4")
                                                   .arg(point.x())
                                                   .arg(point.y())
                                                   .arg(print(found), print(inks))));
    }
}

void TestVectors::cmykPageWithRgbIsRendered()
{
    if (!render::canReadPdf())
        QSKIP("built without Qt PDF");
    // CMYK all over, but for a square in DeviceRGB.
    const QString mixed = m_dir.filePath(QStringLiteral("mixed.pdf"));
    QVERIFY(writeFile(mixed, handMadePdf("/MediaBox [0 0 200 150]",
                                         "0.6 0.2 0 0.2 k 0 0 200 150 re f\n"
                                         "0.9 0.1 0.1 rg 80 50 40 40 re f\n")));
    const core::Layout layout = testLayout();
    const render::ColourConverter cmyk = pressConverter();
    const render::PartSource parts =
        render::printImages({mixed}, layout, 300.0, 2, render::cmykConversion(cmyk));
    QVERIFY(!parts(layout.sheets.front().placements.front()).vector);
    const QString path = m_dir.filePath(QStringLiteral("mixed-press.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(path, layout, parts, cmyk, &error), qPrintable(error));
    const QByteArray pdf = readFile(path);
    QCOMPARE(countSubtype(pdf, "/Image"), layout.sheetCount());
    QCOMPARE(countSubtype(pdf, "/Form"), 0);
    if (render::canWritePageBoxes()) {
        QVERIFY(!pdf.contains("DeviceRGB"));
        // In RGB it stays vectors.
        QVERIFY(render::printImages({mixed}, layout, 300.0)(layout.sheets.front().placements.front())
                    .vector);
    }
}

void TestVectors::cmykSpotColoursAgreeAcrossPages()
{
    if (!render::canReadPdf() || !render::canWritePageBoxes())
        QSKIP("built without Qt PDF or qpdf");
    // Gold of two shades: a PDF/X-4 holds one definition of each spot colour.
    const auto gold = [this](const QString &name, const QByteArray &magenta) {
        const QString path = m_dir.filePath(name);
        writeFile(path, handMadePdf("/MediaBox [0 0 200 150] /Resources << /ColorSpace << /Gold "
                                    "[/Separation /Gold /DeviceCMYK << /FunctionType 2 /Domain "
                                    "[0 1] /C0 [0 0 0 0] /C1 [0 "
                                        + magenta + " 0.9 0] /N 1 >>] >> >>",
                                    "/Gold cs 1 scn 0 0 200 150 re f"));
        return path;
    };
    const QString light = gold(QStringLiteral("gold-light.pdf"), "0.2");
    const QString again = gold(QStringLiteral("gold-again.pdf"), "0.2");
    const QString dark = gold(QStringLiteral("gold-dark.pdf"), "0.4");
    core::Layout layout = testLayout();
    layout.sheets.resize(3);
    for (int i = 0; i < 3; ++i)
        layout.sheets[static_cast<size_t>(i)].placements.front().image = i;
    const render::ColourConverter cmyk = pressConverter();
    const render::PartSource parts = render::printImages({light, again, dark}, layout, 300.0, 2,
                                                         render::cmykConversion(cmyk));
    const auto vectorOf = [&](int sheet) {
        return parts(layout.sheets[static_cast<size_t>(sheet)].placements.front()).vector;
    };
    QVERIFY(vectorOf(0));
    QVERIFY(vectorOf(1));
    // The other gold is rendered and converted.
    QVERIFY(!vectorOf(2));
    const QString path = m_dir.filePath(QStringLiteral("gold.pdf"));
    QString error;
    QVERIFY2(render::exportPdf(path, layout, parts, cmyk, &error), qPrintable(error));
    const QByteArray pdf = readFile(path);
    QCOMPARE(countSubtype(pdf, "/Form"), 2);
    QCOMPARE(countSubtype(pdf, "/Image"), 1);
}

void TestVectors::missingPdfPageFailsTheExport()
{
    if (!render::canWritePageBoxes())
        QSKIP("built without qpdf");
    // A page that went away after it was looked at.
    auto gone = std::make_shared<render::VectorPicture>();
    gone->file = m_dir.filePath(QStringLiteral("gone.pdf"));
    gone->page = 1;
    gone->size = QSizeF(100, 100);
    const render::PartSource parts = [gone](const core::Placement &) {
        return render::PicturePart{QImage(), QRectF(0, 0, 1, 1), gone};
    };
    const QString path = m_dir.filePath(QStringLiteral("unfinished.pdf"));
    QString error;
    QVERIFY(!render::exportPdf(path, testLayout(), parts, {}, &error));
    QVERIFY2(error.contains(QStringLiteral("gone.pdf, page 1")), qPrintable(error));
    QVERIFY(!QFile::exists(path));
}

void TestVectors::batchesKeepVectors()
{
    const auto builtIn = [](const char *name) {
        for (const core::LayoutPreset &candidate : batch::builtInPresets()) {
            if (batch::presetKey(candidate.name) == QLatin1StringView(name))
                return candidate;
        }
        return core::LayoutPreset();
    };
    batch::BatchSpec spec;
    spec.preset = builtIn("business-cards-85x55-mm");
    QVERIFY(!spec.preset.name.isEmpty());
    spec.images = {{m_svg, {}}};
    if (render::canReadPdf())
        spec.images.push_back({render::pageSource(m_cards, 1), {}});
    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = m_dir.filePath(QStringLiteral("cards.pdf"));
    const batch::BatchReport report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QVERIFY(report.problems.empty());
    const QByteArray pdf = readFile(spec.target);
    const bool pdfPagesAsVectors = render::canReadPdf() && render::canWritePageBoxes();
    QCOMPARE(countSubtype(pdf, "/Image") > 0, render::canReadPdf() && !pdfPagesAsVectors);
    QCOMPARE(countSubtype(pdf, "/Form"), pdfPagesAsVectors ? 1 : 0);
}

QTEST_MAIN(TestVectors)
#include "tst_vectors.moc"
