// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/imageregion.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QImageIOHandler>
#include <QImageReader>
#include <QPointF>
#include <QScopeGuard>
#include <QTransform>

#include <png.h>
#include <tiffio.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <vector>

namespace pk::render {
namespace {

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::render)
};

// As imageio.cpp: pictures decoded whole may take 4 GiB.
constexpr int kAllocationLimitMiB = 4096;
// A TIFF strip libtiff decodes at once may take this much; one larger, as in a file of one
// strip, would hold most of the picture, so Qt reads such a file instead.
constexpr qint64 kMaxStripBytes = qint64(256) * 1024 * 1024;

enum class Format { Jpeg, Png, Tiff, Other };

Format sniff(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return Format::Other;
    const QByteArray start = file.read(8);
    if (start.startsWith("\xFF\xD8\xFF"))
        return Format::Jpeg;
    if (start.startsWith("\x89PNG\r\n\x1A\n"))
        return Format::Png;
    if (start.startsWith("II*") || start.startsWith(QByteArrayView("MM\0*", 4)))
        return Format::Tiff;
    return Format::Other;
}

// The pixels of a picture as stored to those of the picture as shown: as Qt applies an
// orientation, first mirrored or flipped, then turned a quarter clockwise.
QTransform shownFromStored(QImageIOHandler::Transformations transformation, QSize stored)
{
    const double width = stored.width();
    const double height = stored.height();
    QTransform transform;
    if (transformation & QImageIOHandler::TransformationMirror)
        transform *= QTransform(-1, 0, 0, 1, width, 0);
    if (transformation & QImageIOHandler::TransformationFlip)
        transform *= QTransform(1, 0, 0, -1, 0, height);
    if (transformation & QImageIOHandler::TransformationRotate90)
        transform *= QTransform(0, 1, -1, 0, height, 0);
    return transform;
}

QImage shown(const QImage &stored, QImageIOHandler::Transformations transformation)
{
    QImage image = stored;
    const bool mirror = transformation & QImageIOHandler::TransformationMirror;
    const bool flip = transformation & QImageIOHandler::TransformationFlip;
    if (mirror || flip)
        image = image.transformed(QTransform::fromScale(mirror ? -1 : 1, flip ? -1 : 1));
    if (transformation & QImageIOHandler::TransformationRotate90)
        image = image.transformed(QTransform().rotate(90.0));
    return image;
}

// Shrinks rows of `channels` bytes a pixel by a whole factor: each pixel of the result
// is the average of a square of `factor` × `factor`, or what is left of one at the right
// and bottom edges.
class Shrinker
{
public:
    Shrinker(QSize size, int factor, int channels, QImage::Format format)
        : m_width(size.width())
        , m_factor(std::max(1, factor))
        , m_channels(channels)
        , m_result((size.width() + m_factor - 1) / m_factor,
                   (size.height() + m_factor - 1) / m_factor, format)
        , m_sums(m_factor > 1 ? static_cast<size_t>(m_result.width()) * m_channels : 0)
    {
    }

    bool isNull() const { return m_result.isNull(); }

    // A row of the picture's part, left to right; rows after the last are ignored.
    void addRow(const uchar *row)
    {
        if (m_row >= m_result.height())
            return;
        if (m_factor == 1) {
            std::memcpy(m_result.scanLine(m_row++), row,
                        static_cast<size_t>(m_width) * m_channels);
            return;
        }
        for (int x = 0; x < m_width; ++x) {
            quint32 *sum = &m_sums[static_cast<size_t>(x / m_factor) * m_channels];
            for (int c = 0; c < m_channels; ++c)
                sum[c] += row[x * m_channels + c];
        }
        if (++m_rowsAdded == m_factor)
            emitRow();
    }

    // The shrunk picture; a partial block of rows at the bottom counts as a row.
    QImage result()
    {
        if (m_factor > 1 && m_rowsAdded > 0)
            emitRow();
        return m_result;
    }

private:
    void emitRow()
    {
        uchar *out = m_result.scanLine(m_row++);
        for (int column = 0; column < m_result.width(); ++column) {
            const int across = std::min(m_factor, m_width - column * m_factor);
            const quint32 count = static_cast<quint32>(across * m_rowsAdded);
            for (int c = 0; c < m_channels; ++c) {
                quint32 &sum = m_sums[static_cast<size_t>(column) * m_channels + c];
                out[column * m_channels + c] = static_cast<uchar>((sum + count / 2) / count);
                sum = 0;
            }
        }
        m_rowsAdded = 0;
    }

    int m_width;
    int m_factor;
    int m_channels;
    QImage m_result;
    std::vector<quint32> m_sums;
    int m_row = 0;       // the next row of the result
    int m_rowsAdded = 0; // rows of the picture in the current block
};

// A part of a picture read by one of the readers below: its pixels as stored, shrunk by
// a whole factor, in the format decodedFormat() gives.
struct Decoded
{
    QImage image;
    QColorSpace colourSpace;
};

// The readers write pixels in the byte order of Format_RGB32 and
// Format_ARGB32_Premultiplied where those are blue, green, red and alpha, so that no copy
// in another format is needed; elsewhere red, green, blue and alpha.
constexpr bool kBgra = Q_BYTE_ORDER == Q_LITTLE_ENDIAN;
constexpr int kRed = kBgra ? 2 : 0;
constexpr int kBlue = kBgra ? 0 : 2;

QImage::Format decodedFormat(bool gray, bool alpha)
{
    if (gray)
        return QImage::Format_Grayscale8;
    if (kBgra)
        return alpha ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32;
    return alpha ? QImage::Format_RGBA8888_Premultiplied : QImage::Format_RGBX8888;
}

// Multiplies the alpha into the colours of pixels of four bytes, alpha last.
void premultiply(uchar *rgba, int pixels)
{
    for (int i = 0; i < pixels; ++i, rgba += 4) {
        const int alpha = rgba[3];
        for (int c = 0; c < 3; ++c)
            rgba[c] = static_cast<uchar>((rgba[c] * alpha + 127) / 255);
    }
}

// PNG, with libpng. Its errors jump back to setjmp(), past any C++ object made after it,
// so everything the reading needs is made before and kept here.
struct PngJob
{
    QFile file;
    QRect region; // in pixels as stored
    int factor = 1;
    png_structp png = nullptr;
    png_infop info = nullptr;
    QSize size;
    bool interlaced = false;
    std::vector<uchar> row;
    std::optional<Shrinker> shrinker;
    QColorSpace colourSpace;
    QString error;
};

void pngRead(png_structp png, png_bytep data, png_size_t length)
{
    auto *file = static_cast<QFile *>(png_get_io_ptr(png));
    if (file->read(reinterpret_cast<char *>(data), static_cast<qint64>(length))
        != static_cast<qint64>(length)) {
        png_error(png, "The file ends early.");
    }
}

[[noreturn]] void pngError(png_structp png, png_const_charp message)
{
    static_cast<PngJob *>(png_get_error_ptr(png))->error = QString::fromLatin1(message);
    png_longjmp(png, 1);
}

void pngWarning(png_structp, png_const_charp)
{
}

// As Qt's PNG reader sees the colour space: an embedded profile, sRGB, or a gamma with
// the sRGB primaries or those of the file.
QColorSpace pngColourSpace(png_structp png, png_infop info)
{
    if (png_get_valid(png, info, PNG_INFO_iCCP)) {
        png_charp name = nullptr;
        int compression = 0;
        png_bytep profile = nullptr;
        png_uint_32 length = 0;
        png_get_iCCP(png, info, &name, &compression, &profile, &length);
        const QColorSpace space = QColorSpace::fromIccProfile(
            QByteArray(reinterpret_cast<const char *>(profile), static_cast<qsizetype>(length)));
        if (space.isValid())
            return space;
    }
    if (png_get_valid(png, info, PNG_INFO_sRGB))
        return QColorSpace(QColorSpace::SRgb);
    double gamma = 0.0;
    if (png_get_gAMA(png, info, &gamma) && gamma > 0.0) {
        double whiteX = 0, whiteY = 0, redX = 0, redY = 0, greenX = 0, greenY = 0, blueX = 0,
               blueY = 0;
        if (png_get_cHRM(png, info, &whiteX, &whiteY, &redX, &redY, &greenX, &greenY, &blueX,
                         &blueY)) {
            const QColorSpace space(QPointF(whiteX, whiteY), QPointF(redX, redY),
                                    QPointF(greenX, greenY), QPointF(blueX, blueY),
                                    QColorSpace::TransferFunction::Gamma,
                                    static_cast<float>(1.0 / gamma));
            if (space.isValid())
                return space;
        }
        return QColorSpace(QColorSpace::Primaries::SRgb, static_cast<float>(1.0 / gamma));
    }
    return {};
}

// What the reading does between setjmp() and the jump back, in functions of their own, so
// that no variable of the function that calls setjmp() changes after it.
void decodePngHeader(PngJob &job)
{
    png_set_read_fn(job.png, &job.file, pngRead);
    png_read_info(job.png, job.info);
    png_uint_32 width = 0, height = 0;
    int bitDepth = 0, colourType = 0, interlace = 0;
    png_get_IHDR(job.png, job.info, &width, &height, &bitDepth, &colourType, &interlace,
                 nullptr, nullptr);
    job.size = QSize(static_cast<int>(width), static_cast<int>(height));
    job.interlaced = interlace != PNG_INTERLACE_NONE;
}

void decodePngRows(PngJob &job)
{
    png_structp png = job.png;
    png_infop info = job.info;
    const int bitDepth = png_get_bit_depth(png, info);
    const int colourType = png_get_color_type(png, info);
    job.colourSpace = pngColourSpace(png, info);
    if (colourType == PNG_COLOR_TYPE_PALETTE)
        png_set_palette_to_rgb(png);
    if (colourType == PNG_COLOR_TYPE_GRAY && bitDepth < 8)
        png_set_expand_gray_1_2_4_to_8(png);
    bool alpha = (colourType & PNG_COLOR_MASK_ALPHA) != 0;
    if (png_get_valid(png, info, PNG_INFO_tRNS)) {
        png_set_tRNS_to_alpha(png);
        alpha = true;
    }
    if (bitDepth == 16)
        png_set_scale_16(png);
    bool gray = (colourType & PNG_COLOR_MASK_COLOR) == 0;
    if (gray && alpha) {
        png_set_gray_to_rgb(png);
        gray = false;
    }
    if (!gray && kBgra)
        png_set_bgr(png);
    if (!gray && !alpha)
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    png_read_update_info(png, info);
    const int channels = gray ? 1 : 4;
    if (png_get_rowbytes(png, info) != static_cast<size_t>(job.size.width()) * channels)
        png_error(png, "Unexpected row size.");
    job.row.resize(png_get_rowbytes(png, info));
    job.shrinker.emplace(job.region.size(), job.factor, channels, decodedFormat(gray, alpha));
    if (job.shrinker->isNull())
        png_error(png, "Out of memory.");
    const int offset = job.region.left() * channels;
    for (int y = 0; y <= job.region.bottom(); ++y) {
        png_read_row(png, job.row.data(), nullptr);
        if (y < job.region.top())
            continue;
        if (alpha)
            premultiply(job.row.data() + offset, job.region.width());
        job.shrinker->addRow(job.row.data() + offset);
    }
}

// The functions that call setjmp() hold no object with a destructor, which is what MSVC
// warns about.
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4611)
#endif

bool pngHeader(PngJob &job)
{
    if (setjmp(png_jmpbuf(job.png)))
        return false;
    decodePngHeader(job);
    return true;
}

bool pngRows(PngJob &job)
{
    if (setjmp(png_jmpbuf(job.png)))
        return false;
    decodePngRows(job);
    return true;
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif

QSize pngSize(const QString &path, bool *interlaced = nullptr)
{
    PngJob job;
    job.file.setFileName(path);
    if (!job.file.open(QIODevice::ReadOnly))
        return {};
    job.png = png_create_read_struct(PNG_LIBPNG_VER_STRING, &job, pngError, pngWarning);
    if (!job.png)
        return {};
    job.info = png_create_info_struct(job.png);
    const auto destroy = qScopeGuard([&] { png_destroy_read_struct(&job.png, &job.info, nullptr); });
    if (!job.info || !pngHeader(job))
        return {};
    if (interlaced)
        *interlaced = job.interlaced;
    return job.size;
}

// nullopt when the file is interlaced or cannot be read this way; Qt reads it then.
std::optional<Decoded> readPng(const QString &path, const QRect &region, int factor)
{
    PngJob job;
    job.file.setFileName(path);
    job.region = region;
    job.factor = factor;
    if (!job.file.open(QIODevice::ReadOnly))
        return std::nullopt;
    job.png = png_create_read_struct(PNG_LIBPNG_VER_STRING, &job, pngError, pngWarning);
    if (!job.png)
        return std::nullopt;
    job.info = png_create_info_struct(job.png);
    const auto destroy = qScopeGuard([&] { png_destroy_read_struct(&job.png, &job.info, nullptr); });
    if (!job.info || !pngHeader(job) || job.interlaced
        || !QRect(QPoint(), job.size).contains(region) || !pngRows(job)) {
        return std::nullopt;
    }
    return Decoded{job.shrinker->result(), job.colourSpace};
}

// TIFF, with libtiff, through the file, so that names in any script open on Windows too.
tmsize_t tiffRead(thandle_t handle, void *data, tmsize_t size)
{
    return static_cast<tmsize_t>(static_cast<QFile *>(handle)->read(static_cast<char *>(data), size));
}

tmsize_t tiffWrite(thandle_t, void *, tmsize_t)
{
    return 0;
}

toff_t tiffSeek(thandle_t handle, toff_t offset, int whence)
{
    auto *file = static_cast<QFile *>(handle);
    const auto signedOffset = static_cast<qint64>(offset);
    qint64 position = signedOffset;
    if (whence == SEEK_CUR)
        position = file->pos() + signedOffset;
    else if (whence == SEEK_END)
        position = file->size() + signedOffset;
    return file->seek(position) ? static_cast<toff_t>(position) : static_cast<toff_t>(-1);
}

int tiffClose(thandle_t)
{
    return 0;
}

toff_t tiffSize(thandle_t handle)
{
    return static_cast<toff_t>(static_cast<QFile *>(handle)->size());
}

int tiffMap(thandle_t, void **, toff_t *)
{
    return 0;
}

void tiffUnmap(thandle_t, void *, toff_t)
{
}

// libtiff reports to the console unless told otherwise; failures show as results here.
void quietTiff()
{
    static std::once_flag once;
    std::call_once(once, [] {
        TIFFSetWarningHandler(nullptr);
        TIFFSetErrorHandler(nullptr);
    });
}

// An open TIFF file whose first picture libtiff can turn into RGB and that is stored the
// way it is shown, in strips small enough or in tiles.
class TiffFile
{
public:
    explicit TiffFile(const QString &path)
        : m_file(path)
    {
        quietTiff();
        if (!m_file.open(QIODevice::ReadOnly))
            return;
        m_tiff = TIFFClientOpen("prokrustes", "rm", &m_file, tiffRead, tiffWrite, tiffSeek,
                                tiffClose, tiffSize, tiffMap, tiffUnmap);
        if (!m_tiff)
            return;
        uint32_t width = 0, height = 0;
        TIFFGetField(m_tiff, TIFFTAG_IMAGEWIDTH, &width);
        TIFFGetField(m_tiff, TIFFTAG_IMAGELENGTH, &height);
        m_size = QSize(static_cast<int>(width), static_cast<int>(height));
        uint16_t orientation = ORIENTATION_TOPLEFT;
        TIFFGetFieldDefaulted(m_tiff, TIFFTAG_ORIENTATION, &orientation);
        uint16_t photometric = PHOTOMETRIC_MINISBLACK;
        TIFFGetFieldDefaulted(m_tiff, TIFFTAG_PHOTOMETRIC, &photometric);
        uint16_t extra = 0;
        uint16_t *extraTypes = nullptr;
        TIFFGetFieldDefaulted(m_tiff, TIFFTAG_EXTRASAMPLES, &extra, &extraTypes);
        m_alpha = extra > 0;
        m_gray = !m_alpha
                 && (photometric == PHOTOMETRIC_MINISBLACK || photometric == PHOTOMETRIC_MINISWHITE);
        char message[1024] = {};
        m_streams = !m_size.isEmpty() && orientation == ORIENTATION_TOPLEFT
                    && photometric != PHOTOMETRIC_SEPARATED && TIFFRGBAImageOK(m_tiff, message);
        if (m_streams && !TIFFIsTiled(m_tiff)) {
            uint32_t rowsPerStrip = height;
            TIFFGetFieldDefaulted(m_tiff, TIFFTAG_ROWSPERSTRIP, &rowsPerStrip);
            m_rowsPerStrip = std::min(rowsPerStrip, height);
            m_streams = qint64(m_rowsPerStrip) * width * 4 <= kMaxStripBytes;
        }
    }

    ~TiffFile()
    {
        if (m_tiff)
            TIFFClose(m_tiff);
    }

    TiffFile(const TiffFile &) = delete;
    TiffFile &operator=(const TiffFile &) = delete;

    QSize size() const { return m_size; }
    bool streams() const { return m_streams; }

    std::optional<Decoded> read(const QRect &region, int factor)
    {
        if (!m_streams || !QRect(QPoint(), m_size).contains(region))
            return std::nullopt;
        Decoded decoded;
        uint32_t iccLength = 0;
        void *icc = nullptr;
        if (TIFFGetField(m_tiff, TIFFTAG_ICCPROFILE, &iccLength, &icc) && icc) {
            decoded.colourSpace = QColorSpace::fromIccProfile(
                QByteArray(static_cast<const char *>(icc), static_cast<qsizetype>(iccLength)));
        }
        const int channels = m_gray ? 1 : 4;
        Shrinker shrinker(region.size(), factor, channels, decodedFormat(m_gray, m_alpha));
        if (shrinker.isNull())
            return std::nullopt;
        std::vector<uchar> row(static_cast<size_t>(region.width()) * channels);
        // A row of the region in libtiff's packed RGBA, which already has the alpha
        // multiplied in.
        const auto add = [&](const uint32_t *pixels) {
            uchar *out = row.data();
            for (int x = 0; x < region.width(); ++x) {
                const uint32_t pixel = pixels[x];
                if (m_gray) {
                    *out++ = static_cast<uchar>(TIFFGetR(pixel));
                } else {
                    out[kRed] = static_cast<uchar>(TIFFGetR(pixel));
                    out[1] = static_cast<uchar>(TIFFGetG(pixel));
                    out[kBlue] = static_cast<uchar>(TIFFGetB(pixel));
                    out[3] = m_alpha ? static_cast<uchar>(TIFFGetA(pixel)) : uchar(0xFF);
                    out += 4;
                }
            }
            shrinker.addRow(row.data());
        };
        const auto height = static_cast<uint32_t>(m_size.height());
        const auto width = static_cast<uint32_t>(m_size.width());
        const auto left = static_cast<uint32_t>(region.left());
        const auto top = static_cast<uint32_t>(region.top());
        const auto right = static_cast<uint32_t>(region.right());
        const auto bottom = static_cast<uint32_t>(region.bottom());
        if (TIFFIsTiled(m_tiff)) {
            uint32_t tileWidth = 0, tileHeight = 0;
            TIFFGetField(m_tiff, TIFFTAG_TILEWIDTH, &tileWidth);
            TIFFGetField(m_tiff, TIFFTAG_TILELENGTH, &tileHeight);
            if (tileWidth == 0 || tileHeight == 0)
                return std::nullopt;
            std::vector<uint32_t> tile(size_t(tileWidth) * tileHeight);
            std::vector<uint32_t> band(size_t(region.width()) * tileHeight);
            for (uint32_t tileTop = top / tileHeight * tileHeight; tileTop <= bottom;
                 tileTop += tileHeight) {
                const uint32_t rows = std::min(tileHeight, height - tileTop);
                for (uint32_t tileLeft = left / tileWidth * tileWidth; tileLeft <= right;
                     tileLeft += tileWidth) {
                    if (!TIFFReadRGBATile(m_tiff, tileLeft, tileTop, tile.data()))
                        return std::nullopt;
                    const uint32_t from = std::max(tileLeft, left);
                    const uint32_t to = std::min({tileLeft + tileWidth, width, right + 1});
                    // The tile's rows are bottom up.
                    for (uint32_t r = 0; r < rows; ++r) {
                        const uint32_t *source =
                            tile.data() + size_t(tileHeight - 1 - r) * tileWidth;
                        std::copy(source + (from - tileLeft), source + (to - tileLeft),
                                  band.data() + size_t(r) * region.width() + (from - left));
                    }
                }
                for (uint32_t r = 0; r < rows; ++r) {
                    const uint32_t y = tileTop + r;
                    if (y >= top && y <= bottom)
                        add(band.data() + size_t(r) * region.width());
                }
            }
        } else {
            std::vector<uint32_t> strip(size_t(width) * m_rowsPerStrip);
            for (uint32_t stripTop = top / m_rowsPerStrip * m_rowsPerStrip; stripTop <= bottom;
                 stripTop += m_rowsPerStrip) {
                if (!TIFFReadRGBAStrip(m_tiff, stripTop, strip.data()))
                    return std::nullopt;
                const uint32_t rows = std::min(m_rowsPerStrip, height - stripTop);
                // The strip's rows are bottom up.
                for (uint32_t r = 0; r < rows; ++r) {
                    const uint32_t y = stripTop + r;
                    if (y >= top && y <= bottom)
                        add(strip.data() + size_t(rows - 1 - r) * width + left);
                }
            }
        }
        decoded.image = shrinker.result();
        return decoded;
    }

private:
    QFile m_file;
    TIFF *m_tiff = nullptr;
    QSize m_size;
    bool m_alpha = false;
    bool m_gray = false;
    bool m_streams = false;
    uint32_t m_rowsPerStrip = 0;
};

// The picture's size as stored and its orientation, from its header.
struct Header
{
    Format format = Format::Other;
    QSize stored;
    QImageIOHandler::Transformations transformation;
};

Header readHeader(const QString &path)
{
    Header header;
    header.format = sniff(path);
    QImageReader reader(path);
    header.stored = reader.size();
    header.transformation = reader.transformation();
    if (header.format == Format::Png && !header.stored.isValid())
        header.stored = pngSize(path);
    if (header.format == Format::Tiff && !header.stored.isValid())
        header.stored = TiffFile(path).size();
    return header;
}

} // namespace

bool readsRegions(const QString &path)
{
    switch (sniff(path)) {
    case Format::Jpeg:
        return true;
    case Format::Png: {
        bool interlaced = true;
        return pngSize(path, &interlaced).isValid() && !interlaced;
    }
    case Format::Tiff:
        return TiffFile(path).streams();
    case Format::Other:
        return false;
    }
    return false;
}

QImage readImageRegion(const QString &path, const QRect &region, QSize size, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return QImage();
    };
    const Header header = readHeader(path);
    if (header.stored.isEmpty()) {
        // A format without the size in its header: decoded whole, as Qt shows it.
        QImageReader reader(path);
        reader.setAutoTransform(true);
        reader.setAllocationLimit(kAllocationLimitMiB);
        QImage whole = reader.read();
        if (whole.isNull())
            return fail(reader.errorString());
        const QRect part = region.intersected(whole.rect());
        if (part.isEmpty())
            return fail(Tr::tr("The part asked for lies outside the picture."));
        whole = whole.copy(part);
        if (!size.isEmpty() && size.width() <= part.width() && size.height() <= part.height()
            && size != part.size()) {
            whole = whole.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        return whole;
    }
    const QTransform toShown = shownFromStored(header.transformation, header.stored);
    const QRect shownRect = toShown.mapRect(QRectF(QPointF(), QSizeF(header.stored))).toRect();
    const QRect part = region.intersected(shownRect);
    if (part.isEmpty())
        return fail(Tr::tr("The part asked for lies outside the picture."));
    if (size.isEmpty() || size.width() > part.width() || size.height() > part.height())
        size = part.size();
    // The same part of the picture as stored, and its size there.
    const QRect storedPart =
        toShown.inverted().mapRect(QRectF(part)).toAlignedRect().intersected(
            QRect(QPoint(), header.stored));
    const bool turned = header.transformation & QImageIOHandler::TransformationRotate90;
    const QSize storedSize = turned ? size.transposed() : size;

    QImage image;
    if (header.format == Format::Png || header.format == Format::Tiff) {
        // A whole factor no larger than the scale, so that at most a smooth halving is left.
        const int factor = std::max(1, std::min(storedPart.width() / storedSize.width(),
                                                storedPart.height() / storedSize.height()));
        std::optional<Decoded> decoded;
        if (header.format == Format::Png)
            decoded = readPng(path, storedPart, factor);
        else if (header.transformation == QImageIOHandler::TransformationNone)
            decoded = TiffFile(path).read(storedPart, factor);
        if (decoded) {
            image = decoded->image;
            const bool gray = image.format() == QImage::Format_Grayscale8;
            // The last column and row of blocks may hold fewer of the picture's pixels than
            // the others: the image is scaled as if they held as many, and cut where the
            // picture ends.
            const QSize over(qRound(double(image.width()) * storedSize.width() * factor
                                    / storedPart.width()),
                             qRound(double(image.height()) * storedSize.height() * factor
                                    / storedPart.height()));
            if (image.size() != over)
                image = image.scaled(over, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (image.size() != storedSize)
                image = image.copy(QRect(QPoint(), storedSize));
            if (gray)
                image = image.convertToFormat(QImage::Format_Grayscale8);
            else if (image.hasAlphaChannel())
                image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            else
                image = image.convertToFormat(QImage::Format_RGB32);
            image.setColorSpace(decoded->colourSpace);
        }
    }
    if (image.isNull()) {
        QImageReader reader(path);
        reader.setAutoTransform(false);
        reader.setAllocationLimit(kAllocationLimitMiB);
        // Qt's JPEG reader cuts and scales as it decodes, some plugins scale; the reader
        // does the rest after decoding, except cutting for a plugin that scales.
        const bool whole = storedPart == QRect(QPoint(), header.stored);
        const bool cuts = reader.supportsOption(QImageIOHandler::ClipRect);
        if (whole || cuts) {
            if (!whole)
                reader.setClipRect(storedPart);
            if (storedSize != storedPart.size())
                reader.setScaledSize(storedSize);
        }
        image = reader.read();
        if (image.isNull())
            return fail(reader.errorString());
        if (!whole && !cuts)
            image = image.copy(storedPart);
        if (image.size() != storedSize)
            image = image.scaled(storedSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return shown(image, header.transformation);
}

} // namespace pk::render
