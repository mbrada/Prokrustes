// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/preset.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

#include <cmath>

using namespace pk::core;

namespace {

bool near(double a, double b)
{
    return std::abs(a - b) < 1e-3;
}

bool near(QSizeF a, QSizeF b)
{
    return near(a.width(), b.width()) && near(a.height(), b.height());
}

bool near(const QMarginsF &a, const QMarginsF &b)
{
    return near(a.left(), b.left()) && near(a.top(), b.top()) && near(a.right(), b.right())
           && near(a.bottom(), b.bottom());
}

bool sameMarks(const MarkOptions &a, const MarkOptions &b)
{
    return a.cropMarks == b.cropMarks && a.guides == b.guides && a.labels == b.labels
           && a.registrationMarks == b.registrationMarks && a.cutLines == b.cutLines;
}

bool sameCells(const CellSettings &a, const CellSettings &b)
{
    if (a.cells != b.cells || !near(a.columnGap, b.columnGap) || !near(a.rowGap, b.rowGap))
        return false;
    const bool counted = a.columns == b.columns && a.rows == b.rows;
    switch (a.cells) {
    case GridCells::Count:
        return counted;
    case GridCells::Size:
        return near(a.cellSize, b.cellSize);
    case GridCells::Placed:
        return counted && near(a.cellSize, b.cellSize) && near(a.firstCell.x(), b.firstCell.x())
               && near(a.firstCell.y(), b.firstCell.y());
    }
    return false;
}

bool near(const QRectF &a, const QRectF &b)
{
    return near(a.topLeft().x(), b.topLeft().x()) && near(a.topLeft().y(), b.topLeft().y())
           && near(a.size(), b.size());
}

// Fields compare with their boxes to a thousandth of a point, which files keep.
bool sameFields(const FieldSettings &a, const FieldSettings &b)
{
    if (a.fields.size() != b.fields.size() || a.numbering != b.numbering
        || a.pictureColumn != b.pictureColumn)
        return false;
    for (size_t i = 0; i < a.fields.size(); ++i) {
        TextField x = a.fields[i];
        const TextField &y = b.fields[i];
        if (!near(x.box, y.box))
            return false;
        x.box = y.box;
        if (!(x == y))
            return false;
    }
    return true;
}

// Equal as far as a file keeps them: the shared settings and those of the preset's mode.
bool samePreset(const LayoutPreset &a, const LayoutPreset &b)
{
    // Paper of a known size comes back upright, which plans the same.
    if (a.name != b.name || a.mode != b.mode
        || !near(portraitSize(a.paperSize), portraitSize(b.paperSize))
        || !near(a.margins, b.margins) || a.orientation != b.orientation
        || !near(a.bleed, b.bleed) || !sameMarks(a.marks, b.marks)
        || a.printDpi != b.printDpi || a.minimumDpi != b.minimumDpi
        || a.colour != b.colour || a.text != b.text || !sameFields(a.fields, b.fields)) {
        return false;
    }
    switch (a.mode) {
    case LayoutMode::Poster:
        if (a.poster.sizing != b.poster.sizing || !near(a.poster.overlap, b.poster.overlap)
            || a.poster.assemblySheet != b.poster.assemblySheet) {
            return false;
        }
        return a.poster.sizing == PosterSizing::Sheets
                   ? a.poster.columns == b.poster.columns && a.poster.rows == b.poster.rows
                   : near(a.poster.length, b.poster.length);
    case LayoutMode::Photo:
        return a.photo.sizing == b.photo.sizing && a.photo.alignment == b.photo.alignment
               && (a.photo.sizing != PhotoSizing::Exact
                   || near(a.photo.exactSize, b.photo.exactSize));
    case LayoutMode::Grid:
        return sameCells(a.grid.cells, b.grid.cells) && a.grid.sizing == b.grid.sizing
               && a.grid.autoRotate == b.grid.autoRotate
               && a.grid.mixedOrientation == b.grid.mixedOrientation
               && a.grid.copies == b.grid.copies && a.grid.backs.images == b.grid.backs.images
               && a.grid.backs.flip == b.grid.backs.flip
               && near(a.grid.backs.offset.x(), b.grid.backs.offset.x())
               && near(a.grid.backs.offset.y(), b.grid.backs.offset.y());
    case LayoutMode::Contact:
        return sameCells(a.contact.cells, b.contact.cells)
               && a.contact.captions == b.contact.captions && a.contact.title == b.contact.title;
    case LayoutMode::Booklet:
        return a.booklet.binding == b.booklet.binding
               && (a.booklet.binding != Binding::Signatures
                   || a.booklet.sheetsPerSignature == b.booklet.sheetsPerSignature)
               && near(a.booklet.paperThickness, b.booklet.paperThickness)
               && a.booklet.edge == b.booklet.edge && a.booklet.folds == b.booklet.folds
               && a.booklet.pageSize.isEmpty() == b.booklet.pageSize.isEmpty()
               && (a.booklet.pageSize.isEmpty()
                   || (near(a.booklet.pageSize.width(), b.booklet.pageSize.width())
                       && near(a.booklet.pageSize.height(), b.booklet.pageSize.height())));
    }
    return false;
}

QJsonObject json(const char *text)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray(text), &error);
    if (error.error != QJsonParseError::NoError)
        qFatal("bad test JSON: %s", qPrintable(error.errorString()));
    return document.object();
}

GridImage photo(double width, double height)
{
    return {QSizeF(width, height), {}, {}, {}, {}};
}

} // namespace

Q_DECLARE_METATYPE(pk::core::LayoutPreset)

class TestPreset : public QObject
{
    Q_OBJECT

private slots:
    void modeKeys();
    void intentKeys();
    void otherKeys();
    void datesTakenAreRead();
    void undatedImagesAndMarks();
    void copies();
    void limits();
    void roundTrips_data();
    void roundTrips();
    void writesReadableJson();
    void readsShortPresets();
    void rejectsBadPresets_data();
    void rejectsBadPresets();
    void plansLikeTheSpecs();
    void laysOutEachMode();
    void layoutNeedsAnImage();
    void layoutsPrintText();
    void fieldKeys();
    void writesFields();
};

void TestPreset::modeKeys()
{
    for (LayoutMode mode : {LayoutMode::Poster, LayoutMode::Photo, LayoutMode::Grid,
                            LayoutMode::Contact, LayoutMode::Booklet}) {
        QCOMPARE(modeFromKey(modeKey(mode)).value(), mode);
    }
    QCOMPARE(modeKey(LayoutMode::Contact), QStringLiteral("contact"));
    QCOMPARE(modeKey(LayoutMode::Booklet), QStringLiteral("booklet"));
    QVERIFY(!modeFromKey(u"collage"));
    QVERIFY(!usesAllImages(LayoutMode::Poster));
    QVERIFY(!usesAllImages(LayoutMode::Photo));
    QVERIFY(usesAllImages(LayoutMode::Grid));
    QVERIFY(usesAllImages(LayoutMode::Contact));
    // A booklet's pages are every image in order, and they print as themselves.
    QVERIFY(usesAllImages(LayoutMode::Booklet));
    QVERIFY(checksResolution(LayoutMode::Booklet));
}

void TestPreset::otherKeys()
{
    QCOMPARE(pk::core::modeKeys(),
             QStringList({QStringLiteral("poster"), QStringLiteral("photo"),
                          QStringLiteral("grid"), QStringLiteral("contact"),
                          QStringLiteral("booklet")}));
    QCOMPARE(orientationKeys(), QStringList({QStringLiteral("auto"), QStringLiteral("portrait"),
                                             QStringLiteral("landscape")}));
    for (const QString &key : orientationKeys())
        QCOMPARE(orientationKey(orientationFromKey(key).value()), key);
    // In any case, as in preset files.
    QVERIFY(orientationFromKey(u"Portrait") == OrientationMode::Portrait);
    QVERIFY(!orientationFromKey(u"upright"));

    QCOMPARE(watermarkInkKeys(), QStringList({QStringLiteral("white"), QStringLiteral("black")}));
    QVERIFY(!watermarkInkFromKey(u"black-on-white"));
    QCOMPARE(watermarkInk(TextInk::BlackOnPaper), TextInk::Black);
    QCOMPARE(watermarkInkKey(TextInk::BlackOnPaper), QStringLiteral("black"));
    QCOMPARE(watermarkInkKey(TextInk::White), QStringLiteral("white"));

    QCOMPARE(backImagesKeys(), QStringList({QStringLiteral("last"), QStringLiteral("pairs")}));
    QCOMPARE(duplexFlipKeys(),
             QStringList({QStringLiteral("long-edge"), QStringLiteral("short-edge")}));
    QCOMPARE(bindingKeys(), QStringList({QStringLiteral("saddle"), QStringLiteral("signatures")}));
    for (const QString &key : bindingKeys())
        QCOMPARE(bindingKey(bindingFromKey(key).value()), key);
    QVERIFY(bindingFromKey(u"Signatures") == Binding::Signatures);
    QVERIFY(!bindingFromKey(u"spiral"));
    QCOMPARE(bindingEdgeKeys(), QStringList({QStringLiteral("left"), QStringLiteral("right")}));
    for (const QString &key : bindingEdgeKeys())
        QCOMPARE(bindingEdgeKey(bindingEdgeFromKey(key).value()), key);
    QVERIFY(bindingEdgeFromKey(u"Right") == BindingEdge::Right);
    QVERIFY(!bindingEdgeFromKey(u"top"));
    // Every position of a photo or a caption, the middle of the sheet too.
    QCOMPARE(alignmentKeys().size(), 9);
    for (const QString &key : alignmentKeys())
        QCOMPARE(alignmentKey(alignmentFromKey(key).value()), key);
}

void TestPreset::datesTakenAreRead()
{
    TextSettings text;
    QVERIFY(!showsDateTaken(LayoutMode::Photo, text));
    for (CaptionContent content : {CaptionContent::DateTaken, CaptionContent::NameAndDate}) {
        text.caption.content = content;
        QVERIFY(showsDateTaken(LayoutMode::Photo, text));
        QVERIFY(showsDateTaken(LayoutMode::Grid, text));
        // Posters and contact sheets print no captions on their pictures.
        QVERIFY(!showsDateTaken(LayoutMode::Poster, text));
        QVERIFY(!showsDateTaken(LayoutMode::Contact, text));
    }
    text.caption.content = CaptionContent::FileName;
    QVERIFY(!showsDateTaken(LayoutMode::Grid, text));
}

void TestPreset::undatedImagesAndMarks()
{
    // Three photos in a grid, the second with a date taken, captions with the date.
    LayoutPreset preset;
    preset.mode = LayoutMode::Grid;
    preset.grid.cells.columns = 3;
    preset.grid.cells.rows = 1;
    preset.text.caption.content = CaptionContent::NameAndDate;
    std::vector<GridImage> images(3);
    for (GridImage &image : images)
        image.size = QSizeF(300, 200);
    images[1].taken = QDate(2026, 12, 12);
    Layout layout = presetLayout(preset, images);
    QCOMPARE(undatedImages(layout, images, preset.mode, preset.text), (std::vector<int>{0, 2}));
    // Captions with the name alone need no date; posters print no captions.
    preset.text.caption.content = CaptionContent::FileName;
    QVERIFY(undatedImages(layout, images, preset.mode, preset.text).empty());
    preset.text.caption.content = CaptionContent::DateTaken;
    QVERIFY(undatedImages(layout, images, LayoutMode::Poster, preset.text).empty());

    QVERIFY(!markSupport(LayoutMode::Poster).registrationMarks);
    QVERIFY(!markSupport(LayoutMode::Poster).cutLines);
    QVERIFY(markSupport(LayoutMode::Poster).cropMarks);
    QVERIFY(!markSupport(LayoutMode::Contact).cropMarks);
    QVERIFY(!markSupport(LayoutMode::Contact).bleed);
    QVERIFY(markSupport(LayoutMode::Grid).registrationMarks);
    // Booklets are trimmed folded and stitched: no cut lines across the sheets.
    QVERIFY(markSupport(LayoutMode::Booklet).bleed);
    QVERIFY(markSupport(LayoutMode::Booklet).cropMarks);
    QVERIFY(markSupport(LayoutMode::Booklet).registrationMarks);
    QVERIFY(!markSupport(LayoutMode::Booklet).cutLines);

    // A grid's marks go where its cells leave room inside the margins: three columns of
    // three photos leave none, cells of 50 × 70 mm plenty.
    preset.marks.registrationMarks = true;
    layout = presetLayout(preset, images);
    MissingMarks missing = missingMarks(layout, preset.marks, preset.mode);
    QVERIFY(missing.cropMarks);
    QVERIFY(missing.registrationMarks);
    QCOMPARE(missingMarksNotes(missing, preset.mode),
             QStringList({QStringLiteral("The grid leaves no room for crop marks in the margins: "
                                         "try cut lines."),
                          QStringLiteral("The grid leaves no room for registration marks in the "
                                         "margins.")}));
    preset.grid.cells.cells = GridCells::Size;
    preset.grid.cells.cellSize = QSizeF(mmToPt(50.0), mmToPt(70.0));
    layout = presetLayout(preset, images);
    missing = missingMarks(layout, preset.marks, preset.mode);
    QVERIFY(!missing.cropMarks);
    QVERIFY(!missing.registrationMarks);
    QVERIFY(missingMarksNotes(missing, preset.mode).isEmpty());
    // A photo without margins has no room for its marks.
    preset.mode = LayoutMode::Photo;
    preset.margins = QMarginsF();
    missing = missingMarks(presetLayout(preset, {images[0]}), preset.marks, preset.mode);
    QVERIFY(missing.cropMarks);
    QVERIFY(missing.registrationMarks);
    QCOMPARE(missingMarksNotes(missing, preset.mode).size(), 2);
    // Marks a mode does not use are never missing: a poster has no registration marks.
    preset.mode = LayoutMode::Poster;
    QVERIFY(!missingMarks(presetLayout(preset, {images[0]}), preset.marks, preset.mode)
                 .registrationMarks);
}

void TestPreset::copies()
{
    QCOMPARE(copiesFromText(u"1"), 1);
    QCOMPARE(copiesFromText(u" 12 "), 12);
    QCOMPARE(copiesFromText(u"999"), kMaxCopies);
    QCOMPARE(copiesFromText(u"fill"), kFillSheet);
    QCOMPARE(copiesFromText(u"FILL"), kFillSheet);
    QVERIFY(!copiesFromText(u"0"));
    QVERIFY(!copiesFromText(u"1000"));
    QVERIFY(!copiesFromText(u"2.5"));
    QVERIFY(!copiesFromText(u"many"));
}

void TestPreset::limits()
{
    QVERIFY(withinLimits(0.0, 0.0, kMaxMargin));
    QVERIFY(withinLimits(kMaxMargin, 0.0, kMaxMargin));
    // What a conversion between units leaves over the limit is still within it.
    QVERIFY(withinLimits(kMaxMargin + 1e-9, 0.0, kMaxMargin));
    QVERIFY(!withinLimits(kMaxMargin + 0.01, 0.0, kMaxMargin));
    QVERIFY(!withinLimits(-0.01, 0.0, kMaxMargin));
    // The defaults and the built-in sizes lie within them.
    const LayoutPreset preset;
    QVERIFY(withinLimits(preset.margins.left(), 0.0, kMaxMargin));
    QVERIFY(withinLimits(preset.poster.length, kMinPosterLength, kMaxPosterLength));
    QVERIFY(preset.grid.cells.columns <= kMaxGridCells);
    QVERIFY(preset.contact.cells.rows <= kMaxContactCells);
    QVERIFY(withinLimits(preset.contact.cells.columnGap, 0.0, kMaxContactGap));
    // A preset at the limits reads back.
    LayoutPreset limits;
    limits.mode = LayoutMode::Grid;
    limits.margins = QMarginsF(kMaxMargin, 0.0, kMaxMargin, 0.0);
    limits.bleed = kMaxBleed;
    limits.grid.cells.columns = kMaxGridCells;
    limits.grid.cells.rows = kMaxGridCells;
    limits.grid.cells.columnGap = kMaxGridGap;
    limits.grid.copies = kMaxCopies;
    limits.grid.backs.images = BackImages::Last;
    limits.grid.backs.offset = QPointF(-kMaxBackOffset, kMaxBackOffset);
    QString error;
    const std::optional<LayoutPreset> read = presetFromJson(presetToJson(limits), &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->grid.copies, kMaxCopies);
    QCOMPARE(read->grid.cells.columns, kMaxGridCells);

    LayoutPreset booklet;
    booklet.mode = LayoutMode::Booklet;
    QVERIFY(booklet.booklet.sheetsPerSignature <= kMaxSheetsPerSignature);
    booklet.booklet.binding = Binding::Signatures;
    booklet.booklet.sheetsPerSignature = kMaxSheetsPerSignature;
    booklet.booklet.paperThickness = kMaxPaperThickness;
    const std::optional<LayoutPreset> thick = presetFromJson(presetToJson(booklet), &error);
    QVERIFY2(thick, qPrintable(error));
    QCOMPARE(thick->booklet.sheetsPerSignature, kMaxSheetsPerSignature);
    QVERIFY(near(thick->booklet.paperThickness, kMaxPaperThickness));
    booklet.booklet.folds = kMaxFolds;
    booklet.booklet.pageSize = QSizeF(kMinBookletPageSide, kMaxBookletPageSide);
    const std::optional<LayoutPreset> folded = presetFromJson(presetToJson(booklet), &error);
    QVERIFY2(folded, qPrintable(error));
    QCOMPARE(folded->booklet.folds, kMaxFolds);
    QVERIFY(near(folded->booklet.pageSize.width(), kMinBookletPageSide));
    QVERIFY(near(folded->booklet.pageSize.height(), kMaxBookletPageSide));

    // Fields at their limits read back too, and the default field lies within them.
    const TextField plain;
    QVERIFY(plain.size >= kMinFieldSize && plain.size <= kMaxFieldSize);
    QVERIFY(plain.box.width() >= kMinFieldSide && plain.box.height() >= kMinFieldSide);
    LayoutPreset fields;
    fields.mode = LayoutMode::Photo;
    TextField largest;
    largest.box = QRectF(kMaxFieldSide, kMaxFieldSide, kMaxFieldSide, kMinFieldSide);
    largest.size = kMaxFieldSize;
    TextField smallest;
    smallest.size = kMinFieldSize;
    fields.fields.fields.assign(kMaxFields - 1, smallest);
    fields.fields.fields.push_back(largest);
    fields.fields.numbering = {kMaxNumberStart, kMaxNumberStep, kMaxNumberDigits};
    const std::optional<LayoutPreset> readFields = presetFromJson(presetToJson(fields), &error);
    QVERIFY2(readFields, qPrintable(error));
    QCOMPARE(readFields->fields.fields.size(), size_t(kMaxFields));
    QCOMPARE(readFields->fields.fields.back().size, kMaxFieldSize);
    QCOMPARE(readFields->fields.numbering, fields.fields.numbering);
    // One field more is refused.
    fields.fields.fields.push_back(smallest);
    QVERIFY(!presetFromJson(presetToJson(fields), &error));
    QCOMPARE(error, QStringLiteral("Invalid preset: \"fields\" may have at most 50 entries."));
}

void TestPreset::intentKeys()
{
    QCOMPARE(pk::core::intentKeys(),
             QStringList({QStringLiteral("perceptual"), QStringLiteral("relative"),
                          QStringLiteral("saturation"), QStringLiteral("absolute")}));
    for (const QString &key : pk::core::intentKeys()) {
        const std::optional<RenderingIntent> intent = intentFromKey(key);
        QVERIFY(intent);
        QCOMPARE(intentKey(*intent), key);
        QVERIFY(!intentName(*intent).isEmpty());
    }
    QVERIFY(intentFromKey(u"Perceptual") == RenderingIntent::Perceptual);
    QVERIFY(!intentFromKey(u"vivid"));
}

void TestPreset::roundTrips_data()
{
    QTest::addColumn<LayoutPreset>("preset");

    LayoutPreset poster;
    QTest::newRow("default") << poster;

    poster.name = QStringLiteral("Wall, 2 × 3");
    poster.poster.sizing = PosterSizing::Sheets;
    poster.poster.columns = 2;
    poster.poster.rows = 0;
    poster.poster.overlap = mmToPt(15.5);
    poster.paperSize = QSizeF(mmToPt(300.0), mmToPt(400.0));
    poster.margins = QMarginsF(mmToPt(5.0), mmToPt(6.0), mmToPt(7.0), inToPt(0.5));
    poster.orientation = OrientationMode::Landscape;
    poster.bleed = mmToPt(3.0);
    poster.marks.labels = false;
    poster.poster.assemblySheet = true;
    QTest::newRow("poster sheets") << poster;

    LayoutPreset tall;
    tall.poster.sizing = PosterSizing::Height;
    tall.poster.length = inToPt(40.0);
    tall.paperSize = QSizeF(inToPt(11.0), inToPt(8.5));
    QTest::newRow("poster height") << tall;

    LayoutPreset print;
    print.mode = LayoutMode::Photo;
    print.photo.sizing = PhotoSizing::Exact;
    print.photo.exactSize = QSizeF(inToPt(5.0), inToPt(7.0));
    print.photo.alignment = Qt::AlignTop | Qt::AlignLeft;
    print.marks = MarkOptions::none();
    print.marks.cutLines = true;
    print.printDpi = 720;
    print.minimumDpi = 240;
    QTest::newRow("photo exact") << print;

    LayoutPreset press = print;
    press.colour.cmyk = true;
    QTest::newRow("cmyk") << press;
    press.colour.profile = QStringLiteral("/home/shop/Glossy 2026.icc");
    press.colour.intent = RenderingIntent::Perceptual;
    press.colour.blackPointCompensation = false;
    QTest::newRow("cmyk from a file") << press;
    press.colour.inkLimit = 280;
    press.colour.reduceInk = true;
    QTest::newRow("cmyk with an ink limit") << press;

    LayoutPreset borderless;
    borderless.mode = LayoutMode::Photo;
    borderless.photo.sizing = PhotoSizing::FillPage;
    borderless.photo.alignment = Qt::AlignBottom | Qt::AlignRight;
    borderless.margins = {};
    QTest::newRow("photo fill") << borderless;

    LayoutPreset grid;
    grid.mode = LayoutMode::Grid;
    grid.grid.cells.cells = GridCells::Size;
    grid.grid.cells.cellSize = QSizeF(mmToPt(35.0), mmToPt(45.0));
    grid.grid.cells.columnGap = mmToPt(6.0);
    grid.grid.cells.rowGap = mmToPt(6.0);
    grid.grid.sizing = CellSizing::Fit;
    grid.grid.autoRotate = false;
    grid.marks.registrationMarks = true;
    QTest::newRow("grid size") << grid;

    LayoutPreset labels;
    labels.mode = LayoutMode::Grid;
    labels.grid.cells.cells = GridCells::Size;
    labels.grid.cells.cellSize = QSizeF(mmToPt(63.5), mmToPt(38.1));
    labels.grid.cells.columnGap = mmToPt(2.5);
    labels.grid.cells.rowGap = 0.0;
    labels.grid.copies = kFillSheet;
    QTest::newRow("label sheet") << labels;

    LayoutPreset placed = labels;
    placed.grid.cells.cells = GridCells::Placed;
    placed.grid.cells.columns = 3;
    placed.grid.cells.rows = 7;
    placed.grid.cells.columnGap = mmToPt(2.54);
    placed.grid.cells.firstCell = QPointF(mmToPt(7.21), mmToPt(15.15));
    placed.margins = QMarginsF(mmToPt(7.21), mmToPt(7.21), mmToPt(7.21), mmToPt(7.21));
    QTest::newRow("placed labels") << placed;

    LayoutPreset cards;
    cards.mode = LayoutMode::Grid;
    cards.grid.copies = 10;
    QTest::newRow("grid copies") << cards;

    LayoutPreset postcards;
    postcards.mode = LayoutMode::Grid;
    postcards.grid.cells.cells = GridCells::Size;
    postcards.grid.cells.cellSize = QSizeF(mmToPt(100.0), mmToPt(150.0));
    postcards.grid.mixedOrientation = true;
    QTest::newRow("grid mixed") << postcards;

    LayoutPreset duplex;
    duplex.mode = LayoutMode::Grid;
    duplex.grid.copies = kFillSheet;
    duplex.grid.backs.images = BackImages::Pairs;
    duplex.grid.backs.flip = DuplexFlip::ShortEdge;
    duplex.grid.backs.offset = QPointF(mmToPt(-0.5), mmToPt(1.25));
    QTest::newRow("grid backs") << duplex;

    LayoutPreset dated;
    dated.mode = LayoutMode::Photo;
    dated.text.caption.content = CaptionContent::NameAndDate;
    dated.text.caption.alignment = Qt::AlignTop | Qt::AlignLeft;
    dated.text.caption.fontSize = 12.5;
    dated.text.caption.ink = TextInk::BlackOnPaper;
    QTest::newRow("photo caption") << dated;

    LayoutPreset proofs;
    proofs.mode = LayoutMode::Grid;
    proofs.text.caption.content = CaptionContent::Text;
    proofs.text.caption.text = QStringLiteral("© 2026 Jan Novák");
    proofs.text.watermark.text = QStringLiteral("NÁHLED");
    proofs.text.watermark.ink = TextInk::Black;
    proofs.text.watermark.opacity = 45;
    QTest::newRow("grid text") << proofs;

    LayoutPreset saddle;
    saddle.mode = LayoutMode::Booklet;
    QTest::newRow("booklet") << saddle;

    LayoutPreset sewn;
    sewn.mode = LayoutMode::Booklet;
    sewn.booklet.binding = Binding::Signatures;
    sewn.booklet.sheetsPerSignature = 5;
    sewn.booklet.paperThickness = mmToPt(0.12);
    sewn.bleed = mmToPt(3.0);
    sewn.marks.registrationMarks = true;
    sewn.text.watermark.text = QStringLiteral("PROOF");
    QTest::newRow("booklet signatures") << sewn;

    LayoutPreset manga;
    manga.mode = LayoutMode::Booklet;
    manga.booklet.edge = BindingEdge::Right;
    manga.booklet.folds = 2;
    manga.booklet.pageSize = QSizeF(mmToPt(105.0), mmToPt(148.0));
    manga.booklet.paperThickness = mmToPt(0.1);
    QTest::newRow("booklet quarto bound at the right") << manga;

    LayoutPreset octavo;
    octavo.mode = LayoutMode::Booklet;
    octavo.booklet.folds = 3;
    octavo.booklet.pageSize = QSizeF(mmToPt(70.0), mmToPt(100.0));
    octavo.booklet.binding = Binding::Signatures;
    octavo.booklet.sheetsPerSignature = 1;
    QTest::newRow("booklet octavo") << octavo;

    LayoutPreset badges;
    badges.mode = LayoutMode::Grid;
    badges.grid.cells.cells = GridCells::Size;
    badges.grid.cells.cellSize = QSizeF(mmToPt(85.0), mmToPt(55.0));
    TextField name;
    name.text = QStringLiteral("{Jméno} {Příjmení}");
    name.box = QRectF(mmToPt(5.0), mmToPt(30.5), mmToPt(75.0), mmToPt(12.25));
    name.family = QStringLiteral("DejaVu Serif");
    name.size = 18.5;
    name.bold = true;
    name.colour = 0x1d4e89;
    name.alignment = Qt::AlignHCenter | Qt::AlignBottom;
    name.fit = TextFit::Wrap;
    TextField number;
    number.text = QStringLiteral("No. {n:0000} {{free}}");
    number.box = QRectF(0.0, 0.0, kMinFieldSide, inToPt(0.5));
    number.italic = true;
    number.alignment = Qt::AlignRight | Qt::AlignTop;
    number.fit = TextFit::Clip;
    badges.fields.fields = {name, number};
    badges.fields.numbering = {100, 5, 4};
    badges.fields.pictureColumn = QStringLiteral("Fotka");
    QTest::newRow("grid fields") << badges;

    LayoutPreset certificate;
    certificate.mode = LayoutMode::Photo;
    certificate.fields.fields.push_back(TextField{});
    QTest::newRow("photo field") << certificate;

    LayoutPreset numbered;
    numbered.mode = LayoutMode::Grid;
    numbered.fields.numbering.digits = 3;
    QTest::newRow("numbering alone") << numbered;

    LayoutPreset contact;
    contact.mode = LayoutMode::Contact;
    contact.contact.cells.columns = 6;
    contact.contact.cells.rows = 8;
    contact.contact.captions = false;
    contact.contact.title = QStringLiteral("Svatba – výběr");
    QTest::newRow("contact") << contact;
}

void TestPreset::roundTrips()
{
    QFETCH(LayoutPreset, preset);
    const QJsonObject written = presetToJson(preset);
    QString error;
    const std::optional<LayoutPreset> read = presetFromJson(written, &error);
    QVERIFY2(read, qPrintable(error));
    QVERIFY2(samePreset(*read, preset),
             QJsonDocument(written).toJson(QJsonDocument::Indented).constData());

    // Through text as well, the way a file stores it.
    const QJsonDocument document = QJsonDocument::fromJson(QJsonDocument(written).toJson());
    QCOMPARE(presetToJson(*presetFromJson(document.object())), written);
}

void TestPreset::writesReadableJson()
{
    LayoutPreset preset;
    preset.name = QStringLiteral("A4 poster 3×3");
    preset.poster.sizing = PosterSizing::Sheets;
    preset.bleed = mmToPt(3.0);
    const QJsonObject expected = json(R"({
        "format": "prokrustes-preset", "version": 1, "name": "A4 poster 3×3",
        "mode": "poster", "paper": "A4", "orientation": "auto",
        "margin": "10 mm", "bleed": "3 mm",
        "marks": {"cropMarks": true, "guides": true, "labels": true,
                  "registrationMarks": false, "cutLines": false},
        "dpi": 300, "minDpi": 150,
        "poster": {"sizing": "sheets", "columns": 3, "rows": 3, "overlap": "10 mm"}
    })");
    QCOMPARE(presetToJson(preset), expected);
    // The assembly sheet appears only when asked for.
    preset.poster.assemblySheet = true;
    QCOMPARE(presetToJson(preset).value(u"poster").toObject().value(u"assemblySheet"),
             QJsonValue(true));
    preset.poster.assemblySheet = false;

    // RGB, the default, writes no colour, so older versions read the preset unchanged.
    preset.colour.cmyk = true;
    preset.colour.profile = QStringLiteral("fogra47");
    QCOMPARE(presetToJson(preset).value(u"colour").toObject(),
             json(R"({"output": "cmyk", "profile": "fogra47", "intent": "relative",
                      "blackPointCompensation": true})"));
    preset.colour.profile.clear();
    QVERIFY(!presetToJson(preset).value(u"colour").toObject().contains(u"profile"));
    // The ink limit and its reduction appear only when set.
    QVERIFY(!presetToJson(preset).value(u"colour").toObject().contains(u"inkLimit"));
    QVERIFY(!presetToJson(preset).value(u"colour").toObject().contains(u"reduceInk"));
    preset.colour.inkLimit = 300;
    preset.colour.reduceInk = true;
    QCOMPARE(presetToJson(preset).value(u"colour").toObject(),
             json(R"({"output": "cmyk", "intent": "relative", "blackPointCompensation": true,
                      "inkLimit": 300, "reduceInk": true})"));
    preset.colour = {};

    // A grid writes copies and a row gap only when they change something.
    LayoutPreset repeated;
    repeated.mode = LayoutMode::Grid;
    repeated.grid.cells.columnGap = mmToPt(2.5);
    repeated.grid.cells.rowGap = mmToPt(2.5);
    QJsonObject cells = presetToJson(repeated).value(u"grid").toObject();
    QCOMPARE(cells.value(u"gap"), QJsonValue(QStringLiteral("2.5 mm")));
    QVERIFY(!cells.contains(u"rowGap"));
    QVERIFY(!cells.contains(u"copies"));
    repeated.grid.cells.rowGap = 0.0;
    repeated.grid.copies = 10;
    cells = presetToJson(repeated).value(u"grid").toObject();
    QCOMPARE(cells.value(u"rowGap"), QJsonValue(QStringLiteral("0 mm")));
    QCOMPARE(cells.value(u"copies"), QJsonValue(10));
    repeated.grid.copies = kFillSheet;
    QCOMPARE(presetToJson(repeated).value(u"grid").toObject().value(u"copies"),
             QJsonValue(QStringLiteral("fill")));

    // Placed cells have their number, their size and the first one's place.
    repeated.grid.cells.cells = GridCells::Placed;
    repeated.grid.cells.columns = 3;
    repeated.grid.cells.rows = 7;
    repeated.grid.cells.cellSize = QSizeF(mmToPt(63.5), mmToPt(38.1));
    repeated.grid.cells.firstCell = QPointF(mmToPt(7.21), mmToPt(15.15));
    cells = presetToJson(repeated).value(u"grid").toObject();
    QCOMPARE(cells.value(u"cells"), QJsonValue(QStringLiteral("placed")));
    QCOMPARE(cells.value(u"columns"), QJsonValue(3));
    QCOMPARE(cells.value(u"rows"), QJsonValue(7));
    QCOMPARE(cells.value(u"cell"), QJsonValue(QStringLiteral("63.5 x 38.1 mm")));
    QCOMPARE(cells.value(u"firstCell").toObject(),
             json(R"({"left": "7.21 mm", "top": "15.15 mm"})"));
    // Other cells have no place.
    repeated.grid.cells.cells = GridCells::Size;
    QVERIFY(!presetToJson(repeated).value(u"grid").toObject().contains(u"firstCell"));

    LayoutPreset grid;
    grid.mode = LayoutMode::Grid;
    grid.paperSize = QSizeF(inToPt(4.0), inToPt(6.0));
    grid.grid.cells.cells = GridCells::Size;
    grid.grid.cells.cellSize = QSizeF(mmToPt(50.8), mmToPt(76.2));
    const QJsonObject written = presetToJson(grid);
    QCOMPARE(written.value(u"paper").toString(), QStringLiteral("4x6in"));
    QCOMPARE(written.value(u"grid").toObject(),
             json(R"({"cells": "size", "cell": "50.8 x 76.2 mm", "gap": "0 mm",
                      "sizing": "fill", "autoRotate": true})"));
    QVERIFY(!written.contains(u"poster"));
    // Cells lying both ways appear only when asked for.
    grid.grid.mixedOrientation = true;
    QCOMPARE(presetToJson(grid).value(u"grid").toObject().value(u"mixedOrientation"),
             QJsonValue(true));
    // So do backs, with an offset only when there is one.
    QVERIFY(!presetToJson(grid).value(u"grid").toObject().contains(u"backs"));
    grid.grid.backs.images = BackImages::Last;
    QCOMPARE(presetToJson(grid).value(u"grid").toObject().value(u"backs").toObject(),
             json(R"({"images": "last", "flip": "long-edge"})"));
    grid.grid.backs.offset = QPointF(0.0, mmToPt(-0.3));
    QCOMPARE(presetToJson(grid).value(u"grid").toObject().value(u"backs").toObject(),
             json(R"({"images": "last", "flip": "long-edge", "down": "-0.3 mm"})"));

    // Text on the pictures appears only when it is on, its own text only with its own.
    LayoutPreset text;
    text.mode = LayoutMode::Photo;
    text.text.caption.content = CaptionContent::Text;
    text.text.watermark.text = QStringLiteral("  ");
    QVERIFY(!presetToJson(text).contains(u"caption"));
    QVERIFY(!presetToJson(text).contains(u"watermark"));
    text.text.caption.content = CaptionContent::DateTaken;
    text.text.caption.text = QStringLiteral("left over");
    QCOMPARE(presetToJson(text).value(u"caption").toObject(),
             json(R"({"content": "date", "align": "bottom-right", "size": 9,
                      "colour": "white"})"));
    text.text.watermark.text = QStringLiteral("PROOF");
    QCOMPARE(presetToJson(text).value(u"watermark").toObject(),
             json(R"({"text": "PROOF", "colour": "white", "opacity": 30})"));
}

void TestPreset::readsShortPresets()
{
    QString error;
    const std::optional<LayoutPreset> grid = presetFromJson(
        json(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                 "paper": "13x18cm", "margin": 5, "bleed": "0.125in",
                 "margins": {"top": "20 mm"},
                 "grid": {"cells": "size", "cell": "9x13cm", "gap": "1 cm"}})"),
        &error);
    QVERIFY2(grid, qPrintable(error));
    QCOMPARE(grid->mode, LayoutMode::Grid);
    QVERIFY(near(grid->paperSize, QSizeF(mmToPt(130.0), mmToPt(180.0))));
    QVERIFY(near(grid->margins, QMarginsF(mmToPt(5.0), mmToPt(20.0), mmToPt(5.0), mmToPt(5.0))));
    QVERIFY(near(grid->bleed, 9.0));
    QCOMPARE(grid->grid.cells.cells, GridCells::Size);
    QVERIFY(near(grid->grid.cells.cellSize, QSizeF(mmToPt(90.0), mmToPt(130.0))));
    QVERIFY(near(grid->grid.cells.columnGap, mmToPt(10.0)));
    QVERIFY(near(grid->grid.cells.rowGap, mmToPt(10.0)));
    QCOMPARE(grid->grid.copies, 1);
    // "rowGap" sets the rows apart from "gap"; "fill" asks for a sheet of each, in any case
    // as every key.
    const std::optional<LayoutPreset> labels = presetFromJson(
        json(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                 "grid": {"gap": "2.54 mm", "rowGap": 0, "copies": "Fill"}})"));
    QVERIFY(labels);
    QVERIFY(near(labels->grid.cells.columnGap, mmToPt(2.54)));
    QCOMPARE(labels->grid.cells.rowGap, 0.0);
    QCOMPARE(labels->grid.copies, kFillSheet);
    QVERIFY(!labels->grid.backs.isOn());
    // Backs flip on the long edge unless told otherwise; offsets may be plain millimetres.
    const std::optional<LayoutPreset> cards = presetFromJson(
        json(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                 "grid": {"backs": {"images": "pairs", "right": -1, "down": "0.5mm"}}})"));
    QVERIFY(cards);
    QCOMPARE(cards->grid.backs.images, BackImages::Pairs);
    QCOMPARE(cards->grid.backs.flip, DuplexFlip::LongEdge);
    QVERIFY(near(cards->grid.backs.offset.x(), mmToPt(-1.0)));
    QVERIFY(near(cards->grid.backs.offset.y(), mmToPt(0.5)));
    // Everything else keeps the defaults of a fresh window.
    QCOMPARE(grid->orientation, OrientationMode::Auto);
    QVERIFY(grid->marks.cropMarks);
    QCOMPARE(grid->grid.sizing, CellSizing::Fill);
    QVERIFY(grid->grid.autoRotate);
    QCOMPARE(grid->printDpi, kDefaultPrintDpi);
    QCOMPARE(grid->minimumDpi, kDefaultMinimumDpi);
    QCOMPARE(grid->colour, ColourSettings());

    const std::optional<LayoutPreset> photo = presetFromJson(
        json(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                 "photo": {"align": "Center"}, "poster": {"overlap": "nonsense"},
                 "dpi": 150, "minDpi": 100})"));
    QVERIFY(photo);
    QCOMPARE(photo->photo.alignment, Qt::Alignment(Qt::AlignCenter));
    QCOMPARE(photo->printDpi, 150);
    QCOMPARE(photo->minimumDpi, 100);

    const std::optional<LayoutPreset> press = presetFromJson(
        json(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                 "colour": {"output": "CMYK", "intent": "saturation"}})"));
    QVERIFY(press);
    QVERIFY(press->colour.cmyk);
    QVERIFY(press->colour.profile.isEmpty());
    QCOMPARE(press->colour.intent, RenderingIntent::Saturation);
    QVERIFY(press->colour.blackPointCompensation);
    QCOMPARE(press->colour.inkLimit, 0);
    QVERIFY(!press->colour.reduceInk);

    // A caption names the file unless told otherwise; the rest keeps its defaults.
    const std::optional<LayoutPreset> text = presetFromJson(
        json(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                 "caption": {"align": "top"}, "watermark": {"text": "PROOF"}})"));
    QVERIFY(text);
    QCOMPARE(text->text.caption.content, CaptionContent::FileName);
    QCOMPARE(text->text.caption.alignment, Qt::AlignTop | Qt::AlignHCenter);
    QCOMPARE(text->text.caption.fontSize, kDefaultCaptionSize);
    QCOMPARE(text->text.caption.ink, TextInk::White);
    QCOMPARE(text->text.watermark.text, QStringLiteral("PROOF"));
    QCOMPARE(text->text.watermark.ink, TextInk::White);
    QCOMPARE(text->text.watermark.opacity, kDefaultWatermarkOpacity);
    QVERIFY(!grid->text.isOn());
}

void TestPreset::rejectsBadPresets_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<QString>("error");

    QTest::newRow("no format") << QByteArray(R"({"version": 1, "mode": "poster"})")
                               << QStringLiteral("This is not a Prokrustes preset.");
    QTest::newRow("job file") << QByteArray(R"({"format": "prokrustes-job", "version": 1})")
                              << QStringLiteral("This is not a Prokrustes preset.");
    QTest::newRow("no version") << QByteArray(R"({"format": "prokrustes-preset"})")
                                << QStringLiteral("The preset has no valid version.");
    QTest::newRow("newer")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 2, "mode": "poster"})")
        << QStringLiteral("The preset needs a newer Prokrustes (format version 2).");
    QTest::newRow("no mode") << QByteArray(R"({"format": "prokrustes-preset", "version": 1})")
                             << QStringLiteral("The preset has no mode.");
    QTest::newRow("unknown mode")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "collage"})")
        << QStringLiteral("Invalid preset: \"mode\" must be one of poster, photo, grid, "
                          "contact, booklet.");
    QTest::newRow("contact sheet placed")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "contact",
                          "contact": {"cells": "placed"}})")
        << QStringLiteral("Invalid preset: \"contact.cells\" must be one of count, size.");
    QTest::newRow("first cell")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"cells": "placed", "firstCell": {"left": "-1 mm"}}})")
        << QStringLiteral("Invalid preset: \"grid.firstCell.left\" must be a length such as "
                          "\"10 mm\".");
    QTest::newRow("colour output")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "colour": {"output": "hexachrome"}})")
        << QStringLiteral("Invalid preset: \"colour.output\" must be one of rgb, cmyk.");
    QTest::newRow("intent")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "colour": {"output": "cmyk", "intent": "vivid"}})")
        << QStringLiteral("Invalid preset: \"colour.intent\" must be one of perceptual, "
                          "relative, saturation, absolute.");
    QTest::newRow("ink limit")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "colour": {"output": "cmyk", "inkLimit": 450}})")
        << QStringLiteral("Invalid preset: \"colour.inkLimit\" must be a whole number from 100 "
                          "to 400.");
    QTest::newRow("reduce ink")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "colour": {"output": "cmyk", "reduceInk": "yes"}})")
        << QStringLiteral("Invalid preset: \"colour.reduceInk\" must be true or false.");
    QTest::newRow("colour")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "colour": "cmyk"})")
        << QStringLiteral("Invalid preset: \"colour\" must be an object.");
    QTest::newRow("paper")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "paper": "B5"})")
        << QStringLiteral("Invalid preset: \"paper\" must be a size such as "
                          "\"100 x 150 mm\".");
    QTest::newRow("negative bleed")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "bleed": -3})")
        << QStringLiteral("Invalid preset: \"bleed\" must be a length such as \"10 mm\".");
    QTest::newRow("margin")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "margins": {"left": "wide"}})")
        << QStringLiteral("Invalid preset: \"margins.left\" must be a length such as "
                          "\"10 mm\".");
    QTest::newRow("mark")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "marks": {"guides": "yes"}})")
        << QStringLiteral("Invalid preset: \"marks.guides\" must be true or false.");
    QTest::newRow("columns")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"columns": 0}})")
        << QStringLiteral("Invalid preset: \"grid.columns\" must be a whole number from 1 to "
                          "50.");
    // The limits are those of the window and the command line (core/preset.h).
    QTest::newRow("too many columns")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "contact",
                          "contact": {"columns": 31}})")
        << QStringLiteral("Invalid preset: \"contact.columns\" must be a whole number from 1 "
                          "to 30.");
    QTest::newRow("too many sheets")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "poster": {"sizing": "sheets", "columns": 51}})")
        << QStringLiteral("Invalid preset: \"poster.columns\" must be a whole number from 0 "
                          "to 50.");
    QTest::newRow("too many copies")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"copies": 1000}})")
        << QStringLiteral("Invalid preset: \"grid.copies\" must be a whole number from 1 to "
                          "999, or \"fill\".");
    QTest::newRow("wide margin")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "margin": "12 cm"})")
        << QStringLiteral("Invalid preset: \"margin\" must be a length from 0 mm to 100 mm.");
    QTest::newRow("wide bleed")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "bleed": 25})")
        << QStringLiteral("Invalid preset: \"bleed\" must be a length from 0 mm to 20 mm.");
    QTest::newRow("wide gap")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "contact",
                          "contact": {"gap": "60 mm"}})")
        << QStringLiteral("Invalid preset: \"contact.gap\" must be a length from 0 mm to "
                          "50 mm.");
    QTest::newRow("far back offset")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"backs": {"images": "last", "down": "-21 mm"}}})")
        << QStringLiteral("Invalid preset: \"grid.backs.down\" must be a length from -20 mm "
                          "to 20 mm.");
    QTest::newRow("huge paper")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "paper": "20000 x 500 mm"})")
        << QStringLiteral("Invalid preset: \"paper\" must be a size with sides from 10 mm to "
                          "10000 mm.");
    QTest::newRow("tiny cell")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"cells": "size", "cell": "4 x 10 mm"}})")
        << QStringLiteral("Invalid preset: \"grid.cell\" must be a size with sides from 5 mm "
                          "to 2000 mm.");
    QTest::newRow("no copies")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"copies": 0}})")
        << QStringLiteral("Invalid preset: \"grid.copies\" must be a whole number from 1 to "
                          "999, or \"fill\".");
    QTest::newRow("backs")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"backs": {"images": "first"}}})")
        << QStringLiteral("Invalid preset: \"grid.backs.images\" must be one of none, last, "
                          "pairs.");
    QTest::newRow("back flip")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"backs": {"images": "last", "flip": "left"}}})")
        << QStringLiteral("Invalid preset: \"grid.backs.flip\" must be one of long-edge, "
                          "short-edge.");
    QTest::newRow("back offset")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"backs": {"images": "last", "right": "far"}}})")
        << QStringLiteral("Invalid preset: \"grid.backs.right\" must be a length such as "
                          "\"-0.5 mm\".");
    QTest::newRow("copies as words")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "grid": {"copies": "sheet"}})")
        << QStringLiteral("Invalid preset: \"grid.copies\" must be a whole number from 1 to "
                          "999, or \"fill\".");
    QTest::newRow("fraction")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "poster": {"rows": 1.5}})")
        << QStringLiteral("Invalid preset: \"poster.rows\" must be a whole number from 0 to "
                          "50.");
    QTest::newRow("dpi too low")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "dpi": 20})")
        << QStringLiteral("Invalid preset: \"dpi\" must be a whole number from 50 to 2400.");
    QTest::newRow("dpi as text")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "dpi": "300"})")
        << QStringLiteral("Invalid preset: \"dpi\" must be a whole number from 50 to 2400.");
    QTest::newRow("minimum dpi too high")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "poster",
                          "minDpi": 5000})")
        << QStringLiteral("Invalid preset: \"minDpi\" must be a whole number from 50 to "
                          "2400.");
    QTest::newRow("sizing")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "photo": {"sizing": "stretch"}})")
        << QStringLiteral("Invalid preset: \"photo.sizing\" must be one of fit, fill, exact.");
    QTest::newRow("fields")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "fields": {"text": "{n}"}})")
        << QStringLiteral("Invalid preset: \"fields\" must be a list of objects.");
    QTest::newRow("field")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "fields": [{"text": "{n}"}, "{Name}"]})")
        << QStringLiteral("Invalid preset: \"fields\" must be a list of objects.");
    QTest::newRow("field size")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "fields": [{"text": "{n}"}, {"size": 600}]})")
        << QStringLiteral("Invalid preset: \"fields[2].size\" must be a number from 2 to "
                          "500.");
    QTest::newRow("field width")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "fields": [{"width": "0.5 mm"}]})")
        << QStringLiteral("Invalid preset: \"fields[1].width\" must be a length from 1 mm "
                          "to 10000 mm.");
    QTest::newRow("field place")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "fields": [{"x": "-1 mm"}]})")
        << QStringLiteral("Invalid preset: \"fields[1].x\" must be a length such as "
                          "\"10 mm\".");
    QTest::newRow("field colour")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "fields": [{"colour": "navy"}]})")
        << QStringLiteral("Invalid preset: \"fields[1].colour\" must be a colour such as "
                          "\"#1d4e89\".");
    QTest::newRow("field fit")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "fields": [{"fit": "squeeze"}]})")
        << QStringLiteral("Invalid preset: \"fields[1].fit\" must be one of shrink, wrap, "
                          "clip.");
    QTest::newRow("field bold")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "fields": [{"bold": 1}]})")
        << QStringLiteral("Invalid preset: \"fields[1].bold\" must be true or false.");
    QTest::newRow("numbering step")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "numbering": {"step": 0}})")
        << QStringLiteral("Invalid preset: \"numbering.step\" must be a whole number from 1 "
                          "to 10000.");
    QTest::newRow("numbering digits")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "numbering": {"digits": 10}})")
        << QStringLiteral("Invalid preset: \"numbering.digits\" must be a whole number from "
                          "0 to 9.");
    QTest::newRow("picture column")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "pictureColumn": 3})")
        << QStringLiteral("Invalid preset: \"pictureColumn\" must be text.");
    QTest::newRow("caption content")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "caption": {"content": "exif"}})")
        << QStringLiteral("Invalid preset: \"caption.content\" must be one of name, date, "
                          "name-date, text, none.");
    QTest::newRow("caption size")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "caption": {"size": 100}})")
        << QStringLiteral("Invalid preset: \"caption.size\" must be a number from 4 to 72.");
    QTest::newRow("caption colour")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo",
                          "caption": {"colour": "red"}})")
        << QStringLiteral("Invalid preset: \"caption.colour\" must be one of white, black, "
                          "black-on-white.");
    QTest::newRow("watermark colour")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "watermark": {"text": "PROOF", "colour": "black-on-white"}})")
        << QStringLiteral("Invalid preset: \"watermark.colour\" must be one of white, black.");
    QTest::newRow("watermark opacity")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "grid",
                          "watermark": {"text": "PROOF", "opacity": 0}})")
        << QStringLiteral("Invalid preset: \"watermark.opacity\" must be a whole number from 5 "
                          "to 100.");
    QTest::newRow("mode object")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "contact",
                          "contact": []})")
        << QStringLiteral("Invalid preset: \"contact\" must be an object.");
    QTest::newRow("binding")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "booklet",
                          "booklet": {"binding": "spiral"}})")
        << QStringLiteral("Invalid preset: \"booklet.binding\" must be one of saddle, "
                          "signatures.");
    QTest::newRow("empty signatures")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "booklet",
                          "booklet": {"binding": "signatures", "sheetsPerSignature": 0}})")
        << QStringLiteral("Invalid preset: \"booklet.sheetsPerSignature\" must be a whole "
                          "number from 1 to 16.");
    QTest::newRow("thick signatures")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "booklet",
                          "booklet": {"binding": "signatures", "sheetsPerSignature": 17}})")
        << QStringLiteral("Invalid preset: \"booklet.sheetsPerSignature\" must be a whole "
                          "number from 1 to 16.");
    QTest::newRow("thick paper")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "booklet",
                          "booklet": {"paperThickness": "2 mm"}})")
        << QStringLiteral("Invalid preset: \"booklet.paperThickness\" must be a length from "
                          "0 mm to 1 mm.");
    QTest::newRow("binding edge")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "booklet",
                          "booklet": {"bindingEdge": "top"}})")
        << QStringLiteral("Invalid preset: \"booklet.bindingEdge\" must be one of left, right.");
    QTest::newRow("folds")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "booklet",
                          "booklet": {"folds": 4}})")
        << QStringLiteral("Invalid preset: \"booklet.folds\" must be a whole number from 1 "
                          "to 3.");
    QTest::newRow("page size")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "booklet",
                          "booklet": {"pageSize": "5 x 100 mm"}})")
        << QStringLiteral("Invalid preset: \"booklet.pageSize\" must be a size with sides from "
                          "10 mm to 10000 mm.");
}

void TestPreset::rejectsBadPresets()
{
    QFETCH(QByteArray, text);
    QFETCH(QString, error);
    QString message;
    QVERIFY(!presetFromJson(QJsonDocument::fromJson(text).object(), &message));
    QCOMPARE(message, error);
}

void TestPreset::plansLikeTheSpecs()
{
    LayoutPreset preset;
    PosterSpec spec;
    spec.paperSize = preset.paperSize;
    spec.margins = preset.margins;
    spec.overlap = preset.poster.overlap;

    preset.poster.length = mmToPt(600.0);
    spec.posterSize = QSizeF(mmToPt(600.0), mmToPt(400.0));
    PosterPlan plan = planPoster(preset, 1.5);
    QVERIFY(near(plan.posterSize, planPoster(spec).posterSize));
    QCOMPARE(plan.sheetCount(), planPoster(spec).sheetCount());

    preset.poster.sizing = PosterSizing::Height;
    preset.poster.length = mmToPt(400.0);
    QVERIFY(near(planPoster(preset, 1.5).posterSize, spec.posterSize));

    preset.poster.sizing = PosterSizing::Sheets;
    preset.poster.columns = 2;
    preset.poster.rows = 0;
    plan = planPoster(preset, 1.5);
    QCOMPARE(plan.columns, 2);
    QCOMPARE(planPosterToFit(spec, 1.5, 2, 0).posterSize, plan.posterSize);

    QVERIFY(!planPoster(LayoutPreset(), 0.0).isValid());

    LayoutPreset photo;
    photo.mode = LayoutMode::Photo;
    photo.photo.sizing = PhotoSizing::Exact;
    photo.bleed = mmToPt(2.0);
    const PhotoPlan photoPlan = planPhoto(photo, 1.5);
    QVERIFY(photoPlan.isValid());
    QVERIFY(near(photoPlan.frame.size(), QSizeF(mmToPt(150.0), mmToPt(100.0))));
    QVERIFY(near(photoPlan.bleed, mmToPt(2.0)));

    LayoutPreset grid;
    grid.mode = LayoutMode::Grid;
    grid.grid.cells.columns = 3;
    grid.grid.cells.rows = 4;
    grid.grid.cells.columnGap = mmToPt(4.0);
    grid.grid.cells.rowGap = mmToPt(1.0);
    const GridPlan gridPlan = planGrid(grid, 1.0);
    QCOMPARE(gridPlan.columns, 3);
    QCOMPARE(gridPlan.rows, 4);
    QVERIFY(near(gridPlan.columnGap, mmToPt(4.0)));
    QVERIFY(near(gridPlan.rowGap, mmToPt(1.0)));

    // 10 x 15 cm cells on A4 with 5 mm margins: two upright and one across.
    LayoutPreset postcards;
    postcards.mode = LayoutMode::Grid;
    postcards.margins = QMarginsF(mmToPt(5.0), mmToPt(5.0), mmToPt(5.0), mmToPt(5.0));
    postcards.grid.cells.cells = GridCells::Size;
    postcards.grid.cells.cellSize = QSizeF(mmToPt(100.0), mmToPt(150.0));
    QCOMPARE(planGrid(postcards, 1.5).cellsPerSheet(), 2);
    postcards.grid.mixedOrientation = true;
    QCOMPARE(planGrid(postcards, 1.5).cellsPerSheet(), 3);

    LayoutPreset contact;
    contact.mode = LayoutMode::Contact;
    const ContactPlan contactPlan = planContactSheet(contact, 1.5);
    QCOMPARE(contactPlan.grid.columns, 4);
    QCOMPARE(contactPlan.grid.rows, 5);
    QCOMPARE(contactPlan.captions.size(), size_t(20));
}

void TestPreset::laysOutEachMode()
{
    LayoutPreset preset;
    preset.poster.sizing = PosterSizing::Sheets;
    std::vector<GridImage> images{photo(3000, 2000), photo(2000, 3000)};
    images[0].adjust.quarterTurns = 1; // now portrait
    Layout layout = presetLayout(preset, images);
    QVERIFY(layout.isValid());
    QCOMPARE(layout.sheetCount(), 9);
    for (const Sheet &sheet : layout.sheets) {
        QCOMPARE(sheet.placements.size(), size_t(1));
        QCOMPARE(sheet.placements.front().image, 0);
        QCOMPARE(sheet.placements.front().quarterTurns, 1);
    }

    preset.mode = LayoutMode::Photo;
    QCOMPARE(presetLayout(preset, images).sheetCount(), 1);

    preset.mode = LayoutMode::Grid;
    images.resize(5, photo(1500, 1000));
    layout = presetLayout(preset, images);
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(layout.sheets[1].placements.size(), size_t(1));
    QCOMPARE(layout.sheets[1].placements.front().image, 4);

    preset.mode = LayoutMode::Contact;
    images[0].caption = QStringLiteral("first.jpg");
    layout = presetLayout(preset, images, QStringLiteral("Holiday"));
    QCOMPARE(layout.sheetCount(), 1);
    QStringList texts;
    for (const SheetLabel &label : layout.sheets[0].labels)
        texts << label.text;
    QVERIFY(texts.contains(QStringLiteral("Holiday")));
    QVERIFY(texts.contains(QStringLiteral("first.jpg")));

    preset.contact.title = QStringLiteral("Chosen");
    texts.clear();
    layout = presetLayout(preset, images, QStringLiteral("Holiday"));
    for (const SheetLabel &label : layout.sheets[0].labels)
        texts << label.text;
    QVERIFY(texts.contains(QStringLiteral("Chosen")));
    QVERIFY(!texts.contains(QStringLiteral("Holiday")));

    // Five pages and three blanks before the last on two sheets, each with its back.
    preset.mode = LayoutMode::Booklet;
    layout = presetLayout(preset, images);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 4);
    QCOMPARE(layout.duplex, std::optional(DuplexFlip::ShortEdge));
    QVERIFY(layout.sheets[1].back);
    // The last page outside, as the back cover.
    QCOMPARE(layout.sheets[0].placements.size(), size_t(2));
    QCOMPARE(layout.sheets[0].placements[0].image, 4);
    QCOMPARE(layout.sheets[0].placements[1].image, 0);
    QCOMPARE(planBooklet(preset, 5, 1.0).blankPages(), 3);
    // Crop marks take room beside the pages: all of them fit.
    QVERIFY(!missingMarks(layout, preset.marks, preset.mode).cropMarks);
    preset.booklet.binding = Binding::Signatures;
    preset.booklet.sheetsPerSignature = 1;
    QCOMPARE(planBooklet(preset, 5, 1.0).signatureCount(), 2);
    // Folded twice, bound at the right, with pages of their own size: one sheet of eight
    // pages, the front cover upright at the bottom left.
    preset.booklet.binding = Binding::SaddleStitch;
    preset.booklet.folds = 2;
    preset.booklet.edge = BindingEdge::Right;
    preset.booklet.pageSize = QSizeF(mmToPt(80.0), mmToPt(110.0));
    preset.margins = QMarginsF();
    const BookletPlan quarto = planBooklet(preset, 5, 1.0);
    QVERIFY2(quarto.isValid(), qPrintable(quarto.error));
    QCOMPARE(quarto.pageSize, QSizeF(mmToPt(80.0), mmToPt(110.0)));
    QCOMPARE(quarto.edge, BindingEdge::Right);
    QCOMPARE(quarto.blankPages(), 3);
    layout = presetLayout(preset, images);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    // Outside: pages 4 and 5 (a blank) upside down over 1 and 8, the last page.
    QCOMPARE(layout.sheets[0].placements.size(), size_t(3));
    const Placement &cover = layout.sheets[0].placements[1];
    QCOMPARE(cover.image, 0);
    QCOMPARE(cover.quarterTurns, 1); // the image's own turn
    QVERIFY(cover.trim.right() <= quarto.sheetSize.width() / 2.0 + 1e-6);
    QVERIFY(cover.trim.top() >= quarto.sheetSize.height() / 2.0);
    QCOMPARE(layout.sheets[0].placements[0].image, 3);
    QCOMPARE(layout.sheets[0].placements[0].quarterTurns, 2);
    QCOMPARE(presetDuplex(preset, 1.0), std::optional(quarto.flip()));
}

void TestPreset::layoutNeedsAnImage()
{
    LayoutPreset preset;
    QCOMPARE(presetLayout(preset, {}).error, QStringLiteral("There is no image to place."));
    QCOMPARE(presetLayout(preset, {photo(0, 0)}).error, QStringLiteral("The image has no size."));
    preset.mode = LayoutMode::Grid;
    QVERIFY(!presetLayout(preset, {}).isValid());
}

// Photos and grids print all of the text, contact sheets and booklets the watermark alone,
// posters none.
void TestPreset::layoutsPrintText()
{
    LayoutPreset preset;
    preset.text.caption.content = CaptionContent::FileName;
    preset.text.watermark.text = QStringLiteral("PROOF");
    std::vector<GridImage> images{photo(3000, 2000), photo(2000, 3000)};
    images[0].name = QStringLiteral("first.jpg");
    images[1].name = QStringLiteral("second.jpg");
    const auto texts = [&](LayoutMode mode) {
        preset.mode = mode;
        QStringList words;
        for (const Sheet &sheet : presetLayout(preset, images).sheets) {
            for (const PictureText &text : sheet.texts)
                words << text.text;
        }
        return words;
    };
    QCOMPARE(texts(LayoutMode::Photo), QStringList({"PROOF", "first.jpg"}));
    QCOMPARE(texts(LayoutMode::Grid), QStringList({"PROOF", "first.jpg", "PROOF", "second.jpg"}));
    QCOMPARE(texts(LayoutMode::Contact), QStringList({"PROOF", "PROOF"}));
    QCOMPARE(texts(LayoutMode::Booklet), QStringList({"PROOF", "PROOF"}));
    QCOMPARE(texts(LayoutMode::Poster), QStringList());
    QVERIFY(!printsCaptions(LayoutMode::Booklet));
    QVERIFY(printsWatermark(LayoutMode::Booklet));
    QVERIFY(printsCaptions(LayoutMode::Grid));
    QVERIFY(!printsCaptions(LayoutMode::Contact));
    QVERIFY(printsWatermark(LayoutMode::Contact));
    QVERIFY(!printsWatermark(LayoutMode::Poster));
    QVERIFY(!modeText(LayoutMode::Contact, preset.text).caption.isOn());
}

void TestPreset::fieldKeys()
{
    QCOMPARE(textFitKeys(), (QStringList{QStringLiteral("shrink"), QStringLiteral("wrap"),
                                         QStringLiteral("clip")}));
    for (const QString &key : textFitKeys())
        QCOMPARE(textFitKey(textFitFromKey(key).value()), key);
    QVERIFY(textFitFromKey(u"Wrap") == TextFit::Wrap);
    QVERIFY(!textFitFromKey(u"elide"));
    QCOMPARE(colourKey(0x1d4e89), QStringLiteral("#1d4e89"));
    QCOMPARE(colourKey(0), QStringLiteral("#000000"));
    QCOMPARE(colourFromKey(u"#1D4E89").value(), quint32(0x1d4e89));
    QCOMPARE(colourFromKey(u" #ffffff ").value(), quint32(0xffffff));
    for (const char16_t *bad : {u"1d4e89", u"#1d4e8", u"#1d4e899", u"#1d4g89", u"#-1d4e8",
                                u"#+1d4e8", u"navy"})
        QVERIFY2(!colourFromKey(QStringView(bad)), qPrintable(QString::fromUtf16(bad)));
}

void TestPreset::writesFields()
{
    LayoutPreset preset;
    preset.mode = LayoutMode::Grid;
    // No fields, no numbering of its own and no picture column: nothing of them is written.
    QJsonObject written = presetToJson(preset);
    QVERIFY(!written.contains(u"fields"));
    QVERIFY(!written.contains(u"numbering"));
    QVERIFY(!written.contains(u"pictureColumn"));

    TextField field;
    field.text = QStringLiteral("{Name}");
    field.box = QRectF(mmToPt(5.0), mmToPt(10.0), mmToPt(40.0), mmToPt(8.0));
    preset.fields.fields.push_back(field);
    preset.fields.numbering.digits = 3;
    preset.fields.pictureColumn = QStringLiteral("Photo");
    written = presetToJson(preset);
    QCOMPARE(written.value(u"fields"), QJsonValue(QJsonArray{json(R"({
        "text": "{Name}", "x": "5 mm", "y": "10 mm", "width": "40 mm", "height": "8 mm",
        "size": 12, "bold": false, "italic": false, "colour": "#000000", "align": "left",
        "fit": "shrink"})")}));
    QCOMPARE(written.value(u"numbering").toObject(),
             json(R"({"start": 1, "step": 1, "digits": 3})"));
    QCOMPARE(written.value(u"pictureColumn").toString(), QStringLiteral("Photo"));

    // A short field takes the defaults for the rest, and lengths in any unit.
    const std::optional<LayoutPreset> read = presetFromJson(json(R"({
        "format": "prokrustes-preset", "version": 1, "mode": "photo",
        "fields": [{"text": "{n}", "x": "1 cm", "width": "2 in", "font": " Liberation Sans "}],
        "numbering": {"start": 0}})"));
    QVERIFY(read);
    QCOMPARE(read->fields.fields.size(), size_t(1));
    const TextField &short_ = read->fields.fields.front();
    QVERIFY(near(short_.box.x(), mmToPt(10.0)));
    QVERIFY(near(short_.box.y(), TextField{}.box.y()));
    QVERIFY(near(short_.box.width(), inToPt(2.0)));
    QCOMPARE(short_.family, QStringLiteral("Liberation Sans"));
    QCOMPARE(short_.fit, TextFit::Shrink);
    QCOMPARE(read->fields.numbering.start, 0);
    QCOMPARE(read->fields.numbering.step, 1);
}

QTEST_GUILESS_MAIN(TestPreset)
#include "tst_preset.moc"
