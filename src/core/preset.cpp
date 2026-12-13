// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/preset.h"

#include "core/adjust.h"
#include "core/paper.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonValue>
#include <QLatin1StringView>

#include <algorithm>
#include <cmath>
#include <set>
#include <span>
#include <utility>

namespace pk::core {
namespace {

const QString kFormat = QStringLiteral("prokrustes-preset");

// Gives this file tr(), with a context lupdate can see.
struct Tr
{
    Q_DECLARE_TR_FUNCTIONS(pk::core::LayoutPreset)
};

template <typename T>
struct Choice
{
    const char *key;
    T value;
};

constexpr Choice<LayoutMode> kModes[] = {
    {"poster", LayoutMode::Poster},
    {"photo", LayoutMode::Photo},
    {"grid", LayoutMode::Grid},
    {"contact", LayoutMode::Contact},
    {"booklet", LayoutMode::Booklet},
};

constexpr Choice<OrientationMode> kOrientations[] = {
    {"auto", OrientationMode::Auto},
    {"portrait", OrientationMode::Portrait},
    {"landscape", OrientationMode::Landscape},
};

constexpr Choice<PosterSizing> kPosterSizings[] = {
    {"width", PosterSizing::Width},
    {"height", PosterSizing::Height},
    {"sheets", PosterSizing::Sheets},
};

constexpr Choice<PhotoSizing> kPhotoSizings[] = {
    {"fit", PhotoSizing::FitPage},
    {"fill", PhotoSizing::FillPage},
    {"exact", PhotoSizing::Exact},
};

constexpr Choice<int> kAlignments[] = {
    {"centre", Qt::AlignCenter},
    {"center", Qt::AlignCenter}, // read, never written
    {"top-left", Qt::AlignTop | Qt::AlignLeft},
    {"top", Qt::AlignTop | Qt::AlignHCenter},
    {"top-right", Qt::AlignTop | Qt::AlignRight},
    {"left", Qt::AlignVCenter | Qt::AlignLeft},
    {"right", Qt::AlignVCenter | Qt::AlignRight},
    {"bottom-left", Qt::AlignBottom | Qt::AlignLeft},
    {"bottom", Qt::AlignBottom | Qt::AlignHCenter},
    {"bottom-right", Qt::AlignBottom | Qt::AlignRight},
};

constexpr Choice<GridCells> kGridCells[] = {
    {"count", GridCells::Count},
    {"size", GridCells::Size},
    {"placed", GridCells::Placed},
};
// A contact sheet's cells are not placed: an overview has no labels to hit.
constexpr Choice<GridCells> kContactCells[] = {
    {"count", GridCells::Count},
    {"size", GridCells::Size},
};

constexpr Choice<CellSizing> kCellSizings[] = {
    {"fill", CellSizing::Fill},
    {"fit", CellSizing::Fit},
};

constexpr Choice<BackImages> kBackImages[] = {
    {"none", BackImages::None},
    {"last", BackImages::Last},
    {"pairs", BackImages::Pairs},
};

constexpr Choice<DuplexFlip> kDuplexFlips[] = {
    {"long-edge", DuplexFlip::LongEdge},
    {"short-edge", DuplexFlip::ShortEdge},
};

constexpr Choice<Binding> kBindings[] = {
    {"saddle", Binding::SaddleStitch},
    {"signatures", Binding::Signatures},
};

constexpr Choice<BindingEdge> kBindingEdges[] = {
    {"left", BindingEdge::Left},
    {"right", BindingEdge::Right},
};

constexpr Choice<CaptionContent> kCaptionContents[] = {
    {"name", CaptionContent::FileName},
    {"date", CaptionContent::DateTaken},
    {"name-date", CaptionContent::NameAndDate},
    {"text", CaptionContent::Text},
    {"none", CaptionContent::None}, // read, never written: a caption that is off is left out
};

constexpr Choice<TextInk> kTextInks[] = {
    {"white", TextInk::White},
    {"black", TextInk::Black},
    {"black-on-white", TextInk::BlackOnPaper},
};

// Watermarks are white or black.
constexpr Choice<TextInk> kWatermarkInks[] = {
    {"white", TextInk::White},
    {"black", TextInk::Black},
};

constexpr Choice<TextFit> kTextFits[] = {
    {"shrink", TextFit::Shrink},
    {"wrap", TextFit::Wrap},
    {"clip", TextFit::Clip},
};

constexpr Choice<RenderingIntent> kIntents[] = {
    {"perceptual", RenderingIntent::Perceptual},
    {"relative", RenderingIntent::RelativeColorimetric},
    {"saturation", RenderingIntent::Saturation},
    {"absolute", RenderingIntent::AbsoluteColorimetric},
};

constexpr Choice<bool> kColourOutputs[] = {
    {"rgb", false},
    {"cmyk", true},
};

template <typename T>
QString keyOf(std::span<const Choice<T>> choices, T value)
{
    for (const Choice<T> &choice : choices) {
        if (choice.value == value)
            return QString::fromLatin1(choice.key);
    }
    return QString::fromLatin1(choices.front().key);
}

template <typename T>
std::optional<T> valueOf(std::span<const Choice<T>> choices, QStringView key)
{
    for (const Choice<T> &choice : choices) {
        if (key.compare(QLatin1StringView(choice.key), Qt::CaseInsensitive) == 0)
            return choice.value;
    }
    return std::nullopt;
}

template <typename T>
QStringList keysOf(std::span<const Choice<T>> choices)
{
    QStringList keys;
    for (const Choice<T> &choice : choices)
        keys << QString::fromLatin1(choice.key);
    return keys;
}

// A full alignment, so it compares with the table: a missing direction is centred.
int completeAlignment(Qt::Alignment alignment)
{
    if (!(alignment & Qt::AlignHorizontal_Mask))
        alignment |= Qt::AlignHCenter;
    if (!(alignment & Qt::AlignVertical_Mask))
        alignment |= Qt::AlignVCenter;
    return static_cast<int>(alignment);
}

// "10 mm", "101.6 mm", "0 mm": a tenth of a micrometre is finer than any printer.
QString millimetres(double pt)
{
    QString text = QString::number(ptToMm(pt), 'f', 4);
    while (text.endsWith(u'0'))
        text.chop(1);
    if (text.endsWith(u'.'))
        text.chop(1);
    return text == u"-0" ? QStringLiteral("0") : text;
}

QString lengthText(double pt)
{
    return millimetres(pt) + QStringLiteral(" mm");
}

QString sizeText(QSizeF size)
{
    return QStringLiteral("%1 x %2 mm").arg(millimetres(size.width()), millimetres(size.height()));
}

QString paperText(QSizeF size)
{
    if (const PaperFormat *format = findPaperFormat(size))
        return QString::fromLatin1(format->key);
    return sizeText(size);
}

QJsonObject cellsToJson(const CellSettings &cells)
{
    QJsonObject json;
    json[u"cells"] = keyOf<GridCells>(kGridCells, cells.cells);
    if (cells.cells != GridCells::Size) {
        json[u"columns"] = cells.columns;
        json[u"rows"] = cells.rows;
    }
    if (cells.cells != GridCells::Count)
        json[u"cell"] = sizeText(cells.cellSize);
    if (cells.cells == GridCells::Placed) {
        json[u"firstCell"] = QJsonObject{
            {QStringLiteral("left"), lengthText(cells.firstCell.x())},
            {QStringLiteral("top"), lengthText(cells.firstCell.y())},
        };
    }
    json[u"gap"] = lengthText(cells.columnGap);
    // Left out when the same, so files stay as versions before it wrote them.
    if (cells.rowGap != cells.columnGap)
        json[u"rowGap"] = lengthText(cells.rowGap);
    return json;
}

QJsonObject modeToJson(const LayoutPreset &preset)
{
    QJsonObject json;
    switch (preset.mode) {
    case LayoutMode::Poster: {
        const PosterSettings &poster = preset.poster;
        json[u"sizing"] = keyOf<PosterSizing>(kPosterSizings, poster.sizing);
        if (poster.sizing == PosterSizing::Width) {
            json[u"width"] = lengthText(poster.length);
        } else if (poster.sizing == PosterSizing::Height) {
            json[u"height"] = lengthText(poster.length);
        } else {
            json[u"columns"] = poster.columns;
            json[u"rows"] = poster.rows;
        }
        json[u"overlap"] = lengthText(poster.overlap);
        // Left out when off, so files stay as versions before it wrote them.
        if (poster.assemblySheet)
            json[u"assemblySheet"] = true;
        break;
    }
    case LayoutMode::Photo: {
        const PhotoSettings &photo = preset.photo;
        json[u"sizing"] = keyOf<PhotoSizing>(kPhotoSizings, photo.sizing);
        if (photo.sizing == PhotoSizing::Exact)
            json[u"size"] = sizeText(photo.exactSize);
        json[u"align"] = keyOf<int>(kAlignments, completeAlignment(photo.alignment));
        break;
    }
    case LayoutMode::Grid:
        json = cellsToJson(preset.grid.cells);
        json[u"sizing"] = keyOf<CellSizing>(kCellSizings, preset.grid.sizing);
        json[u"autoRotate"] = preset.grid.autoRotate;
        // Left out when off, so files stay as versions before it wrote them.
        if (preset.grid.mixedOrientation)
            json[u"mixedOrientation"] = true;
        if (preset.grid.copies == kFillSheet)
            json[u"copies"] = QStringLiteral("fill");
        else if (preset.grid.copies != 1)
            json[u"copies"] = preset.grid.copies;
        if (const BackSettings &backs = preset.grid.backs; backs.isOn()) {
            QJsonObject object{
                {QStringLiteral("images"), keyOf<BackImages>(kBackImages, backs.images)},
                {QStringLiteral("flip"), keyOf<DuplexFlip>(kDuplexFlips, backs.flip)},
            };
            if (backs.offset.x() != 0.0)
                object[u"right"] = lengthText(backs.offset.x());
            if (backs.offset.y() != 0.0)
                object[u"down"] = lengthText(backs.offset.y());
            json[u"backs"] = object;
        }
        break;
    case LayoutMode::Contact:
        json = cellsToJson(preset.contact.cells);
        json[u"captions"] = preset.contact.captions;
        if (!preset.contact.title.isEmpty())
            json[u"title"] = preset.contact.title;
        break;
    case LayoutMode::Booklet: {
        const BookletSettings &booklet = preset.booklet;
        json[u"binding"] = keyOf<Binding>(kBindings, booklet.binding);
        if (booklet.binding == Binding::Signatures)
            json[u"sheetsPerSignature"] = booklet.sheetsPerSignature;
        if (booklet.paperThickness != 0.0)
            json[u"paperThickness"] = lengthText(booklet.paperThickness);
        // Left out when not set, so files stay as versions before them wrote them.
        if (booklet.edge != BindingEdge::Left)
            json[u"bindingEdge"] = keyOf<BindingEdge>(kBindingEdges, booklet.edge);
        if (booklet.folds != 1)
            json[u"folds"] = booklet.folds;
        if (!booklet.pageSize.isEmpty())
            json[u"pageSize"] = paperText(booklet.pageSize);
        break;
    }
    }
    return json;
}

// Reads the values of one JSON object; the first value of the wrong kind becomes the error
// and the rest keep their defaults.
class Reader
{
public:
    Reader(const QJsonObject &json, QString path, QString *error)
        : m_json(json)
        , m_path(std::move(path))
        , m_error(error)
    {
    }

    Reader nested(const char *key) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (!value.isUndefined() && !value.isObject())
            fail(key, Tr::tr("must be an object"));
        return Reader(value.toObject(), m_path + QLatin1StringView(key) + u'.', m_error);
    }

    bool has(const char *key) const { return m_json.contains(QLatin1StringView(key)); }

    // The objects of the array `key`, at most `maximum` of them, each read as "key[1].",
    // "key[2]." and so on; none when it is missing or no such array.
    std::vector<Reader> objects(const char *key, int maximum) const
    {
        std::vector<Reader> readers;
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return readers;
        const QJsonArray array = value.toArray();
        const bool objects = std::all_of(array.begin(), array.end(),
                                         [](const QJsonValue &item) { return item.isObject(); });
        if (!value.isArray() || !objects) {
            fail(key, Tr::tr("must be a list of objects"));
            return readers;
        }
        if (array.size() > maximum) {
            fail(key, Tr::tr("may have at most %1 entries").arg(maximum));
            return readers;
        }
        for (qsizetype i = 0; i < array.size(); ++i) {
            readers.emplace_back(array.at(i).toObject(),
                                 m_path + QStringLiteral("%1[%2].")
                                              .arg(QLatin1StringView(key))
                                              .arg(i + 1),
                                 m_error);
        }
        return readers;
    }

    void colour(const char *key, quint32 &target) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return;
        if (const std::optional<quint32> rgb = colourFromKey(value.toString());
            value.isString() && rgb) {
            target = *rgb;
            return;
        }
        fail(key, Tr::tr("must be a colour such as \"#1d4e89\""));
    }

    void length(const char *key, double &target, double minimum, double maximum) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return;
        std::optional<double> length;
        if (value.isString())
            length = parseLength(value.toString());
        else if (value.isDouble() && value.toDouble() >= 0.0)
            length = mmToPt(value.toDouble());
        checkLength(key, length, minimum, maximum, target,
                    Tr::tr("must be a length such as \"10 mm\""));
    }

    // A length that may be negative, such as "-0.5 mm", from -limit to limit.
    void signedLength(const char *key, double &target, double limit) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return;
        std::optional<double> length;
        if (value.isString())
            length = parseSignedLength(value.toString());
        else if (value.isDouble())
            length = mmToPt(value.toDouble());
        checkLength(key, length, -limit, limit, target,
                    Tr::tr("must be a length such as \"-0.5 mm\""));
    }

    // A size whose sides lie from `minimum` to `maximum`.
    void size(const char *key, QSizeF &target, double minimum, double maximum) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return;
        const std::optional<QSizeF> size =
            value.isString() ? parsePaperSize(value.toString()) : std::nullopt;
        if (!size) {
            fail(key, Tr::tr("must be a size such as \"100 x 150 mm\""));
        } else if (!withinLimits(size->width(), minimum, maximum)
                   || !withinLimits(size->height(), minimum, maximum)) {
            fail(key, Tr::tr("must be a size with sides from %1 to %2")
                          .arg(lengthText(minimum), lengthText(maximum)));
        } else {
            target = *size;
        }
    }

    void count(const char *key, int &target, int minimum, int maximum) const
    {
        if (!whole(key, target, minimum, maximum))
            fail(key, Tr::tr("must be a whole number from %1 to %2").arg(minimum).arg(maximum));
    }

    // A number of copies, or "fill" for kFillSheet (copiesFromText()).
    void copies(const char *key, int &target) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return;
        const std::optional<int> copies = value.isString() ? copiesFromText(value.toString())
                                                           : std::optional<int>();
        if (copies)
            target = *copies;
        else if (value.isString() || !whole(key, target, 1, kMaxCopies))
            fail(key, Tr::tr("must be a whole number from 1 to %1, or \"fill\"").arg(kMaxCopies));
    }

    void number(const char *key, double &target, double minimum, double maximum) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return;
        const double number = value.toDouble(-1.0);
        if (value.isDouble() && number >= minimum && number <= maximum)
            target = number;
        else
            fail(key, Tr::tr("must be a number from %1 to %2").arg(minimum).arg(maximum));
    }

    void flag(const char *key, bool &target) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return;
        if (value.isBool())
            target = value.toBool();
        else
            fail(key, Tr::tr("must be true or false"));
    }

    void text(const char *key, QString &target) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return;
        if (value.isString())
            target = value.toString();
        else
            fail(key, Tr::tr("must be text"));
    }

    template <typename T>
    void choice(const char *key, std::span<const Choice<T>> choices, T &target) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return;
        if (const std::optional<T> chosen = valueOf(choices, value.toString());
            value.isString() && chosen) {
            target = *chosen;
            return;
        }
        fail(key, Tr::tr("must be one of %1").arg(keysOf(choices).join(QStringLiteral(", "))));
    }

    // False when the value is there but no whole number from minimum to maximum.
    bool whole(const char *key, int &target, int minimum, int maximum) const
    {
        const QJsonValue value = m_json.value(QLatin1StringView(key));
        if (value.isUndefined())
            return true;
        const double number = value.toDouble(-1.0);
        if (!value.isDouble() || number < minimum || number > maximum
            || number != std::floor(number)) {
            return false;
        }
        target = static_cast<int>(number);
        return true;
    }

    void checkLength(const char *key, std::optional<double> length, double minimum,
                     double maximum, double &target, const QString &notLength) const
    {
        if (!length || !std::isfinite(*length))
            fail(key, notLength);
        else if (!withinLimits(*length, minimum, maximum))
            fail(key, Tr::tr("must be a length from %1 to %2")
                          .arg(lengthText(minimum), lengthText(maximum)));
        else
            target = *length;
    }

    void fail(const char *key, const QString &problem) const
    {
        if (m_error->isEmpty())
            *m_error = QStringLiteral("\"%1%2\" %3").arg(m_path, QLatin1StringView(key), problem);
    }

private:
    QJsonObject m_json;
    QString m_path; // "poster." for values inside the poster's object
    QString *m_error;
};

void readCells(const Reader &reader, CellSettings &cells, std::span<const Choice<GridCells>> kinds,
               int maximumCount, double maximumGap)
{
    reader.choice<GridCells>("cells", kinds, cells.cells);
    reader.count("columns", cells.columns, 1, maximumCount);
    reader.count("rows", cells.rows, 1, maximumCount);
    reader.size("cell", cells.cellSize, kMinCellSide, kMaxCellSide);
    reader.length("gap", cells.columnGap, 0.0, maximumGap);
    cells.rowGap = cells.columnGap;
    reader.length("rowGap", cells.rowGap, 0.0, maximumGap);
    const Reader first = reader.nested("firstCell");
    first.length("left", cells.firstCell.rx(), 0.0, kMaxCellOffset);
    first.length("top", cells.firstCell.ry(), 0.0, kMaxCellOffset);
}

void readFields(const Reader &reader, FieldSettings &settings)
{
    for (const Reader &entry : reader.objects("fields", kMaxFields)) {
        TextField field;
        entry.text("text", field.text);
        double x = field.box.x(), y = field.box.y();
        double width = field.box.width(), height = field.box.height();
        entry.length("x", x, 0.0, kMaxFieldSide);
        entry.length("y", y, 0.0, kMaxFieldSide);
        entry.length("width", width, kMinFieldSide, kMaxFieldSide);
        entry.length("height", height, kMinFieldSide, kMaxFieldSide);
        field.box = QRectF(x, y, width, height);
        entry.text("font", field.family);
        field.family = field.family.trimmed();
        entry.number("size", field.size, kMinFieldSize, kMaxFieldSize);
        entry.flag("bold", field.bold);
        entry.flag("italic", field.italic);
        entry.colour("colour", field.colour);
        int alignment = completeAlignment(field.alignment);
        entry.choice<int>("align", kAlignments, alignment);
        field.alignment = Qt::Alignment(alignment);
        entry.choice<TextFit>("fit", kTextFits, field.fit);
        settings.fields.push_back(field);
    }
    const Reader numbering = reader.nested("numbering");
    numbering.count("start", settings.numbering.start, 0, kMaxNumberStart);
    numbering.count("step", settings.numbering.step, 1, kMaxNumberStep);
    numbering.count("digits", settings.numbering.digits, 0, kMaxNumberDigits);
    reader.text("pictureColumn", settings.pictureColumn);
    settings.pictureColumn = settings.pictureColumn.trimmed();
}

QJsonObject fieldToJson(const TextField &field)
{
    QJsonObject json{
        {QStringLiteral("text"), field.text},
        {QStringLiteral("x"), lengthText(field.box.x())},
        {QStringLiteral("y"), lengthText(field.box.y())},
        {QStringLiteral("width"), lengthText(field.box.width())},
        {QStringLiteral("height"), lengthText(field.box.height())},
        {QStringLiteral("size"), field.size},
        {QStringLiteral("bold"), field.bold},
        {QStringLiteral("italic"), field.italic},
        {QStringLiteral("colour"), colourKey(field.colour)},
        {QStringLiteral("align"), keyOf<int>(kAlignments, completeAlignment(field.alignment))},
        {QStringLiteral("fit"), keyOf<TextFit>(kTextFits, field.fit)},
    };
    if (!field.family.isEmpty())
        json[u"font"] = field.family;
    return json;
}

void readMode(const Reader &json, LayoutPreset &preset)
{
    switch (preset.mode) {
    case LayoutMode::Poster: {
        const Reader reader = json.nested("poster");
        PosterSettings &poster = preset.poster;
        reader.choice<PosterSizing>("sizing", kPosterSizings, poster.sizing);
        if (poster.sizing == PosterSizing::Width)
            reader.length("width", poster.length, kMinPosterLength, kMaxPosterLength);
        else if (poster.sizing == PosterSizing::Height)
            reader.length("height", poster.length, kMinPosterLength, kMaxPosterLength);
        reader.count("columns", poster.columns, 0, kMaxPosterSheetsAcross);
        reader.count("rows", poster.rows, 0, kMaxPosterSheetsAcross);
        reader.length("overlap", poster.overlap, 0.0, kMaxOverlap);
        reader.flag("assemblySheet", poster.assemblySheet);
        break;
    }
    case LayoutMode::Photo: {
        const Reader reader = json.nested("photo");
        PhotoSettings &photo = preset.photo;
        reader.choice<PhotoSizing>("sizing", kPhotoSizings, photo.sizing);
        reader.size("size", photo.exactSize, kMinPhotoSide, kMaxPhotoSide);
        int alignment = completeAlignment(photo.alignment);
        reader.choice<int>("align", kAlignments, alignment);
        photo.alignment = Qt::Alignment(alignment);
        break;
    }
    case LayoutMode::Grid: {
        const Reader reader = json.nested("grid");
        readCells(reader, preset.grid.cells, kGridCells, kMaxGridCells, kMaxGridGap);
        reader.choice<CellSizing>("sizing", kCellSizings, preset.grid.sizing);
        reader.flag("autoRotate", preset.grid.autoRotate);
        reader.flag("mixedOrientation", preset.grid.mixedOrientation);
        reader.copies("copies", preset.grid.copies);
        const Reader backs = reader.nested("backs");
        BackSettings &settings = preset.grid.backs;
        backs.choice<BackImages>("images", kBackImages, settings.images);
        backs.choice<DuplexFlip>("flip", kDuplexFlips, settings.flip);
        backs.signedLength("right", settings.offset.rx(), kMaxBackOffset);
        backs.signedLength("down", settings.offset.ry(), kMaxBackOffset);
        break;
    }
    case LayoutMode::Contact: {
        const Reader reader = json.nested("contact");
        readCells(reader, preset.contact.cells, kContactCells, kMaxContactCells,
                  kMaxContactGap);
        reader.flag("captions", preset.contact.captions);
        reader.text("title", preset.contact.title);
        break;
    }
    case LayoutMode::Booklet: {
        const Reader reader = json.nested("booklet");
        BookletSettings &booklet = preset.booklet;
        reader.choice<Binding>("binding", kBindings, booklet.binding);
        reader.count("sheetsPerSignature", booklet.sheetsPerSignature, 1, kMaxSheetsPerSignature);
        reader.length("paperThickness", booklet.paperThickness, 0.0, kMaxPaperThickness);
        reader.choice<BindingEdge>("bindingEdge", kBindingEdges, booklet.edge);
        reader.count("folds", booklet.folds, kMinFolds, kMaxFolds);
        reader.size("pageSize", booklet.pageSize, kMinBookletPageSide, kMaxBookletPageSide);
        break;
    }
    }
}

GridSpec gridSpec(const LayoutPreset &preset, const CellSettings &cells)
{
    GridSpec spec;
    spec.paperSize = preset.paperSize;
    spec.margins = preset.margins;
    spec.orientation = preset.orientation;
    spec.bleed = preset.bleed;
    spec.cells = cells.cells;
    spec.columns = cells.columns;
    spec.rows = cells.rows;
    spec.cellSize = cells.cellSize;
    spec.columnGap = cells.columnGap;
    spec.rowGap = cells.rowGap;
    spec.firstCell = cells.firstCell;
    return spec;
}

// The shape of the first image after its adjustment; 0 without a readable size.
double firstAspectRatio(const std::vector<GridImage> &images)
{
    if (images.empty())
        return 0.0;
    const QSizeF size = adjustedSize(images.front().size, images.front().adjust);
    return size.isEmpty() ? 0.0 : size.width() / size.height();
}

} // namespace

QString intentKey(RenderingIntent intent)
{
    return keyOf<RenderingIntent>(kIntents, intent);
}

std::optional<RenderingIntent> intentFromKey(QStringView key)
{
    return valueOf<RenderingIntent>(kIntents, key);
}

QStringList intentKeys()
{
    return keysOf<RenderingIntent>(kIntents);
}

QString backImagesKey(BackImages images)
{
    return keyOf<BackImages>(kBackImages, images);
}

std::optional<BackImages> backImagesFromKey(QStringView key)
{
    return valueOf<BackImages>(kBackImages, key);
}

QStringList backImagesKeys()
{
    QStringList keys = keysOf<BackImages>(kBackImages);
    keys.removeAll(QStringLiteral("none"));
    return keys;
}

QString duplexFlipKey(DuplexFlip flip)
{
    return keyOf<DuplexFlip>(kDuplexFlips, flip);
}

std::optional<DuplexFlip> duplexFlipFromKey(QStringView key)
{
    return valueOf<DuplexFlip>(kDuplexFlips, key);
}

QStringList duplexFlipKeys()
{
    return keysOf<DuplexFlip>(kDuplexFlips);
}

QString bindingKey(Binding binding)
{
    return keyOf<Binding>(kBindings, binding);
}

std::optional<Binding> bindingFromKey(QStringView key)
{
    return valueOf<Binding>(kBindings, key);
}

QStringList bindingKeys()
{
    return keysOf<Binding>(kBindings);
}

QString bindingEdgeKey(BindingEdge edge)
{
    return keyOf<BindingEdge>(kBindingEdges, edge);
}

std::optional<BindingEdge> bindingEdgeFromKey(QStringView key)
{
    return valueOf<BindingEdge>(kBindingEdges, key);
}

QStringList bindingEdgeKeys()
{
    return keysOf<BindingEdge>(kBindingEdges);
}

QString captionContentKey(CaptionContent content)
{
    return keyOf<CaptionContent>(kCaptionContents, content);
}

std::optional<CaptionContent> captionContentFromKey(QStringView key)
{
    return valueOf<CaptionContent>(kCaptionContents, key);
}

QStringList captionContentKeys()
{
    QStringList keys = keysOf<CaptionContent>(kCaptionContents);
    keys.removeAll(QStringLiteral("none"));
    return keys;
}

QString textInkKey(TextInk ink)
{
    return keyOf<TextInk>(kTextInks, ink);
}

std::optional<TextInk> textInkFromKey(QStringView key)
{
    return valueOf<TextInk>(kTextInks, key);
}

QStringList textInkKeys()
{
    return keysOf<TextInk>(kTextInks);
}

QString alignmentKey(Qt::Alignment alignment)
{
    return keyOf<int>(kAlignments, completeAlignment(alignment));
}

std::optional<Qt::Alignment> alignmentFromKey(QStringView key)
{
    if (const std::optional<int> alignment = valueOf<int>(kAlignments, key))
        return Qt::Alignment(*alignment);
    return std::nullopt;
}

QStringList alignmentKeys()
{
    QStringList keys = keysOf<int>(kAlignments);
    keys.removeAll(QStringLiteral("center"));
    return keys;
}

QString textFitKey(TextFit fit)
{
    return keyOf<TextFit>(kTextFits, fit);
}

std::optional<TextFit> textFitFromKey(QStringView key)
{
    return valueOf<TextFit>(kTextFits, key);
}

QStringList textFitKeys()
{
    return keysOf<TextFit>(kTextFits);
}

QString colourKey(quint32 rgb)
{
    return QStringLiteral("#%1").arg(rgb & 0xffffffU, 6, 16, QLatin1Char('0'));
}

std::optional<quint32> colourFromKey(QStringView key)
{
    const QStringView text = key.trimmed();
    const auto isHex = [](QChar c) {
        return (c >= u'0' && c <= u'9') || (c.toLower() >= u'a' && c.toLower() <= u'f');
    };
    if (text.size() != 7 || !text.startsWith(u'#')
        || !std::all_of(text.begin() + 1, text.end(), isHex))
        return std::nullopt;
    bool ok = false;
    const uint rgb = text.sliced(1).toUInt(&ok, 16);
    if (!ok)
        return std::nullopt;
    return static_cast<quint32>(rgb);
}

QString orientationKey(OrientationMode orientation)
{
    return keyOf<OrientationMode>(kOrientations, orientation);
}

std::optional<OrientationMode> orientationFromKey(QStringView key)
{
    return valueOf<OrientationMode>(kOrientations, key);
}

QStringList orientationKeys()
{
    return keysOf<OrientationMode>(kOrientations);
}

QString watermarkInkKey(TextInk ink)
{
    return keyOf<TextInk>(kWatermarkInks, watermarkInk(ink));
}

std::optional<TextInk> watermarkInkFromKey(QStringView key)
{
    return valueOf<TextInk>(kWatermarkInks, key);
}

QStringList watermarkInkKeys()
{
    return keysOf<TextInk>(kWatermarkInks);
}

TextInk watermarkInk(TextInk ink)
{
    return ink == TextInk::White ? TextInk::White : TextInk::Black;
}

std::optional<int> copiesFromText(QStringView text)
{
    const QStringView trimmed = text.trimmed();
    if (trimmed.compare(u"fill", Qt::CaseInsensitive) == 0)
        return kFillSheet;
    bool ok = false;
    const int copies = trimmed.toInt(&ok);
    if (!ok || copies < 1 || copies > kMaxCopies)
        return std::nullopt;
    return copies;
}

bool withinLimits(double value, double minimum, double maximum)
{
    constexpr double kSlack = 1e-6; // points
    return value >= minimum - kSlack && value <= maximum + kSlack;
}

QString intentName(RenderingIntent intent)
{
    switch (intent) {
    case RenderingIntent::Perceptual:
        return Tr::tr("Perceptual");
    case RenderingIntent::RelativeColorimetric:
        return Tr::tr("Relative colorimetric");
    case RenderingIntent::Saturation:
        return Tr::tr("Saturation");
    case RenderingIntent::AbsoluteColorimetric:
        return Tr::tr("Absolute colorimetric");
    }
    return {};
}

QString modeKey(LayoutMode mode)
{
    return keyOf<LayoutMode>(kModes, mode);
}

std::optional<LayoutMode> modeFromKey(QStringView key)
{
    return valueOf<LayoutMode>(kModes, key);
}

QStringList modeKeys()
{
    return keysOf<LayoutMode>(kModes);
}

bool usesAllImages(LayoutMode mode)
{
    return mode == LayoutMode::Grid || mode == LayoutMode::Contact || mode == LayoutMode::Booklet;
}

bool checksResolution(LayoutMode mode)
{
    return mode != LayoutMode::Contact;
}

bool printsCaptions(LayoutMode mode)
{
    return mode == LayoutMode::Photo || mode == LayoutMode::Grid;
}

bool printsWatermark(LayoutMode mode)
{
    return mode != LayoutMode::Poster;
}

bool printsFields(LayoutMode mode)
{
    return mode == LayoutMode::Photo || mode == LayoutMode::Grid;
}

FieldSettings modeFields(LayoutMode mode, const FieldSettings &fields)
{
    return printsFields(mode) ? fields : FieldSettings{};
}

bool laysOutRows(LayoutMode mode, const PieceData &data)
{
    return printsFields(mode) && data.hasTable();
}

TextSettings modeText(LayoutMode mode, const TextSettings &text)
{
    TextSettings shown;
    if (printsCaptions(mode))
        shown.caption = text.caption;
    if (printsWatermark(mode))
        shown.watermark = text.watermark;
    return shown;
}

bool showsDateTaken(LayoutMode mode, const TextSettings &text)
{
    const CaptionContent content = modeText(mode, text).caption.content;
    return content == CaptionContent::DateTaken || content == CaptionContent::NameAndDate;
}

std::vector<int> undatedImages(const Layout &layout, const std::vector<GridImage> &images,
                               LayoutMode mode, const TextSettings &text)
{
    if (!showsDateTaken(mode, text))
        return {};
    std::set<int> undated;
    for (const Sheet &sheet : layout.sheets) {
        if (sheet.back)
            continue;
        for (const Placement &placement : sheet.placements) {
            if (placement.image >= 0 && placement.image < static_cast<int>(images.size())
                && !images[static_cast<size_t>(placement.image)].taken.isValid()) {
                undated.insert(placement.image);
            }
        }
    }
    return {undated.begin(), undated.end()};
}

MarkSupport markSupport(LayoutMode mode)
{
    switch (mode) {
    case LayoutMode::Poster:
        return {true, true, false, false};
    case LayoutMode::Contact:
        return {false, false, false, false};
    case LayoutMode::Booklet:
        return {true, true, true, false};
    case LayoutMode::Photo:
    case LayoutMode::Grid:
        break;
    }
    return {};
}

MissingMarks missingMarks(const Layout &layout, const MarkOptions &marks, LayoutMode mode)
{
    constexpr size_t kAllCropMarks = 8;         // two at each corner of a piece
    constexpr size_t kAllRegistrationMarks = 4; // one on each side
    const MarkSupport support = markSupport(mode);
    MissingMarks missing;
    for (const Sheet &sheet : layout.sheets) {
        // A back repeats its front's marks; a sheet without pictures has none to mark.
        if (sheet.back || sheet.placements.empty())
            continue;
        if (marks.cropMarks && support.cropMarks) {
            if (mode == LayoutMode::Grid)
                missing.cropMarks |= sheet.cropMarks.empty();
            else if (!sheet.trimBox.isEmpty()) // not a poster's assembly sheet
                missing.cropMarks |= sheet.cropMarks.size() < kAllCropMarks;
        }
        if (marks.registrationMarks && support.registrationMarks)
            missing.registrationMarks |= sheet.registrationMarks.size() < kAllRegistrationMarks;
    }
    return missing;
}

QStringList missingMarksNotes(const MissingMarks &missing, LayoutMode mode)
{
    QStringList notes;
    if (missing.cropMarks && mode == LayoutMode::Grid)
        notes << Tr::tr("The grid leaves no room for crop marks in the margins: try cut lines.");
    else if (missing.cropMarks)
        notes << Tr::tr("Some crop marks are left out: the margins are too narrow.");
    if (missing.registrationMarks && mode == LayoutMode::Grid)
        notes << Tr::tr("The grid leaves no room for registration marks in the margins.");
    else if (missing.registrationMarks)
        notes << Tr::tr("Some registration marks are left out: the margins are too narrow.");
    return notes;
}

QJsonObject presetToJson(const LayoutPreset &preset)
{
    QJsonObject json;
    json[u"format"] = kFormat;
    json[u"version"] = kPresetVersion;
    if (!preset.name.isEmpty())
        json[u"name"] = preset.name;
    json[u"mode"] = modeKey(preset.mode);
    json[u"paper"] = paperText(preset.paperSize);
    json[u"orientation"] = orientationKey(preset.orientation);
    const QMarginsF &margins = preset.margins;
    if (margins.left() == margins.top() && margins.left() == margins.right()
        && margins.left() == margins.bottom()) {
        json[u"margin"] = lengthText(margins.left());
    } else {
        json[u"margins"] = QJsonObject{
            {QStringLiteral("left"), lengthText(margins.left())},
            {QStringLiteral("top"), lengthText(margins.top())},
            {QStringLiteral("right"), lengthText(margins.right())},
            {QStringLiteral("bottom"), lengthText(margins.bottom())},
        };
    }
    json[u"bleed"] = lengthText(preset.bleed);
    json[u"marks"] = QJsonObject{
        {QStringLiteral("cropMarks"), preset.marks.cropMarks},
        {QStringLiteral("guides"), preset.marks.guides},
        {QStringLiteral("labels"), preset.marks.labels},
        {QStringLiteral("registrationMarks"), preset.marks.registrationMarks},
        {QStringLiteral("cutLines"), preset.marks.cutLines},
    };
    json[u"dpi"] = preset.printDpi;
    json[u"minDpi"] = preset.minimumDpi;
    if (const ColourSettings &colour = preset.colour; colour.cmyk) {
        QJsonObject object{
            {QStringLiteral("output"), keyOf<bool>(kColourOutputs, true)},
            {QStringLiteral("intent"), intentKey(colour.intent)},
            {QStringLiteral("blackPointCompensation"), colour.blackPointCompensation},
        };
        if (!colour.profile.isEmpty())
            object[u"profile"] = colour.profile;
        // Left out when not set, so files stay as versions before them wrote them.
        if (colour.inkLimit != 0)
            object[u"inkLimit"] = colour.inkLimit;
        if (colour.reduceInk)
            object[u"reduceInk"] = true;
        json[u"colour"] = object;
    }
    if (const CaptionSettings &caption = preset.text.caption; caption.isOn()) {
        QJsonObject object{
            {QStringLiteral("content"), captionContentKey(caption.content)},
            {QStringLiteral("align"), alignmentKey(caption.alignment)},
            {QStringLiteral("size"), caption.fontSize},
            {QStringLiteral("colour"), textInkKey(caption.ink)},
        };
        if (caption.content == CaptionContent::Text)
            object[u"text"] = caption.text;
        json[u"caption"] = object;
    }
    if (const WatermarkSettings &watermark = preset.text.watermark; watermark.isOn()) {
        json[u"watermark"] = QJsonObject{
            {QStringLiteral("text"), watermark.text},
            {QStringLiteral("colour"), watermarkInkKey(watermark.ink)},
            {QStringLiteral("opacity"), watermark.opacity},
        };
    }
    if (const FieldSettings &fields = preset.fields; fields.isOn()) {
        QJsonArray array;
        for (const TextField &field : fields.fields)
            array.append(fieldToJson(field));
        json[u"fields"] = array;
    }
    if (const Numbering &numbering = preset.fields.numbering; numbering != Numbering{}) {
        json[u"numbering"] = QJsonObject{
            {QStringLiteral("start"), numbering.start},
            {QStringLiteral("step"), numbering.step},
            {QStringLiteral("digits"), numbering.digits},
        };
    }
    if (!preset.fields.pictureColumn.isEmpty())
        json[u"pictureColumn"] = preset.fields.pictureColumn;
    json[modeKey(preset.mode)] = modeToJson(preset);
    return json;
}

std::optional<LayoutPreset> presetFromJson(const QJsonObject &json, QString *error)
{
    QString problem;
    const auto failed = [&](const QString &message) {
        if (error)
            *error = message;
        return std::nullopt;
    };
    if (json.value(u"format").toString() != kFormat)
        return failed(Tr::tr("This is not a Prokrustes preset."));
    const QJsonValue version = json.value(u"version");
    if (!version.isDouble() || version.toDouble() < 1.0)
        return failed(Tr::tr("The preset has no valid version."));
    if (version.toDouble() > kPresetVersion)
        return failed(Tr::tr("The preset needs a newer Prokrustes (format version %1).")
                          .arg(version.toDouble()));

    LayoutPreset preset;
    const Reader reader(json, QString(), &problem);
    if (!reader.has("mode"))
        return failed(Tr::tr("The preset has no mode."));
    reader.choice<LayoutMode>("mode", kModes, preset.mode);
    reader.text("name", preset.name);
    reader.size("paper", preset.paperSize, kMinPaperSide, kMaxPaperSide);
    reader.choice<OrientationMode>("orientation", kOrientations, preset.orientation);
    double margin = preset.margins.left();
    reader.length("margin", margin, 0.0, kMaxMargin);
    preset.margins = QMarginsF(margin, margin, margin, margin);
    if (reader.has("margins")) {
        const Reader margins = reader.nested("margins");
        double left = margin, top = margin, right = margin, bottom = margin;
        margins.length("left", left, 0.0, kMaxMargin);
        margins.length("top", top, 0.0, kMaxMargin);
        margins.length("right", right, 0.0, kMaxMargin);
        margins.length("bottom", bottom, 0.0, kMaxMargin);
        preset.margins = QMarginsF(left, top, right, bottom);
    }
    reader.length("bleed", preset.bleed, 0.0, kMaxBleed);
    const Reader marks = reader.nested("marks");
    marks.flag("cropMarks", preset.marks.cropMarks);
    marks.flag("guides", preset.marks.guides);
    marks.flag("labels", preset.marks.labels);
    marks.flag("registrationMarks", preset.marks.registrationMarks);
    marks.flag("cutLines", preset.marks.cutLines);
    reader.count("dpi", preset.printDpi, kMinPrintDpi, kMaxPrintDpi);
    reader.count("minDpi", preset.minimumDpi, kMinPrintDpi, kMaxPrintDpi);
    const Reader colour = reader.nested("colour");
    colour.choice<bool>("output", kColourOutputs, preset.colour.cmyk);
    colour.text("profile", preset.colour.profile);
    colour.choice<RenderingIntent>("intent", kIntents, preset.colour.intent);
    colour.flag("blackPointCompensation", preset.colour.blackPointCompensation);
    colour.count("inkLimit", preset.colour.inkLimit, kMinInkLimit, kMaxInkLimit);
    colour.flag("reduceInk", preset.colour.reduceInk);
    const Reader caption = reader.nested("caption");
    CaptionSettings &captionSettings = preset.text.caption;
    if (reader.has("caption"))
        captionSettings.content = CaptionContent::FileName;
    caption.choice<CaptionContent>("content", kCaptionContents, captionSettings.content);
    caption.text("text", captionSettings.text);
    int alignment = completeAlignment(captionSettings.alignment);
    caption.choice<int>("align", kAlignments, alignment);
    captionSettings.alignment = Qt::Alignment(alignment);
    caption.number("size", captionSettings.fontSize, kMinCaptionSize, kMaxCaptionSize);
    caption.choice<TextInk>("colour", kTextInks, captionSettings.ink);
    const Reader watermark = reader.nested("watermark");
    watermark.text("text", preset.text.watermark.text);
    watermark.choice<TextInk>("colour", kWatermarkInks, preset.text.watermark.ink);
    watermark.count("opacity", preset.text.watermark.opacity, kMinWatermarkOpacity,
                    kMaxWatermarkOpacity);
    readFields(reader, preset.fields);
    if (problem.isEmpty())
        readMode(reader, preset);
    if (!problem.isEmpty())
        return failed(Tr::tr("Invalid preset: %1.").arg(problem));
    return preset;
}

PosterPlan planPoster(const LayoutPreset &preset, double aspectRatio)
{
    PosterSpec spec;
    spec.paperSize = preset.paperSize;
    spec.margins = preset.margins;
    spec.overlap = preset.poster.overlap;
    spec.orientation = preset.orientation;
    spec.bleed = preset.bleed;

    const PosterSettings &poster = preset.poster;
    if (poster.sizing == PosterSizing::Sheets)
        return planPosterToFit(spec, aspectRatio, poster.columns, poster.rows);
    const bool valid = aspectRatio > 0.0 && std::isfinite(aspectRatio);
    if (poster.sizing == PosterSizing::Width)
        spec.posterSize = QSizeF(poster.length, valid ? poster.length / aspectRatio : 0.0);
    else
        spec.posterSize = QSizeF(valid ? poster.length * aspectRatio : 0.0, poster.length);
    return planPoster(spec);
}

PhotoPlan planPhoto(const LayoutPreset &preset, double aspectRatio)
{
    PhotoSpec spec;
    spec.paperSize = preset.paperSize;
    spec.margins = preset.margins;
    spec.orientation = preset.orientation;
    spec.sizing = preset.photo.sizing;
    spec.exactSize = preset.photo.exactSize;
    spec.alignment = preset.photo.alignment;
    spec.bleed = preset.bleed;
    return planPhoto(spec, aspectRatio);
}

GridPlan planGrid(const LayoutPreset &preset, double aspectRatio)
{
    GridSpec spec = gridSpec(preset, preset.grid.cells);
    spec.sizing = preset.grid.sizing;
    spec.autoRotate = preset.grid.autoRotate;
    spec.mixedOrientation = preset.grid.mixedOrientation;
    return planGrid(spec, aspectRatio);
}

ContactPlan planContactSheet(const LayoutPreset &preset, double aspectRatio)
{
    ContactSpec spec;
    spec.grid = gridSpec(preset, preset.contact.cells);
    spec.captions = preset.contact.captions;
    return planContactSheet(spec, aspectRatio);
}

BookletPlan planBooklet(const LayoutPreset &preset, int pageCount, double aspectRatio)
{
    BookletSpec spec;
    spec.paperSize = preset.paperSize;
    spec.margins = preset.margins;
    spec.orientation = preset.orientation;
    spec.binding = preset.booklet.binding;
    spec.sheetsPerSignature = preset.booklet.sheetsPerSignature;
    spec.paperThickness = preset.booklet.paperThickness;
    spec.edge = preset.booklet.edge;
    spec.folds = preset.booklet.folds;
    spec.pageSize = preset.booklet.pageSize;
    spec.bleed = preset.bleed;
    spec.markRoom = bookletMarkRoom(preset.marks);
    return planBooklet(spec, pageCount, aspectRatio);
}

std::optional<DuplexFlip> presetDuplex(const LayoutPreset &preset, double aspectRatio)
{
    switch (preset.mode) {
    case LayoutMode::Grid:
        if (preset.grid.backs.isOn())
            return preset.grid.backs.flip;
        break;
    case LayoutMode::Booklet:
        if (const BookletPlan plan = planBooklet(preset, 1, aspectRatio); plan.isValid())
            return plan.flip();
        break;
    case LayoutMode::Poster:
    case LayoutMode::Photo:
    case LayoutMode::Contact:
        break;
    }
    return std::nullopt;
}

namespace {

Layout layoutWithoutText(const LayoutPreset &preset, const std::vector<GridImage> &images,
                         const QString &folderTitle)
{
    switch (preset.mode) {
    case LayoutMode::Poster:
    case LayoutMode::Photo: {
        const double aspectRatio = firstAspectRatio(images);
        if (aspectRatio <= 0.0) {
            Layout layout;
            layout.error = images.empty() ? Tr::tr("There is no image to place.")
                                          : Tr::tr("The image has no size.");
            return layout;
        }
        const ImageAdjust &adjust = images.front().adjust;
        if (preset.mode == LayoutMode::Poster)
            return posterLayout(planPoster(preset, aspectRatio), preset.marks, adjust,
                                preset.poster.assemblySheet);
        return photoLayout(planPhoto(preset, aspectRatio), preset.marks, adjust);
    }
    case LayoutMode::Grid:
        return gridLayout(planGrid(preset, typicalAspectRatio(images)), images, preset.marks,
                          preset.grid.copies, preset.grid.backs);
    case LayoutMode::Contact: {
        const QString title = preset.contact.title.isEmpty() ? folderTitle : preset.contact.title;
        return contactLayout(planContactSheet(preset, typicalAspectRatio(images)), images, title);
    }
    case LayoutMode::Booklet:
        return bookletLayout(planBooklet(preset, static_cast<int>(images.size()),
                                         typicalAspectRatio(images)),
                             images, preset.marks);
    }
    return {};
}

// The picture of each row of `data`: its own (after `imageCount` images) or the first
// image, -1 when there is none.
std::vector<int> rowPictureIndices(const PieceData &data, int imageCount, int fallback)
{
    std::vector<int> pictures;
    for (int row = 0; row < data.rowCount(); ++row) {
        const int own = static_cast<size_t>(row) < data.rowPictures.size()
                            ? data.rowPictures[static_cast<size_t>(row)]
                            : -1;
        pictures.push_back(own >= 0 && own < static_cast<int>(data.pictures.size())
                               ? imageCount + own
                               : fallback);
    }
    return pictures;
}

// One piece for each row of data: a cell of a grid, or a sheet of photo, with its fields.
Layout rowsLayout(const LayoutPreset &preset, const std::vector<GridImage> &images,
                  const PieceData &data)
{
    Layout layout;
    if (data.rowCount() == 0) {
        layout.error = Tr::tr("%1 has no rows.").arg(data.name.isEmpty() ? Tr::tr("The data")
                                                                         : data.name);
        return layout;
    }
    const FieldSettings fields = modeFields(preset.mode, preset.fields);
    const std::vector<GridImage> all = layoutPictures(images, data);
    const int imageCount = static_cast<int>(images.size());
    const DataTable *table = data.table.get();

    if (preset.mode == LayoutMode::Photo) {
        const std::vector<int> pictures =
            rowPictureIndices(data, imageCount, images.empty() ? -1 : 0);
        for (int row = 0; row < data.rowCount(); ++row) {
            const int picture = pictures[static_cast<size_t>(row)];
            const GridImage none;
            const GridImage &image = picture >= 0 ? all[static_cast<size_t>(picture)] : none;
            const QSizeF size = adjustedSize(image.size, image.adjust);
            if (size.isEmpty()) {
                layout.error = images.empty() ? Tr::tr("There is no image to place.")
                                              : Tr::tr("The image has no size.");
                layout.sheets.clear();
                return layout;
            }
            Layout own = photoLayout(planPhoto(preset, size.width() / size.height()),
                                     preset.marks, image.adjust);
            if (!own.isValid())
                return own;
            for (Sheet &sheet : own.sheets) {
                for (Placement &placement : sheet.placements)
                    placement.image = picture;
                for (const PieceFrame &frame : pieceFrames(sheet, all))
                    addPieceFields(sheet, frame, fields, data.firstPiece + row, table, row);
                layout.sheets.push_back(std::move(sheet));
            }
        }
        return layout;
    }

    // A grid: the rows are its photos, one cell each; the last image is every row's back
    // when the backs are the last image.
    const BackSettings &backs = preset.grid.backs;
    if (backs.images == BackImages::Pairs) {
        layout.error = Tr::tr("Backs in pairs do not go with data: choose the last image on "
                              "every back.");
        return layout;
    }
    const bool lastIsBack = backs.images == BackImages::Last && imageCount > 0;
    const int fallback = imageCount > (lastIsBack ? 1 : 0) ? 0 : -1;
    const std::vector<int> pictures = rowPictureIndices(data, imageCount, fallback);
    std::vector<GridImage> rows; // the grid's photos: a row's picture for each row
    for (int picture : pictures)
        rows.push_back(picture >= 0 ? all[static_cast<size_t>(picture)] : GridImage{});
    if (lastIsBack)
        rows.push_back(images.back());
    layout = gridLayout(planGrid(preset, typicalAspectRatio(rows)), rows, preset.marks, 1, backs);
    for (Sheet &sheet : layout.sheets) {
        for (Placement &placement : sheet.placements) {
            const int row = placement.image;
            placement.image = row < data.rowCount() ? pictures[static_cast<size_t>(row)]
                                                    : imageCount - 1; // the back
            if (sheet.back)
                continue;
            const int own = all[static_cast<size_t>(placement.image)].adjust.quarterTurns;
            addPieceFields(sheet, {placement.trim, normalizedTurns(placement.quarterTurns - own)},
                           fields, data.firstPiece + row, table, row);
        }
    }
    return layout;
}

} // namespace

Layout presetLayout(const LayoutPreset &preset, const std::vector<GridImage> &images,
                    const QString &folderTitle, const PieceData &data)
{
    const FieldSettings fields = modeFields(preset.mode, preset.fields);
    Layout layout;
    if (laysOutRows(preset.mode, data)) {
        layout = rowsLayout(preset, images, data);
    } else {
        layout = layoutWithoutText(preset, images, folderTitle);
        addFields(layout, images, fields, data.firstPiece);
    }
    addPictureText(layout, layoutPictures(images, data), modeText(preset.mode, preset.text));
    return layout;
}

} // namespace pk::core
