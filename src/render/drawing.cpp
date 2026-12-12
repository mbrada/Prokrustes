// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/drawing.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QPainter>
#include <QSvgRenderer>

#ifdef PK_WITH_QTPDF
#include <QPdfDocument>
#include <QPdfDocumentRenderOptions>
#endif

#include <algorithm>
#include <cmath>

namespace pk::render {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::render)
};

QString suffixOf(const QString &file)
{
    return QFileInfo(file).suffix().toLower();
}

bool isPdfFile(const QString &file)
{
    return suffixOf(file) == u"pdf";
}

// A white sheet of `size` to render on, or a null image with `error` set when there is
// not enough memory for it.
QImage whiteImage(QSize size, QString &error)
{
    QImage image(size, QImage::Format_RGB32);
    if (image.isNull()) {
        error = Tr::tr("Not enough memory to render the drawing at %1 × %2 px.")
                    .arg(size.width())
                    .arg(size.height());
        return image;
    }
    image.fill(Qt::white);
    return image;
}

Drawing loadSvg(const QString &file, int page,
                const std::function<QSize(QSizeF natural)> &renderSize)
{
    Drawing drawing;
    if (page > 1) {
        drawing.error = Tr::tr("An SVG drawing has one page only.");
        return drawing;
    }
    QSvgRenderer renderer(file);
    if (!renderer.isValid()) {
        drawing.error = Tr::tr("The file is not an SVG drawing that can be read.");
        return drawing;
    }
    drawing.pages = 1;
    drawing.size = QSizeF(renderer.defaultSize());
    if (drawing.size.isEmpty()) {
        drawing.error = Tr::tr("The drawing has no size.");
        return drawing;
    }
    const QSize size = renderSize ? renderSize(drawing.size) : QSize();
    if (size.isEmpty())
        return drawing;
    drawing.image = whiteImage(size, drawing.error);
    if (drawing.image.isNull())
        return drawing;
    QPainter painter(&drawing.image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(size)));
    return drawing;
}

#ifdef PK_WITH_QTPDF
// Lays a picture with transparency on white paper, in place, as Format_RGB32.
void layOnWhite(QImage &image)
{
    if (!image.hasAlphaChannel())
        return;
    image.convertTo(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = line[x];
            const int alpha = qAlpha(pixel);
            if (alpha == 255)
                continue;
            const int paper = 255 * (255 - alpha);
            const auto mix = [alpha, paper](int ink) { return (ink * alpha + paper + 127) / 255; };
            line[x] = qRgb(mix(qRed(pixel)), mix(qGreen(pixel)), mix(qBlue(pixel)));
        }
    }
    image.reinterpretAsFormat(QImage::Format_RGB32);
}

QString pdfError(QPdfDocument::Error error)
{
    switch (error) {
    case QPdfDocument::Error::FileNotFound:
        return Tr::tr("The file cannot be opened.");
    case QPdfDocument::Error::InvalidFileFormat:
        return Tr::tr("The file is not a PDF, or it is damaged.");
    case QPdfDocument::Error::IncorrectPassword:
        return Tr::tr("The PDF is protected by a password.");
    case QPdfDocument::Error::UnsupportedSecurityScheme:
        return Tr::tr("The PDF is encrypted in a way that cannot be read.");
    default:
        return Tr::tr("The PDF cannot be read.");
    }
}

Drawing loadPdf(const QString &file, int page,
                const std::function<QSize(QSizeF natural)> &renderSize)
{
    Drawing drawing;
    QPdfDocument document;
    const QPdfDocument::Error error = document.load(file);
    if (error != QPdfDocument::Error::None) {
        drawing.error = pdfError(error);
        return drawing;
    }
    drawing.pages = document.pageCount();
    const int index = std::max(page, 1) - 1;
    if (index >= drawing.pages) {
        drawing.error = drawing.pages == 1
                            ? Tr::tr("The PDF has no page %1, only one.").arg(index + 1)
                            : Tr::tr("The PDF has no page %1, only %2.")
                                  .arg(index + 1)
                                  .arg(drawing.pages);
        return drawing;
    }
    drawing.size = document.pagePointSize(index);
    if (drawing.size.isEmpty()) {
        drawing.error = Tr::tr("Page %1 of the PDF has no size.").arg(index + 1);
        return drawing;
    }
    const QSize size = renderSize ? renderSize(drawing.size) : QSize();
    if (size.isEmpty())
        return drawing;
    // Annotations too, such as filled-in form fields: they belong on paper.
    QPdfDocumentRenderOptions options;
    options.setRenderFlags(QPdfDocumentRenderOptions::RenderFlag::Annotations);
    drawing.image = document.render(index, size, options);
    if (drawing.image.isNull()) {
        // Qt PDF gives no reason; most likely the image did not fit into memory.
        drawing.error = Tr::tr("Page %1 of the PDF cannot be rendered at %2 × %3 px.")
                            .arg(index + 1)
                            .arg(size.width())
                            .arg(size.height());
        return drawing;
    }
    // A page is a sheet of paper: what it leaves transparent is white.
    layOnWhite(drawing.image);
    return drawing;
}
#endif

} // namespace

bool canReadPdf()
{
#ifdef PK_WITH_QTPDF
    return true;
#else
    return false;
#endif
}

QStringList drawingSuffixes()
{
    QStringList suffixes{QStringLiteral("svg"), QStringLiteral("svgz")};
    if (canReadPdf())
        suffixes.prepend(QStringLiteral("pdf"));
    return suffixes;
}

bool isDrawingFile(const QString &file)
{
    return drawingSuffixes().contains(suffixOf(file));
}

Drawing loadDrawing(const QString &file, int page,
                    const std::function<QSize(QSizeF natural)> &renderSize)
{
#ifdef PK_WITH_QTPDF
    if (isPdfFile(file))
        return loadPdf(file, page, renderSize);
#else
    if (isPdfFile(file)) {
        Drawing drawing;
        drawing.error = Tr::tr("This build of Prokrustes cannot read PDF files.");
        return drawing;
    }
#endif
    return loadSvg(file, page, renderSize);
}

QSize drawingRenderSize(QSizeF natural, QSizeF minimum)
{
    if (natural.isEmpty())
        return {};
    double scale = 1.0;
    if (!minimum.isEmpty())
        scale = std::max(minimum.width() / natural.width(), minimum.height() / natural.height());
    double width = natural.width() * scale;
    double height = natural.height() * scale;
    if (width * height > kMaxDrawingPixels) {
        const double fit = std::sqrt(kMaxDrawingPixels / (width * height));
        return QSize(std::max(1, static_cast<int>(std::floor(width * fit))),
                     std::max(1, static_cast<int>(std::floor(height * fit))));
    }
    return QSize(std::max(1, static_cast<int>(std::ceil(width))),
                 std::max(1, static_cast<int>(std::ceil(height))));
}

} // namespace pk::render
