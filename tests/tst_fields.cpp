// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/datatable.h"
#include "core/fields.h"
#include "core/preset.h"
#include "core/units.h"

#include <QTest>

#include <cmath>
#include <memory>

using namespace pk::core;

namespace {

constexpr double kTolerance = 1e-6;

bool near(const QRectF &a, const QRectF &b)
{
    return std::abs(a.x() - b.x()) < kTolerance && std::abs(a.y() - b.y()) < kTolerance
           && std::abs(a.width() - b.width()) < kTolerance
           && std::abs(a.height() - b.height()) < kTolerance;
}

DataTable table(const char *csv)
{
    QString error;
    const std::optional<DataTable> parsed = parseCsv(QByteArray(csv), &error);
    if (!parsed)
        qFatal("bad test CSV: %s", qPrintable(error));
    return *parsed;
}

GridImage photo(double width, double height, const QString &name = {})
{
    return {QSizeF(width, height), {}, {}, name, {}};
}

TextField field(const QString &text, const QRectF &box = QRectF(10, 20, 100, 30))
{
    TextField field;
    field.text = text;
    field.box = box;
    return field;
}

// Business cards ten to an A4 sheet, with one field.
LayoutPreset cards(const QString &text)
{
    LayoutPreset preset;
    preset.mode = LayoutMode::Grid;
    preset.margins = QMarginsF(mmToPt(5), mmToPt(5), mmToPt(5), mmToPt(5));
    preset.grid.cells.cells = GridCells::Size;
    preset.grid.cells.cellSize = QSizeF(mmToPt(85), mmToPt(55));
    preset.fields.fields.push_back(field(text));
    return preset;
}

PieceData rowsOf(const char *csv, const QString &name = QStringLiteral("names.csv"))
{
    PieceData data;
    data.table = std::make_shared<const DataTable>(table(csv));
    data.name = name;
    return data;
}

// The texts on the fronts of a layout, sheet by sheet.
QStringList texts(const Layout &layout)
{
    QStringList all;
    for (const Sheet &sheet : layout.sheets) {
        for (const PictureText &text : sheet.texts)
            all << text.text;
    }
    return all;
}

} // namespace

class TestFields : public QObject
{
    Q_OBJECT

private slots:
    void readsCsv();
    void detectsTheSeparator();
    void readsQuotes();
    void readsUtf8WithBom();
    void rejectsBadCsv();
    void findsColumns();
    void numbersPieces();
    void expandsPlaceholders();
    void listsColumns();
    void turnsBoxesWithThePiece_data();
    void turnsBoxesWithThePiece();
    void framesThePieces();
    void addsFieldsToEveryPiece();
    void numbersCopiesOfAGrid();
    void gridCellsFromRows();
    void rowsHaveTheirPictures();
    void rowsWithBacks();
    void photoSheetsFromRows();
    void photosNumberedInParts();
    void layoutReportsEmptyData();
    void fieldsOnlyForPhotosAndGrids();
};

void TestFields::readsCsv()
{
    const DataTable names = table("Name,Role\nAda Lovelace,Analyst\r\nAlan Turing,Codebreaker\n\n");
    QCOMPARE(names.columns, (QStringList{QStringLiteral("Name"), QStringLiteral("Role")}));
    QCOMPARE(names.rowCount(), 2);
    QCOMPARE(names.value(0, 0), QStringLiteral("Ada Lovelace"));
    QCOMPARE(names.value(1, 1), QStringLiteral("Codebreaker"));
    QCOMPARE(names.value(2, 0), QString());
    QCOMPARE(names.value(0, 5), QString());

    // Short rows get empty values, long ones lose the rest; values are trimmed.
    const DataTable ragged = table(" A , B ,C\n1\n1, 2 ,3,4,5\n");
    QCOMPARE(ragged.columns, (QStringList{QStringLiteral("A"), QStringLiteral("B"),
                                          QStringLiteral("C")}));
    QCOMPARE(ragged.rows[0], (QStringList{QStringLiteral("1"), QString(), QString()}));
    QCOMPARE(ragged.rows[1], (QStringList{QStringLiteral("1"), QStringLiteral("2"),
                                          QStringLiteral("3")}));

    // A header alone is a table without rows; a last line without a line break counts.
    QCOMPARE(table("Name").rowCount(), 0);
    QCOMPARE(table("Name\nAda").rowCount(), 1);
    // A row of empty values is a row.
    QCOMPARE(table("A,B\n,\n").rowCount(), 1);
}

void TestFields::detectsTheSeparator()
{
    // Spreadsheets where the comma is the decimal mark write semicolons.
    const DataTable semicolons = table("Jméno;Cena\nKarel;12,50\n");
    QCOMPARE(semicolons.columns.size(), 2);
    QCOMPARE(semicolons.value(0, 1), QStringLiteral("12,50"));
    const DataTable tabs = table("Name\tCity, Country\nAda\tLondon, UK\n");
    QCOMPARE(tabs.value(0, 1), QStringLiteral("London, UK"));
    // Separators inside quotes do not count.
    const DataTable quoted = table("\"Last; First\",Age\n\"Lovelace; Ada\",36\n");
    QCOMPARE(quoted.columns, (QStringList{QStringLiteral("Last; First"), QStringLiteral("Age")}));
    QCOMPARE(quoted.value(0, 0), QStringLiteral("Lovelace; Ada"));
}

void TestFields::readsQuotes()
{
    const DataTable quotes =
        table("Name,Note\n\"Doe, Jane\",\"She said \"\"hi\"\"\"\n\"Two\nlines\", \" spaced \"\n");
    QCOMPARE(quotes.rowCount(), 2);
    QCOMPARE(quotes.value(0, 0), QStringLiteral("Doe, Jane"));
    QCOMPARE(quotes.value(0, 1), QStringLiteral("She said \"hi\""));
    QCOMPARE(quotes.value(1, 0), QStringLiteral("Two\nlines"));
    // Spaces inside quotes are the value's own.
    QCOMPARE(quotes.value(1, 1), QStringLiteral(" spaced "));
    // A quote inside an unquoted value is just a character.
    QCOMPARE(table("A\n5\" floppy\n").value(0, 0), QStringLiteral("5\" floppy"));
}

void TestFields::readsUtf8WithBom()
{
    const QByteArray withBom = QByteArray("\xEF\xBB\xBF") + QStringLiteral("Jméno\nŽofie\n").toUtf8();
    QString error;
    const std::optional<DataTable> read = parseCsv(withBom, &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->columns, QStringList{QStringLiteral("Jméno")});
    QCOMPARE(read->value(0, 0), QStringLiteral("Žofie"));
    const std::optional<DataTable> without = parseCsv(QStringLiteral("Jméno\nŽofie\n").toUtf8());
    QVERIFY(without);
    QCOMPARE(without->columns, read->columns);
}

void TestFields::rejectsBadCsv()
{
    QString error;
    // Windows-1250, as older spreadsheets save Czech.
    QVERIFY(!parseCsv(QByteArray("Jm\xE9no\n\x8Aimon\n"), &error));
    QVERIFY(error.contains(QStringLiteral("UTF-8")));
    QVERIFY(!parseCsv(QByteArray(), &error));
    QVERIFY(error.contains(QStringLiteral("header")));
    QVERIFY(!parseCsv(QByteArray("\n\n  \n"), &error));
    QVERIFY(!parseCsv(QByteArray("Name\n\"Ada\n"), &error));
    QVERIFY(error.contains(QStringLiteral("quote")));
    QByteArray many("N\n");
    for (int i = 0; i <= kMaxDataRows; ++i)
        many += "x\n";
    QVERIFY(!parseCsv(many, &error));
    QVERIFY(error.contains(QStringLiteral("rows")));
    many.chop(2);
    QVERIFY(parseCsv(many));
}

void TestFields::findsColumns()
{
    const DataTable names = table("Name,name,First name\nA,B,C\n");
    QCOMPARE(names.columnIndex(u"Name"), 0);
    QCOMPARE(names.columnIndex(u"name"), 1);
    QCOMPARE(names.columnIndex(u"NAME"), 0); // any case, the first such
    QCOMPARE(names.columnIndex(u" First name "), 2);
    QCOMPARE(names.columnIndex(u"Surname"), -1);
}

void TestFields::numbersPieces()
{
    QCOMPARE(pieceNumber({}, 0), QStringLiteral("1"));
    QCOMPARE(pieceNumber({}, 41), QStringLiteral("42"));
    const Numbering tickets{100, 5, 4};
    QCOMPARE(pieceNumber(tickets, 0), QStringLiteral("0100"));
    QCOMPARE(pieceNumber(tickets, 3), QStringLiteral("0115"));
    QCOMPARE(pieceNumber(tickets, 3, 0), QStringLiteral("115"));
    QCOMPARE(pieceNumber(tickets, 3, 6), QStringLiteral("000115"));
    // More digits than asked for stay.
    QCOMPARE(pieceNumber({12345, 1, 3}, 0), QStringLiteral("12345"));
}

void TestFields::expandsPlaceholders()
{
    const DataTable names = table("Name,City\nAda,London\n");
    const Numbering numbering{7, 1, 0};
    QCOMPARE(fieldText(QStringLiteral("{Name} from {City}"), numbering, 0, &names, 0),
             QStringLiteral("Ada from London"));
    QCOMPARE(fieldText(QStringLiteral("No. {n}"), numbering, 2, &names, 0),
             QStringLiteral("No. 9"));
    QCOMPARE(fieldText(QStringLiteral("No. {n:000}/2026"), numbering, 2, &names, 0),
             QStringLiteral("No. 009/2026"));
    // Names in any case and with spaces around them.
    QCOMPARE(fieldText(QStringLiteral("{ name }"), numbering, 0, &names, 0),
             QStringLiteral("Ada"));
    // Doubled braces are braces; a lone closing brace is one too.
    QCOMPARE(fieldText(QStringLiteral("{{Name}} = {Name} }"), numbering, 0, &names, 0),
             QStringLiteral("{Name} = Ada }"));
    QCOMPARE(fieldText(QStringLiteral("{{{Name}}}"), numbering, 0, &names, 0),
             QStringLiteral("{Ada}"));
    // Unknown columns and malformed placeholders stay as written.
    QCOMPARE(fieldText(QStringLiteral("{Nmae} {n:abc} {n:} { {City"), numbering, 0, &names, 0),
             QStringLiteral("{Nmae} {n:abc} {n:} { {City"));
    // Without a row, columns stay as written and the number still counts.
    QCOMPARE(fieldText(QStringLiteral("{Name} {n}"), numbering, 1, nullptr, -1),
             QStringLiteral("{Name} 8"));
    QCOMPARE(fieldText(QStringLiteral("{Name}"), numbering, 1, &names, -1),
             QStringLiteral("{Name}"));
}

void TestFields::listsColumns()
{
    QCOMPARE(fieldColumns(QStringLiteral("{First} {Last}, {n:00} {{Not}} {First} { }")),
             (QStringList{QStringLiteral("First"), QStringLiteral("Last")}));
    FieldSettings settings;
    QVERIFY(!usesNumber(settings));
    settings.fields.push_back(field(QStringLiteral("{Name}")));
    settings.fields.push_back(field(QStringLiteral("{Title} {Nmae}")));
    QVERIFY(!usesNumber(settings));
    settings.fields.push_back(field(QStringLiteral("{n:0000}")));
    QVERIFY(usesNumber(settings));
    settings.pictureColumn = QStringLiteral("Photo");
    QCOMPARE(missingColumns(settings, table("Name,Title\nA,B\n")),
             (QStringList{QStringLiteral("Nmae"), QStringLiteral("Photo")}));
    QVERIFY(missingColumns(settings, table("name,title,nmae,photo\n")).isEmpty());
}

void TestFields::turnsBoxesWithThePiece_data()
{
    QTest::addColumn<int>("turns");
    QTest::addColumn<QRectF>("onSheet");
    // A piece 100 × 60 upright, its box 10, 5 from its top-left corner and 30 × 20.
    // Turned a quarter clockwise, the piece lies 60 × 100 in a trim at 200, 300: its top-left
    // corner is the trim's top-right one.
    QTest::newRow("upright") << 0 << QRectF(210, 305, 30, 20);
    QTest::newRow("quarter") << 1 << QRectF(235, 310, 20, 30);
    QTest::newRow("half") << 2 << QRectF(260, 335, 30, 20);
    QTest::newRow("three quarters") << 3 << QRectF(205, 360, 20, 30);
}

void TestFields::turnsBoxesWithThePiece()
{
    QFETCH(int, turns);
    QFETCH(QRectF, onSheet);
    const QSizeF upright(100, 60);
    const QRectF trim(QPointF(200, 300), turns % 2 ? upright.transposed() : upright);
    const QRectF box(10, 5, 30, 20);
    QVERIFY2(near(pieceToSheet(box, trim, turns), onSheet),
             qPrintable(QStringLiteral("%1 %2 %3 %4")
                            .arg(pieceToSheet(box, trim, turns).x())
                            .arg(pieceToSheet(box, trim, turns).y())
                            .arg(pieceToSheet(box, trim, turns).width())
                            .arg(pieceToSheet(box, trim, turns).height())));
    QVERIFY(near(sheetToPiece(onSheet, trim, turns), box));
}

void TestFields::framesThePieces()
{
    // A photo turned by its adjustment lies upright as the adjustment turns it: only turns
    // beyond those of its image count.
    GridImage turned = photo(3000, 2000);
    turned.adjust.quarterTurns = 1;
    Sheet sheet;
    Placement placement;
    placement.image = 1;
    placement.trim = QRectF(10, 10, 100, 150);
    placement.quarterTurns = 2;
    sheet.placements.push_back(placement);
    placement.image = 0;
    placement.quarterTurns = 1;
    sheet.placements.push_back(placement);
    const std::vector<PieceFrame> frames = pieceFrames(sheet, {photo(3000, 2000), turned});
    QCOMPARE(frames.size(), size_t(2));
    QCOMPARE(frames[0].turns, 1);
    QCOMPARE(frames[1].turns, 1);
    QCOMPARE(frames[0].trim, placement.trim);
    sheet.back = true;
    QVERIFY(pieceFrames(sheet, {photo(3000, 2000), turned}).empty());
}

void TestFields::addsFieldsToEveryPiece()
{
    FieldSettings settings;
    TextField name = field(QStringLiteral("Card {n}"), QRectF(10, 20, 100, 30));
    name.family = QStringLiteral("DejaVu Serif");
    name.size = 14.0;
    name.bold = true;
    name.italic = true;
    name.colour = 0x1d4e89;
    name.alignment = Qt::AlignRight | Qt::AlignBottom;
    name.fit = TextFit::Wrap;
    settings.fields.push_back(name);
    settings.fields.push_back(field(QStringLiteral("  "))); // empty: left out

    Sheet sheet;
    addPieceFields(sheet, {QRectF(200, 300, 60, 100), 1}, settings, 4, nullptr, -1);
    QCOMPARE(sheet.texts.size(), size_t(1));
    const PictureText &text = sheet.texts.front();
    QCOMPARE(text.text, QStringLiteral("Card 5"));
    QCOMPARE(text.size, QSizeF(100, 30));
    QCOMPARE(text.angle, 90.0);
    // The box is 30 × 100 on the sheet, at 260 - 20 - 30, 300 + 10.
    QVERIFY(std::abs(text.centre.x() - 225.0) < kTolerance);
    QVERIFY(std::abs(text.centre.y() - 360.0) < kTolerance);
    QCOMPARE(text.clip, QRectF(200, 300, 60, 100));
    QCOMPARE(text.family, name.family);
    QCOMPARE(text.fontSize, 14.0);
    QVERIFY(text.bold && text.italic);
    QCOMPARE(text.colour.value(), quint32(0x1d4e89));
    QCOMPARE(text.alignment, name.alignment);
    QCOMPARE(text.fit, TextFit::Wrap);
}

void TestFields::numbersCopiesOfAGrid()
{
    // Ten cards of one picture on a sheet, three of another: numbered from 1 in their
    // order, on the next sheet on.
    LayoutPreset preset = cards(QStringLiteral("{n:000}"));
    preset.grid.copies = 10;
    preset.fields.numbering.start = 1;
    Layout layout = presetLayout(preset, {photo(850, 550), photo(850, 550)});
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    const QStringList numbers = texts(layout);
    QCOMPARE(numbers.size(), 20);
    QCOMPARE(numbers.first(), QStringLiteral("001"));
    QCOMPARE(numbers.at(10), QStringLiteral("011"));
    QCOMPARE(numbers.last(), QStringLiteral("020"));
    // The fields come before the watermark, which lies over them.
    preset.text.watermark.text = QStringLiteral("PROOF");
    layout = presetLayout(preset, {photo(850, 550)});
    QCOMPARE(layout.sheets.front().texts.front().text, QStringLiteral("001"));
    QCOMPARE(layout.sheets.front().texts.back().text, QStringLiteral("PROOF"));
    // Backs get no fields.
    preset.text = {};
    preset.grid.backs.images = BackImages::Last;
    layout = presetLayout(preset, {photo(850, 550), photo(850, 550)});
    QCOMPARE(layout.sheetCount(), 2);
    QVERIFY(layout.sheets[1].back);
    QVERIFY(layout.sheets[1].texts.empty());
    QCOMPARE(layout.sheets[0].texts.size(), size_t(10));
}

void TestFields::gridCellsFromRows()
{
    // Thirteen names on cards ten to a sheet: thirteen cards on two sheets, whatever the
    // copies say.
    QByteArray csv("Name\n");
    for (int i = 1; i <= 13; ++i)
        csv += "Guest " + QByteArray::number(i) + "\n";
    PieceData data;
    data.table = std::make_shared<const DataTable>(table(csv.constData()));
    LayoutPreset preset = cards(QStringLiteral("{Name} ({n})"));
    preset.grid.copies = kFillSheet;
    const Layout layout = presetLayout(preset, {photo(850, 550)}, QString(), data);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(layout.sheets[0].placements.size(), size_t(10));
    QCOMPARE(layout.sheets[1].placements.size(), size_t(3));
    for (const Sheet &sheet : layout.sheets) {
        for (const Placement &placement : sheet.placements)
            QCOMPARE(placement.image, 0);
    }
    const QStringList names = texts(layout);
    QCOMPARE(names.size(), 13);
    QCOMPARE(names.first(), QStringLiteral("Guest 1 (1)"));
    QCOMPARE(names.last(), QStringLiteral("Guest 13 (13)"));
    QVERIFY(laysOutRows(LayoutMode::Grid, data));
    QVERIFY(!laysOutRows(LayoutMode::Contact, data));
    QVERIFY(!laysOutRows(LayoutMode::Grid, PieceData{}));
}

void TestFields::rowsHaveTheirPictures()
{
    // Badges with a photo of each guest: a row names its picture, or shows the image of
    // the list; a turned photo turns its fields with it.
    PieceData data = rowsOf("Name,Photo\nAda,ada.jpg\nAlan,\nGrace,grace.jpg\n");
    data.pictures = {photo(550, 850, QStringLiteral("ada.jpg")),
                     photo(850, 550, QStringLiteral("grace.jpg"))};
    data.rowPictures = {0, -1, 1};
    LayoutPreset preset = cards(QStringLiteral("{Name}"));
    preset.fields.pictureColumn = QStringLiteral("Photo");
    preset.text.caption.content = CaptionContent::FileName;
    const Layout layout =
        presetLayout(preset, {photo(850, 550, QStringLiteral("badge.png"))}, QString(), data);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    const Sheet &sheet = layout.sheets.front();
    QCOMPARE(sheet.placements.size(), size_t(3));
    QCOMPARE(sheet.placements[0].image, 1); // after the one image of the list
    QCOMPARE(sheet.placements[1].image, 0);
    QCOMPARE(sheet.placements[2].image, 2);
    // Ada's upright photo turns to lie in her card, and her name with it.
    QCOMPARE(sheet.placements[0].quarterTurns, 1);
    QCOMPARE(sheet.texts[0].text, QStringLiteral("Ada"));
    QCOMPARE(sheet.texts[0].angle, 90.0);
    // Captions, over the fields, name each row's own picture.
    QStringList captions;
    for (const PictureText &text : sheet.texts)
        captions << text.text;
    QCOMPARE(captions, (QStringList{QStringLiteral("Ada"), QStringLiteral("Alan"),
                                    QStringLiteral("Grace"), QStringLiteral("ada.jpg"),
                                    QStringLiteral("badge.png"), QStringLiteral("grace.jpg")}));
    // The pictures of a layout with data follow its images.
    QCOMPARE(layoutPictures({photo(1, 1)}, data).size(), size_t(3));
}

void TestFields::rowsWithBacks()
{
    PieceData data = rowsOf("Name\nAda\nAlan\n");
    LayoutPreset preset = cards(QStringLiteral("{Name}"));
    preset.grid.backs.images = BackImages::Last;
    // The front of each card and the back of all of them.
    Layout layout = presetLayout(preset, {photo(850, 550), photo(850, 550)}, QString(), data);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(layout.sheets[0].placements.size(), size_t(2));
    QCOMPARE(layout.sheets[0].placements[0].image, 0);
    QCOMPARE(layout.sheets[1].placements.size(), size_t(2));
    QCOMPARE(layout.sheets[1].placements[0].image, 1);
    QVERIFY(layout.sheets[1].texts.empty());
    QCOMPARE(texts(layout), (QStringList{QStringLiteral("Ada"), QStringLiteral("Alan")}));
    // Backs in pairs need images in pairs, which rows are not.
    preset.grid.backs.images = BackImages::Pairs;
    layout = presetLayout(preset, {photo(850, 550), photo(850, 550)}, QString(), data);
    QVERIFY(!layout.isValid());
    QVERIFY(layout.error.contains(QStringLiteral("pairs")));
}

void TestFields::photoSheetsFromRows()
{
    // A certificate for each row, on its own sheet, numbered from 10.
    PieceData data = rowsOf("Name\nAda\nAlan\nGrace\n");
    LayoutPreset preset;
    preset.mode = LayoutMode::Photo;
    preset.photo.sizing = PhotoSizing::FillPage;
    preset.margins = {};
    preset.fields.fields.push_back(field(QStringLiteral("{n}. {Name}")));
    preset.fields.numbering.start = 10;
    const Layout layout = presetLayout(preset, {photo(2970, 2100)}, QString(), data);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 3);
    QCOMPARE(texts(layout), (QStringList{QStringLiteral("10. Ada"), QStringLiteral("11. Alan"),
                                         QStringLiteral("12. Grace")}));
    // The field lies on the sheet's top-left corner, which is the photo's.
    const PictureText &first = layout.sheets.front().texts.front();
    QVERIFY(std::abs(first.centre.x() - 60.0) < kTolerance);
    QVERIFY(std::abs(first.centre.y() - 35.0) < kTolerance);
}

void TestFields::photosNumberedInParts()
{
    LayoutPreset preset;
    preset.mode = LayoutMode::Photo;
    preset.fields.fields.push_back(field(QStringLiteral("{n}")));
    PieceData part;
    part.firstPiece = 4;
    const Layout layout = presetLayout(preset, {photo(3000, 2000)}, QString(), part);
    QCOMPARE(texts(layout), QStringList{QStringLiteral("5")});
}

void TestFields::layoutReportsEmptyData()
{
    const PieceData empty = rowsOf("Name\n");
    const Layout layout = presetLayout(cards(QStringLiteral("{Name}")), {photo(850, 550)},
                                       QString(), empty);
    QVERIFY(!layout.isValid());
    QCOMPARE(layout.error, QStringLiteral("names.csv has no rows."));
}

void TestFields::fieldsOnlyForPhotosAndGrids()
{
    QVERIFY(printsFields(LayoutMode::Photo));
    QVERIFY(printsFields(LayoutMode::Grid));
    QVERIFY(!printsFields(LayoutMode::Poster));
    QVERIFY(!printsFields(LayoutMode::Contact));
    FieldSettings settings;
    settings.fields.push_back(field(QStringLiteral("{n}")));
    QVERIFY(modeFields(LayoutMode::Contact, settings).fields.empty());
    QCOMPARE(modeFields(LayoutMode::Grid, settings), settings);

    LayoutPreset poster;
    poster.poster.sizing = PosterSizing::Sheets;
    poster.fields = settings;
    QVERIFY(texts(presetLayout(poster, {photo(3000, 2000)})).isEmpty());
    LayoutPreset contact;
    contact.mode = LayoutMode::Contact;
    contact.fields = settings;
    QVERIFY(texts(presetLayout(contact, {photo(3000, 2000)}, QStringLiteral("Folder")))
                .filter(QStringLiteral("1"))
                .isEmpty());
}

QTEST_GUILESS_MAIN(TestFields)
#include "tst_fields.moc"
