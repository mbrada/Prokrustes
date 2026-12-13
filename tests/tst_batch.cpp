// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "batch/batch.h"
#include "batch/data.h"
#include "batch/presetstore.h"
#include "core/labels.h"
#include "render/drawing.h"
#include "render/imageio.h"
#include "render/pdf_boxes.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QPdfWriter>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using namespace pk;

namespace {

// A photo of `width` × `height` px in `dir`.
QString writePhoto(const QTemporaryDir &dir, const QString &name, int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(QColor(80, 140, 200));
    const QString path = dir.filePath(name);
    return image.save(path) ? path : QString();
}

// A photo of random pixels, which compress so badly that a PDF's size follows their number.
QString writeNoise(const QTemporaryDir &dir, const QString &name, int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    QRandomGenerator random(7);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x)
            image.setPixel(x, y, random.generate() | 0xff000000u);
    }
    const QString path = dir.filePath(name);
    return image.save(path) ? path : QString();
}

// A CMYK photo without a profile of `width` × `height` px in `dir`, its left half all four
// inks in full, 400 %, its right half pale.
QString writeRichBlack(const QTemporaryDir &dir, const QString &name, int width, int height)
{
    QImage image(width, height, QImage::Format_CMYK8888);
    for (int y = 0; y < height; ++y) {
        uchar *pixel = image.scanLine(y);
        for (int x = 0; x < width; ++x, pixel += 4) {
            const auto ink = static_cast<uchar>(x < width / 2 ? 255 : 30);
            pixel[0] = pixel[1] = pixel[2] = pixel[3] = ink;
        }
    }
    const QString path = dir.filePath(name);
    return image.save(path, "jpeg") ? path : QString();
}

// A file whose header promises a picture its data cannot deliver.
QString writeTruncatedPhoto(const QTemporaryDir &dir, const QString &name)
{
    const QString path = writePhoto(dir, name, 600, 400);
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite))
        return QString();
    file.resize(80);
    return path;
}

core::LayoutPreset preset(const char *name)
{
    for (const core::LayoutPreset &preset : batch::builtInPresets()) {
        if (batch::presetKey(preset.name) == QLatin1StringView(name))
            return preset;
    }
    qFatal("no built-in preset %s", name);
    return {}; // MSVC does not know that qFatal() never returns
}

QStringList fileNames(const QStringList &paths)
{
    QStringList names;
    for (const QString &path : paths)
        names << QFileInfo(path).fileName();
    return names;
}

} // namespace

class TestBatch : public QObject
{
    Q_OBJECT

private slots:
    void readsLayoutImages();
    void namesOutputs_data();
    void namesOutputs();
    void namesDocuments();
    void documentsPerOutput();
    void writesOnePdfPerImage();
    void combinesEverySheet();
    void gridOfEveryImage();
    void gridWithBacks();
    void bookletOfEveryImage();
    void readsDataFiles();
    void piecesFromData();
    void photosFromData();
    void addressLabelsFromData();
    void printsOnAPagedDevice();
    void followsThePrintResolution();
    void namesSoftImages();
    void notesWhatTheWindowSays();
    void drawingsNeverPrintSoft();
    void writesCmykPdfs();
    void namesPicturesWithTooMuchInk();
    void stopsWhenCancelled();
    void refusesWhatCannotWork();
};

void TestBatch::readsLayoutImages()
{
    QTemporaryDir dir;
    const QString photo = writePhoto(dir, QStringLiteral("photo.png"), 300, 200);
    core::LayoutPreset grid = preset("business-cards-85x55-mm");
    core::ImageAdjust adjust;
    adjust.quarterTurns = 1;
    QString error;
    const core::GridImage image = batch::layoutImage(grid, {photo, adjust}, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(image.size, QSizeF(300, 200));
    QCOMPARE(image.adjust, adjust);
    QCOMPARE(image.name, QStringLiteral("photo.png"));
    QVERIFY(!image.vector);
    QVERIFY(!image.taken.isValid());

    QVERIFY(!image.keepsVectors);
    const QString svg = QFINDTESTDATA("data/vector/drawing.svg");
    const core::GridImage drawing = batch::layoutImage(grid, {svg, {}});
    QVERIFY(drawing.vector);
    QVERIFY(drawing.size.isValid());
    // Whether the output keeps it as vectors (render::keepsVectors()): an RGB PDF and a
    // printer do, a CMYK PDF and changed tones render it.
    QVERIFY(drawing.keepsVectors);
    QVERIFY(batch::layoutImage(grid, {svg, {}}, nullptr, batch::BatchOutput::Printer).keepsVectors);
    core::LayoutPreset press = grid;
    press.colour.cmyk = true;
    const core::GridImage rendered = batch::layoutImage(press, {svg, {}});
    QVERIFY(rendered.vector);
    QVERIFY(!rendered.keepsVectors);
    core::ImageAdjust toned;
    toned.tones.gamma = 1.5;
    QVERIFY(!batch::layoutImage(grid, {svg, toned}).keepsVectors);
    if (render::canReadPdf()) {
        // Printers get PDF pages rendered.
        const QString card = render::pageSource(QFINDTESTDATA("data/vector/cards.pdf"), 1);
        QCOMPARE(batch::layoutImage(grid, {card, {}}).keepsVectors, render::canWritePageBoxes());
        QVERIFY(!batch::layoutImage(grid, {card, {}}, nullptr, batch::BatchOutput::Printer)
                     .keepsVectors);
    }

    const core::GridImage missing =
        batch::layoutImage(grid, {dir.filePath(QStringLiteral("gone.png")), {}}, &error);
    QVERIFY(!missing.size.isValid());
    QVERIFY(!error.isEmpty());
    QCOMPARE(batch::folderName(photo), QDir(dir.path()).dirName());
}

void TestBatch::namesOutputs_data()
{
    QTest::addColumn<QString>("pattern");
    QTest::addColumn<int>("number");
    QTest::addColumn<int>("count");
    QTest::addColumn<QString>("expected");

    QTest::newRow("default") << QString() << 1 << 1 << QStringLiteral("IMG_0042-poster.pdf");
    QTest::newRow("numbered") << QStringLiteral("{n} {name}") << 3 << 120
                              << QStringLiteral("003 IMG_0042.pdf");
    QTest::newRow("preset and folder") << QStringLiteral("{preset}/{folder}.PDF") << 1 << 1
                                       << QStringLiteral("a4-poster-3x3_Holiday.PDF");
    QTest::newRow("unknown") << QStringLiteral("{name}-{size}") << 1 << 1
                             << QStringLiteral("IMG_0042-{size}.pdf");
    QTest::newRow("refused") << QStringLiteral("a:b*c?\"d\"<e>|f") << 1 << 1
                             << QStringLiteral("a_b_c__d__e__f.pdf");
    QTest::newRow("nothing") << QStringLiteral(".pdf") << 1 << 1 << QStringLiteral("poster.pdf");
}

void TestBatch::namesOutputs()
{
    QFETCH(QString, pattern);
    QFETCH(int, number);
    QFETCH(int, count);
    QFETCH(QString, expected);
    QCOMPARE(batch::outputName(pattern, QStringLiteral("IMG_0042"), QStringLiteral("Holiday"),
                               preset("a4-poster-3x3"), number, count),
             expected);
}

void TestBatch::namesDocuments()
{
    const QString a = QStringLiteral("/photos/Holiday/a.jpg");
    const QString b = QStringLiteral("/photos/Holiday/b.jpg");
    core::LayoutPreset poster;
    core::LayoutPreset grid;
    grid.mode = core::LayoutMode::Grid;
    // A poster after its picture; a grid of several after their folder, of one after it.
    QCOMPARE(batch::documentName({a}, poster), QStringLiteral("a-poster.pdf"));
    QCOMPARE(batch::documentName({a, b}, grid), QStringLiteral("Holiday-grid.pdf"));
    QCOMPARE(batch::documentName({a}, grid), QStringLiteral("a-grid.pdf"));
    // A page of a PDF with its number; a grid of the pages of one PDF after it.
    QCOMPARE(batch::documentName({QStringLiteral("/cards.pdf#page=2")}, poster),
             QStringLiteral("cards-2-poster.pdf"));
    QCOMPARE(batch::documentName({QStringLiteral("/print/cards.pdf#page=1"),
                                  QStringLiteral("/print/cards.pdf#page=2")},
                                 grid),
             QStringLiteral("cards-grid.pdf"));
    QCOMPARE(batch::documentName({QStringLiteral("/print/cards.pdf#page=1"), b}, grid),
             QStringLiteral("print-grid.pdf"));
    QCOMPARE(batch::documentBaseName({a, b}, core::LayoutMode::Contact), QStringLiteral("Holiday"));
    QCOMPARE(batch::documentBaseName({}, core::LayoutMode::Contact), QString());
}

void TestBatch::documentsPerOutput()
{
    batch::BatchSpec spec;
    spec.preset.mode = core::LayoutMode::Photo;
    spec.target = QStringLiteral("/out");
    for (const char *path : {"/a/x.jpg", "/b/x.png", "/a/X.tif", "/a/y.jpg"})
        spec.images.push_back({QString::fromLatin1(path), {}});

    std::vector<batch::BatchDocument> documents = batch::batchDocuments(spec);
    QCOMPARE(documents.size(), size_t(4));
    QStringList outputs;
    for (const batch::BatchDocument &document : documents) {
        QCOMPARE(document.images.size(), size_t(1));
        outputs << document.output;
    }
    QCOMPARE(outputs, QStringList({QStringLiteral("/out/x-photo.pdf"),
                                   QStringLiteral("/out/x-photo (2).pdf"),
                                   QStringLiteral("/out/X-photo (3).pdf"),
                                   QStringLiteral("/out/y-photo.pdf")}));

    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = QStringLiteral("/out/all.pdf");
    documents = batch::batchDocuments(spec);
    QCOMPARE(documents.size(), size_t(1));
    QCOMPARE(documents[0].images, std::vector<int>({0, 1, 2, 3}));
    QCOMPARE(documents[0].output, spec.target);

    spec.output = batch::BatchOutput::Printer;
    QVERIFY(batch::batchDocuments(spec)[0].output.isEmpty());

    // A grid is one document, named after the folder.
    spec.output = batch::BatchOutput::PdfFiles;
    spec.target = QStringLiteral("/out");
    spec.preset.mode = core::LayoutMode::Grid;
    documents = batch::batchDocuments(spec);
    QCOMPARE(documents.size(), size_t(1));
    QCOMPARE(documents[0].output, QStringLiteral("/out/a-grid.pdf"));

    spec.images.clear();
    QVERIFY(batch::batchDocuments(spec).empty());
}

void TestBatch::writesOnePdfPerImage()
{
    QTemporaryDir dir;
    batch::BatchSpec spec;
    spec.preset = preset("a4-poster-3x3");
    spec.images = {{writePhoto(dir, QStringLiteral("wide.png"), 600, 400), {}},
                   {dir.filePath(QStringLiteral("missing.jpg")), {}},
                   {writePhoto(dir, QStringLiteral("tall.png"), 400, 600), {}}};
    spec.images[2].adjust.quarterTurns = 1;
    spec.target = dir.filePath(QStringLiteral("out"));
    spec.nameTemplate = QStringLiteral("{n}-{name}");

    QList<std::pair<int, QString>> steps;
    batch::BatchCallbacks callbacks;
    callbacks.progress = [&](int done, int total, const QString &current) {
        QCOMPARE(total, 3);
        steps.append({done, QFileInfo(current).fileName()});
    };
    const batch::BatchReport report = batch::runBatch(spec, nullptr, callbacks);
    QCOMPARE(fileNames(report.outputs), QStringList({QStringLiteral("1-wide.pdf"),
                                                     QStringLiteral("3-tall.pdf")}));
    for (const QString &output : report.outputs)
        QVERIFY(QFileInfo(output).size() > 1000);
    QCOMPARE(report.images, 2);
    QCOMPARE(report.sheets, 18);
    QCOMPARE(report.problems.size(), size_t(1));
    QCOMPARE(report.problems[0].path, spec.images[1].path);
    QVERIFY(!report.succeeded());
    QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("out/2-missing.pdf"))));

    QCOMPARE(steps.front(), std::make_pair(0, QStringLiteral("wide.png")));
    QVERIFY(steps.contains(std::make_pair(1, QStringLiteral("missing.jpg"))));
    QVERIFY(steps.contains(std::make_pair(2, QStringLiteral("tall.png"))));
    QCOMPARE(steps.back(), std::make_pair(3, QString()));
}

void TestBatch::combinesEverySheet()
{
    QTemporaryDir dir;
    batch::BatchSpec spec;
    spec.preset = preset("10x15-cm-borderless");
    for (int i = 0; i < 3; ++i)
        spec.images.push_back({writePhoto(dir, QStringLiteral("p%1.png").arg(i), 450, 300), {}});
    spec.images.push_back({writeTruncatedPhoto(dir, QStringLiteral("broken.png")), {}});
    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = dir.filePath(QStringLiteral("all.pdf"));

    QList<int> done;
    batch::BatchCallbacks callbacks;
    callbacks.progress = [&](int finished, int, const QString &) { done.append(finished); };
    const batch::BatchReport report = batch::runBatch(spec, nullptr, callbacks);
    QCOMPARE(report.outputs, QStringList(spec.target));
    QVERIFY(QFileInfo(spec.target).size() > 1000);
    QCOMPARE(report.sheets, 4);
    // The broken file promised a size, so it has a sheet, left blank.
    QCOMPARE(report.images, 3);
    QCOMPARE(report.problems.size(), size_t(1));
    QCOMPARE(report.problems[0].path, spec.images[3].path);
    QCOMPARE(report.problems[0].message, QStringLiteral("The image cannot be read."));
    QCOMPARE(done, QList<int>({0, 1, 2, 3, 4}));
}

void TestBatch::gridOfEveryImage()
{
    QTemporaryDir dir;
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("Holiday")));
    batch::BatchSpec spec;
    spec.preset.mode = core::LayoutMode::Contact;
    for (int i = 0; i < 5; ++i) {
        spec.images.push_back(
            {writePhoto(dir, QStringLiteral("Holiday/p%1.png").arg(i), 300, 200), {}});
    }
    spec.images.insert(spec.images.begin() + 2, {dir.filePath(QStringLiteral("Holiday/x.jpg")), {}});
    spec.target = dir.path();

    const batch::BatchReport report = batch::runBatch(spec);
    QCOMPARE(fileNames(report.outputs), QStringList(QStringLiteral("Holiday-contact.pdf")));
    QCOMPARE(report.images, 5);
    QCOMPARE(report.sheets, 1);
    QCOMPARE(report.problems.size(), size_t(1));
    QCOMPARE(QFileInfo(report.problems[0].path).fileName(), QStringLiteral("x.jpg"));
}

void TestBatch::gridWithBacks()
{
    // Business cards of two people with one back: a sheet of each and its back.
    QTemporaryDir dir;
    batch::BatchSpec spec;
    spec.preset.mode = core::LayoutMode::Grid;
    spec.preset.grid.cells.cells = core::GridCells::Size;
    spec.preset.grid.cells.cellSize = QSizeF(core::mmToPt(85.0), core::mmToPt(55.0));
    spec.preset.grid.copies = core::kFillSheet;
    spec.preset.grid.backs.images = core::BackImages::Last;
    for (const char *name : {"anna.png", "petr.png", "logo.png"})
        spec.images.push_back({writePhoto(dir, QString::fromLatin1(name), 850, 550), {}});
    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = dir.filePath(QStringLiteral("cards.pdf"));

    const batch::BatchReport report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QCOMPARE(report.images, 3);
    QCOMPARE(report.sheets, 4);
    QFile pdf(spec.target);
    QVERIFY(pdf.open(QIODevice::ReadOnly));
    if (render::canWritePageBoxes())
        QVERIFY(pdf.readAll().contains("/Duplex /DuplexFlipLongEdge"));
}

void TestBatch::bookletOfEveryImage()
{
    // Five A5 pages and a photo lying across in one booklet: three blanks before the last.
    QTemporaryDir dir;
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("Zine")));
    batch::BatchSpec spec;
    spec.preset = preset("a5-booklet-on-a4");
    for (int i = 0; i < 4; ++i) {
        spec.images.push_back(
            {writePhoto(dir, QStringLiteral("Zine/p%1.png").arg(i), 297, 420), {}});
    }
    spec.images.push_back({writePhoto(dir, QStringLiteral("Zine/across.png"), 420, 297), {}});
    spec.target = dir.path();
    // The printer turns the paper over on the short edge of the landscape sheets.
    QCOMPARE(batch::batchDuplex(spec), std::optional(core::DuplexFlip::ShortEdge));
    QCOMPARE(batch::batchDocuments(spec).size(), size_t(1));

    const batch::BatchReport report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QCOMPARE(fileNames(report.outputs), QStringList(QStringLiteral("Zine-booklet.pdf")));
    QCOMPARE(report.images, 5);
    QCOMPARE(report.sheets, 4); // two sheets, each followed by its back
    QCOMPARE(report.notes.size(), size_t(1));
    QCOMPARE(QFileInfo(report.notes[0].path).fileName(), QStringLiteral("across.png"));
    QVERIFY(report.notes[0].message.contains(QStringLiteral("shape")));
    {
        QFile pdf(report.outputs.value(0));
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        if (render::canWritePageBoxes())
            QVERIFY(pdf.readAll().contains("/Duplex /DuplexFlipShortEdge"));
    } // closed, so that Windows lets the next batch replace the file

    // A6 pages on A4 folded twice: one sheet and its back, and how to fold it.
    spec.preset = preset("a6-booklet-quarto-on-a4");
    QCOMPARE(batch::batchDuplex(spec), std::optional(core::DuplexFlip::LongEdge));
    const batch::BatchReport quarto = batch::runBatch(spec);
    QVERIFY2(quarto.succeeded(),
             qPrintable(quarto.problems.empty() ? QString() : quarto.problems[0].message));
    QCOMPARE(quarto.sheets, 2);
    QCOMPARE(quarto.notes.size(), size_t(2));
    QCOMPARE(quarto.notes[1].path, quarto.outputs.value(0));
    QVERIFY2(quarto.notes[1].message.startsWith(QStringLiteral("Fold each sheet across")),
             qPrintable(quarto.notes[1].message));

    // Other modes print on both sides only with backs.
    spec.preset = preset("a4-poster-3x3");
    QVERIFY(!batch::batchDuplex(spec));
    spec.preset.mode = core::LayoutMode::Grid;
    spec.preset.grid.backs.images = core::BackImages::Pairs;
    spec.preset.grid.backs.flip = core::DuplexFlip::ShortEdge;
    QCOMPARE(batch::batchDuplex(spec), std::optional(core::DuplexFlip::ShortEdge));
}

namespace {

// Writes `text` into the file `name` in `dir`; its path, or empty when it cannot.
QString writeText(const QTemporaryDir &dir, const QString &name, const QByteArray &text)
{
    QFile file(dir.filePath(name));
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size())
        return QString();
    return file.fileName();
}

core::LayoutPreset badges()
{
    core::LayoutPreset preset;
    preset.mode = core::LayoutMode::Grid;
    preset.grid.cells.cells = core::GridCells::Size;
    preset.grid.cells.cellSize = QSizeF(core::mmToPt(85.0), core::mmToPt(55.0));
    preset.margins = QMarginsF(core::mmToPt(5), core::mmToPt(5), core::mmToPt(5), core::mmToPt(5));
    core::TextField name;
    name.text = QStringLiteral("{Name}");
    preset.fields.fields.push_back(name);
    preset.fields.pictureColumn = QStringLiteral("Photo");
    return preset;
}

} // namespace

void TestBatch::readsDataFiles()
{
    // Pictures relative to the data file, each read once; an empty value or a file that
    // cannot be read leaves the row with the image of the list.
    QTemporaryDir dir;
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("photos")));
    QVERIFY(!writePhoto(dir, QStringLiteral("photos/ada.png"), 300, 400).isEmpty());
    const QString csv = writeText(dir, QStringLiteral("names.csv"),
                                  "Name;Photo\nAda;photos/ada.png\nAlan;\nGrace;gone.jpg\n"
                                  "Ada again;photos/ada.png\n");
    QString error;
    const std::optional<batch::JobData> data = batch::readJobData(csv, badges(), &error);
    QVERIFY2(data, qPrintable(error));
    QCOMPARE(data->pieces.name, QStringLiteral("names.csv"));
    QCOMPARE(data->pieces.rowCount(), 4);
    QCOMPARE(data->pieces.pictures.size(), size_t(1));
    QCOMPARE(data->pieces.pictures.front().size, QSizeF(300, 400));
    QCOMPARE(data->pieces.pictures.front().name, QStringLiteral("ada.png"));
    QCOMPARE(data->picturePaths, QStringList{dir.filePath(QStringLiteral("photos/ada.png"))});
    QCOMPARE(data->pieces.rowPictures, (std::vector<int>{0, -1, -1, 0}));
    QCOMPARE(data->missingPictures.size(), size_t(1));
    QCOMPARE(data->missingPictures.front().path, dir.filePath(QStringLiteral("gone.jpg")));
    QVERIFY(data->missingPictures.front().message.contains(QStringLiteral("Row 3")));
    QVERIFY(data->missingColumns.isEmpty());

    // Columns the fields name that the file lacks; no pictures without a picture column.
    core::LayoutPreset other = badges();
    other.fields.fields.front().text = QStringLiteral("{Title} {Name}");
    other.fields.pictureColumn.clear();
    const std::optional<batch::JobData> plain = batch::readJobData(csv, other);
    QVERIFY(plain);
    QCOMPARE(plain->missingColumns, QStringList{QStringLiteral("Title")});
    QVERIFY(plain->pieces.pictures.empty());
    QCOMPARE(plain->pieces.rowPictures, (std::vector<int>{-1, -1, -1, -1}));

    QVERIFY(!batch::readJobData(dir.filePath(QStringLiteral("none.csv")), other, &error));
    QVERIFY(!error.isEmpty());
    const QString latin2 = writeText(dir, QStringLiteral("old.csv"), "Jm\xe9no\n");
    QVERIFY(!batch::readJobData(latin2, other, &error));
    QVERIFY(error.contains(QStringLiteral("UTF-8")));
}

void TestBatch::piecesFromData()
{
    // Badges for 13 guests ten to a sheet: one document after the data file, its rows the
    // pieces; a missing photo and a missing column are problems, the PDF is written all
    // the same.
    QTemporaryDir dir;
    QByteArray csv("Name,Photo\n");
    for (int i = 1; i <= 13; ++i)
        csv += "Guest " + QByteArray::number(i) + "," + (i == 2 ? "gone.png" : "") + "\n";
    batch::BatchSpec spec;
    spec.preset = badges();
    spec.preset.fields.fields.push_back(core::TextField{});
    spec.preset.fields.fields.back().text = QStringLiteral("{Company}");
    spec.preset.fields.fields.back().family = QStringLiteral("Prokrustes Imaginary Sans");
    spec.images.push_back({writePhoto(dir, QStringLiteral("badge.png"), 850, 550), {}});
    spec.dataPath = writeText(dir, QStringLiteral("guests.csv"), csv);
    spec.target = dir.filePath(QStringLiteral("out"));
    QCOMPARE(batch::batchDocuments(spec).size(), size_t(1));

    const batch::BatchReport report = batch::runBatch(spec);
    QCOMPARE(fileNames(report.outputs), QStringList{QStringLiteral("guests-grid.pdf")});
    QCOMPARE(report.pieces, 13);
    QCOMPARE(report.images, 1);
    QCOMPARE(report.sheets, 2);
    QCOMPARE(report.problems.size(), size_t(2));
    QVERIFY(report.problems[0].message.contains(QStringLiteral("“Company”")));
    QCOMPARE(QFileInfo(report.problems[1].path).fileName(), QStringLiteral("gone.png"));
    QCOMPARE(report.notes.size(), size_t(1));
    QVERIFY(report.notes.front().message.contains(QStringLiteral("Prokrustes Imaginary Sans")));

    // A data file that cannot be read stops the batch.
    spec.dataPath = dir.filePath(QStringLiteral("none.csv"));
    const batch::BatchReport failed = batch::runBatch(spec);
    QVERIFY(failed.outputs.isEmpty());
    QCOMPARE(failed.problems.size(), size_t(1));
    QCOMPARE(failed.problems.front().path, spec.dataPath);
}

void TestBatch::addressLabelsFromData()
{
    // Addresses on a sheet of 21 labels: each row of the data on a label of its own, where
    // the sheet has its labels; 25 rows fill a sheet and four labels of the next.
    QTemporaryDir dir;
    QByteArray csv("Name;Street;City\n");
    for (int i = 1; i <= 25; ++i) {
        csv += "Recipient " + QByteArray::number(i) + ";" + QByteArray::number(i)
               + " Main Street;12345 Town\n";
    }
    const core::LabelSheet &sheet = *core::findLabelSheet(u"L7160");
    batch::BatchSpec spec;
    core::applyLabelSheet(spec.preset, sheet);
    const char *const columns[] = {"Name", "Street", "City"};
    for (int line = 0; line < 3; ++line) {
        core::TextField field;
        field.text = QStringLiteral("{%1}").arg(QLatin1StringView(columns[line]));
        field.box = QRectF(core::mmToPt(5.0), core::mmToPt(8.0 + 8.0 * line), core::mmToPt(54.0),
                           core::mmToPt(7.0));
        field.size = 11.0;
        spec.preset.fields.fields.push_back(field);
    }
    // Blank labels: a white picture under the text.
    QImage white(64, 38, QImage::Format_RGB32);
    white.fill(Qt::white);
    const QString blank = dir.filePath(QStringLiteral("blank.png"));
    QVERIFY(white.save(blank));
    spec.images.push_back({blank, {}});
    spec.dataPath = writeText(dir, QStringLiteral("addresses.csv"), csv);
    spec.target = dir.filePath(QStringLiteral("out"));

    const batch::BatchReport report = batch::runBatch(spec);
    QCOMPARE(fileNames(report.outputs), QStringList{QStringLiteral("addresses-grid.pdf")});
    QCOMPARE(report.pieces, 25);
    QCOMPARE(report.sheets, 2);
    QVERIFY(report.problems.empty());
    QVERIFY(QFileInfo(report.outputs.front()).size() > 0);

    // What the batch printed: label n of each sheet at the n-th place, with its address.
    QString error;
    const std::optional<batch::JobData> data =
        batch::readJobData(spec.dataPath, spec.preset, &error);
    QVERIFY2(data, qPrintable(error));
    const core::Layout layout = core::presetLayout(
        spec.preset, {core::GridImage{QSizeF(64, 38), {}, {}, {}, {}}}, {}, data->pieces);
    QVERIFY2(layout.isValid(), qPrintable(layout.error));
    QCOMPARE(layout.sheetCount(), 2);
    QCOMPARE(layout.sheets[0].placements.size(), size_t(21));
    QCOMPARE(layout.sheets[1].placements.size(), size_t(4));
    const double tolerance = core::mmToPt(0.01);
    for (size_t page = 0; page < 2; ++page) {
        const core::Sheet &printed = layout.sheets[page];
        QVERIFY(printed.cropMarks.empty() && printed.cutLines.empty());
        for (size_t i = 0; i < printed.placements.size(); ++i) {
            const QRectF &trim = printed.placements[i].trim;
            const int column = static_cast<int>(i) % sheet.columns;
            const int row = static_cast<int>(i) / sheet.columns;
            QVERIFY(qAbs(trim.left() - core::mmToPt(7.21 + 66.04 * column)) < tolerance);
            QVERIFY(qAbs(trim.top() - core::mmToPt(15.15 + 38.1 * row)) < tolerance);
            QVERIFY(qAbs(trim.width() - core::mmToPt(63.5)) < tolerance);
            QVERIFY(qAbs(trim.height() - core::mmToPt(38.1)) < tolerance);
            // The row's address on its label, line by line from the label's top-left corner.
            const int number = static_cast<int>(page * 21 + i) + 1;
            const QStringList lines{QStringLiteral("Recipient %1").arg(number),
                                    QStringLiteral("%1 Main Street").arg(number),
                                    QStringLiteral("12345 Town")};
            for (int line = 0; line < 3; ++line) {
                const auto text = std::find_if(
                    printed.texts.begin(), printed.texts.end(), [&](const core::PictureText &t) {
                        return t.text == lines[line] && trim.contains(t.centre);
                    });
                QVERIFY2(text != printed.texts.end(), qPrintable(lines[line]));
                QVERIFY(qAbs(text->centre.x() - (trim.left() + core::mmToPt(32.0))) < tolerance);
                QVERIFY(qAbs(text->centre.y() - (trim.top() + core::mmToPt(11.5 + 8.0 * line)))
                        < tolerance);
                QCOMPARE(text->clip, trim);
            }
        }
    }
}

void TestBatch::photosFromData()
{
    // A certificate for each row, one PDF of them all; without data, photos are numbered
    // one sheet after another.
    QTemporaryDir dir;
    batch::BatchSpec spec;
    spec.preset.mode = core::LayoutMode::Photo;
    core::TextField number;
    number.text = QStringLiteral("{n}");
    spec.preset.fields.fields.push_back(number);
    spec.images.push_back({writePhoto(dir, QStringLiteral("frame.png"), 2970, 2100), {}});
    spec.images.push_back({writePhoto(dir, QStringLiteral("other.png"), 2970, 2100), {}});
    spec.dataPath = writeText(dir, QStringLiteral("winners.csv"), "Name\nAda\nAlan\nGrace\n");
    spec.target = dir.path();
    QCOMPARE(batch::batchDocuments(spec).size(), size_t(1));
    batch::BatchReport report = batch::runBatch(spec);
    QVERIFY2(report.succeeded(), qPrintable(report.problems.empty()
                                                ? QString()
                                                : report.problems.front().message));
    QCOMPARE(fileNames(report.outputs), QStringList{QStringLiteral("winners-photo.pdf")});
    QCOMPARE(report.sheets, 3);
    QCOMPARE(report.pieces, 3);
    QCOMPARE(batch::documentName({spec.images[0].path}, spec.preset, spec.dataPath),
             QStringLiteral("winners-photo.pdf"));
    // A poster has no fields: the data file does not count.
    QCOMPARE(batch::documentBaseName({spec.images[0].path}, core::LayoutMode::Poster,
                                     spec.dataPath),
             QStringLiteral("frame"));

    spec.dataPath.clear();
    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = dir.filePath(QStringLiteral("both.pdf"));
    report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QCOMPARE(report.sheets, 2);
    QCOMPARE(report.pieces, 0);
}

void TestBatch::printsOnAPagedDevice()
{
    QTemporaryDir dir;
    batch::BatchSpec spec;
    spec.preset = preset("a4-poster-3x3");
    spec.output = batch::BatchOutput::Printer;
    spec.images = {{writePhoto(dir, QStringLiteral("a.png"), 600, 400), {}},
                   {writePhoto(dir, QStringLiteral("b.png"), 600, 400), {}}};
    const QString path = dir.filePath(QStringLiteral("printed.pdf"));
    batch::BatchReport report;
    {
        QPdfWriter printer(path);
        report = batch::runBatch(spec, &printer);
    }
    QVERIFY(report.succeeded());
    QVERIFY(report.outputs.isEmpty());
    QCOMPARE(report.sheets, 18);
    QVERIFY(QFileInfo(path).size() > 1000);

    // Clear of what the printer cannot print on, as the window prints: 30 mm all round
    // leave a 3 × 3 poster of these photos smaller, on as many sheets.
    spec.printerMargins = QMarginsF(core::mmToPt(30.0), core::mmToPt(30.0), core::mmToPt(30.0),
                                    core::mmToPt(30.0));
    {
        QPdfWriter printer(path);
        report = batch::runBatch(spec, &printer);
    }
    QVERIFY(report.succeeded());
    QCOMPARE(report.sheets, 18);
}

void TestBatch::followsThePrintResolution()
{
    QTemporaryDir dir;
    const QString photo = writeNoise(dir, QStringLiteral("noise.png"), 1200, 800);
    QVERIFY(!photo.isEmpty());
    const auto pdfSize = [&](int dpi) {
        batch::BatchSpec spec;
        spec.preset = preset("10x15-cm-borderless");
        spec.preset.printDpi = dpi;
        spec.images = {{photo, {}}};
        spec.output = batch::BatchOutput::CombinedPdf;
        spec.target = dir.filePath(QStringLiteral("%1.pdf").arg(dpi));
        return batch::runBatch(spec).succeeded() ? QFileInfo(spec.target).size() : 0;
    };
    // 15 cm across: 300 dpi would need 1772 px, so the PDF holds all 1200; 50 dpi needs 296.
    const qint64 whole = pdfSize(300);
    const qint64 reduced = pdfSize(50);
    QVERIFY(reduced > 0);
    QVERIFY2(reduced * 4 < whole,
             qPrintable(QStringLiteral("%1 and %2 bytes").arg(reduced).arg(whole)));
}

void TestBatch::namesSoftImages()
{
    QTemporaryDir dir;
    const QString sharp = writePhoto(dir, QStringLiteral("sharp.png"), 2400, 1600);
    const QString soft = writePhoto(dir, QStringLiteral("soft.png"), 600, 400);
    batch::BatchSpec spec;
    spec.preset = preset("10x15-cm-borderless");
    spec.images = {{sharp, {}}, {soft, {}}};
    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = dir.filePath(QStringLiteral("photos.pdf"));

    // 600 px across 15 cm and the bleed are about 100 dpi: printed, but named.
    batch::BatchReport report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QCOMPARE(report.sheets, 2);
    QCOMPARE(report.softImages.size(), size_t(1));
    QCOMPARE(report.softImages.front().path, soft);
    QVERIFY2(report.softImages.front().message.contains(QStringLiteral("below 150 dpi")),
             qPrintable(report.softImages.front().message));

    // A lower minimum, or a lower print resolution, accepts it.
    spec.preset.minimumDpi = 90;
    QVERIFY(batch::runBatch(spec).softImages.empty());
    spec.preset.minimumDpi = core::kDefaultMinimumDpi;
    spec.preset.printDpi = 90;
    QVERIFY(batch::runBatch(spec).softImages.empty());

    // The small pictures of a contact sheet are an overview: no warnings.
    spec.preset = preset("a4-contact-sheet");
    spec.images = {{writePhoto(dir, QStringLiteral("tiny.png"), 60, 40), {}}};
    report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QVERIFY(report.softImages.empty());
}

void TestBatch::notesWhatTheWindowSays()
{
    // Captions with the day taken on PNGs that do not say it, and a grid without margins
    // for its crop marks: worth knowing, not a problem.
    QTemporaryDir dir;
    batch::BatchSpec spec;
    spec.preset.mode = core::LayoutMode::Grid;
    spec.preset.grid.cells.rows = 1; // two columns, which the two photos fill
    spec.preset.text.caption.content = core::CaptionContent::DateTaken;
    for (const char *name : {"a.png", "b.png"})
        spec.images.push_back({writePhoto(dir, QString::fromLatin1(name), 300, 200), {}});
    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = dir.filePath(QStringLiteral("grid.pdf"));
    const batch::BatchReport report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QCOMPARE(report.notes.size(), size_t(3));
    QCOMPARE(QFileInfo(report.notes[0].path).fileName(), QStringLiteral("a.png"));
    QVERIFY(report.notes[0].message.contains(QStringLiteral("caption leaves the date out")));
    QCOMPARE(QFileInfo(report.notes[1].path).fileName(), QStringLiteral("b.png"));
    QCOMPARE(report.notes[2].path, spec.target);
    QVERIFY(report.notes[2].message.contains(QStringLiteral("no room for crop marks")));
}

void TestBatch::drawingsNeverPrintSoft()
{
    // 60 x 40 px as a photo would be soft anywhere; as a drawing it is sharp at any size.
    QTemporaryDir dir;
    const QString svg = QFINDTESTDATA("data/vector/drawing.svg");
    batch::BatchSpec spec;
    spec.preset = preset("10x15-cm-borderless");
    spec.images = {{svg, {}}};
    spec.target = dir.filePath(QStringLiteral("out"));
    batch::BatchReport report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QCOMPARE(report.sheets, 1);
    QVERIFY(report.softImages.empty());
    QCOMPARE(fileNames(report.outputs), QStringList{QStringLiteral("drawing-photo.pdf")});
    // Rendered for a press, it prints at the print resolution, no softer.
    spec.preset.colour.cmyk = true;
    report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QVERIFY(report.softImages.empty());
    spec.preset.colour.cmyk = false;

    // Each page of a PDF its own document, named with the page.
    if (!render::canReadPdf())
        QSKIP("built without Qt PDF");
    const QString pdf = QFINDTESTDATA("data/vector/cards.pdf");
    spec.images.clear();
    for (const QString &page : render::expandSources({pdf}))
        spec.images.push_back({page, {}});
    QCOMPARE(spec.images.size(), size_t(2));
    report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QVERIFY(report.softImages.empty());
    QCOMPARE(fileNames(report.outputs),
             (QStringList{QStringLiteral("cards-1-photo.pdf"),
                          QStringLiteral("cards-2-photo.pdf")}));

    // A contact sheet names the pages, without a size in pixels.
    spec.preset = preset("a4-contact-sheet");
    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = dir.filePath(QStringLiteral("pages.pdf"));
    report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QCOMPARE(report.images, 2);
}

void TestBatch::writesCmykPdfs()
{
    QTemporaryDir dir;
    batch::BatchSpec spec;
    spec.preset = preset("10x15-cm-borderless");
    spec.preset.colour.cmyk = true;
    spec.preset.colour.profile = QStringLiteral("fogra47");
    spec.images = {{writePhoto(dir, QStringLiteral("a.png"), 450, 300), {}},
                   {writeTruncatedPhoto(dir, QStringLiteral("broken.png")), {}}};
    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = dir.filePath(QStringLiteral("press.pdf"));
    const batch::BatchReport report = batch::runBatch(spec);
    QCOMPARE(report.outputs, QStringList{spec.target});
    QCOMPARE(report.sheets, 2);
    QFile file(spec.target);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray pdf = file.readAll();
    QVERIFY(pdf.startsWith("%PDF-1.6"));
    QVERIFY(pdf.contains("/GTS_PDFX"));
    // The blank for the broken photo is converted as well: both pictures are CMYK.
    QCOMPARE(pdf.count("/ColorSpace /DeviceCMYK"), 2);

    // A profile that is not there stops the batch before any work.
    spec.preset.colour.profile = dir.filePath(QStringLiteral("shop.icc"));
    spec.target = dir.filePath(QStringLiteral("none.pdf"));
    const batch::BatchReport missing = batch::runBatch(spec);
    QVERIFY(missing.outputs.isEmpty());
    QCOMPARE(missing.problems.size(), size_t(1));
    QVERIFY(missing.problems[0].message.startsWith(QStringLiteral("There is no profile")));
    QVERIFY(!QFile::exists(spec.target));
}

void TestBatch::namesPicturesWithTooMuchInk()
{
    QTemporaryDir dir;
    const QString rich = writeRichBlack(dir, QStringLiteral("rich.jpg"), 600, 400);
    const QString photo = writePhoto(dir, QStringLiteral("photo.png"), 600, 400);
    batch::BatchSpec spec;
    spec.preset = preset("10x15-cm-borderless");
    spec.images = {{rich, {}}, {photo, {}}};
    spec.output = batch::BatchOutput::CombinedPdf;
    spec.target = dir.filePath(QStringLiteral("press.pdf"));

    // RGB PDFs have no ink to check.
    batch::BatchReport report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QVERIFY(report.inkImages.empty());

    // In a CMYK PDF the CMYK photo goes in unchanged, over the profile's 330 %; the RGB one is
    // converted, within it. Printed all the same.
    spec.preset.colour.cmyk = true;
    report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QCOMPARE(report.sheets, 2);
    QCOMPARE(report.inkImages.size(), size_t(1));
    QCOMPARE(report.inkImages.front().path, rich);
    QCOMPARE(report.inkImages.front().message,
             QStringLiteral("Ink up to 400 %, over the limit of 330 %: it may smear or set off "
                            "in print."));
    // Uncoated paper takes less.
    spec.preset.colour.profile = QStringLiteral("fogra47");
    QVERIFY(batch::runBatch(spec).inkImages.front().message.contains(
        QStringLiteral("the limit of 300 %")));
    // A limit of one's own that allows it.
    spec.preset.colour.inkLimit = 400;
    QVERIFY(batch::runBatch(spec).inkImages.empty());

    // Reduced, a note says so instead.
    spec.preset.colour.inkLimit = 0;
    spec.preset.colour.reduceInk = true;
    report = batch::runBatch(spec);
    QVERIFY(report.succeeded());
    QVERIFY(report.inkImages.empty());
    const auto note = std::find_if(report.notes.cbegin(), report.notes.cend(),
                                   [&](const batch::BatchProblem &entry) {
                                       return entry.path == rich;
                                   });
    QVERIFY(note != report.notes.cend());
    QCOMPARE(note->message,
             QStringLiteral("Its ink, up to 400 %, is reduced to the limit of 300 %."));
    QVERIFY(QFile::exists(spec.target));

    // The ink maps the window and the command line share: only the CMYK photo has one.
    const std::vector<core::InkMap> maps =
        batch::inkMaps({rich, photo, dir.filePath(QStringLiteral("missing.jpg"))}, {},
                       render::defaultOutputProfile());
    QCOMPARE(maps.size(), size_t(3));
    QVERIFY(!maps[0].isEmpty());
    QVERIFY(maps[1].isEmpty());
    QVERIFY(maps[2].isEmpty());
    core::ImageTones lighter;
    lighter.brightness = 60;
    QVERIFY(batch::inkMaps({rich}, {lighter}, render::defaultOutputProfile())[0].at(0, 0)
            < maps[0].at(0, 0));
}

void TestBatch::stopsWhenCancelled()
{
    QTemporaryDir dir;
    batch::BatchSpec spec;
    spec.preset = preset("a4-poster-3x3");
    spec.images = {{writePhoto(dir, QStringLiteral("a.png"), 600, 400), {}},
                   {writePhoto(dir, QStringLiteral("b.png"), 600, 400), {}},
                   {writePhoto(dir, QStringLiteral("c.png"), 600, 400), {}}};
    spec.target = dir.filePath(QStringLiteral("out"));

    // Stop in the middle of the second poster.
    int asked = 0;
    batch::BatchCallbacks callbacks;
    callbacks.cancelled = [&] { return ++asked > 9 + 1 + 4; };
    QString last;
    callbacks.progress = [&](int, int, const QString &current) { last = current; };
    const batch::BatchReport report = batch::runBatch(spec, nullptr, callbacks);
    QVERIFY(report.cancelled);
    QVERIFY(!report.succeeded());
    QCOMPARE(fileNames(report.outputs), QStringList(QStringLiteral("a-poster.pdf")));
    QCOMPARE(report.images, 1);
    QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("out/b-poster.pdf"))));
    QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("out/c-poster.pdf"))));
    QCOMPARE(QFileInfo(last).fileName(), QStringLiteral("b.png"));
}

void TestBatch::refusesWhatCannotWork()
{
    QTemporaryDir dir;
    batch::BatchSpec spec;
    batch::BatchReport report = batch::runBatch(spec);
    QCOMPARE(report.problems.size(), size_t(1));
    QCOMPARE(report.problems[0].message, QStringLiteral("There are no images to print."));

    spec.images = {{writePhoto(dir, QStringLiteral("a.png"), 600, 400), {}}};
    spec.output = batch::BatchOutput::Printer;
    QCOMPARE(batch::runBatch(spec).problems[0].message,
             QStringLiteral("There is no printer to print on."));

    spec.output = batch::BatchOutput::CombinedPdf;
    QCOMPARE(batch::runBatch(spec).problems[0].message, QStringLiteral("There is no file to write."));

    spec.output = batch::BatchOutput::PdfFiles;
    spec.target = dir.filePath(QStringLiteral("a.png/inside"));
    QCOMPARE(batch::runBatch(spec).problems[0].message,
             QStringLiteral("The folder cannot be created."));

    // A layout that does not fit is the image's problem, and the rest goes on.
    spec.target = dir.filePath(QStringLiteral("out"));
    spec.preset.mode = core::LayoutMode::Photo;
    spec.preset.photo.sizing = core::PhotoSizing::Exact;
    spec.preset.photo.exactSize = QSizeF(core::mmToPt(500.0), core::mmToPt(700.0));
    report = batch::runBatch(spec);
    QCOMPARE(report.problems.size(), size_t(1));
    QCOMPARE(report.problems[0].path, spec.images[0].path);
    QVERIFY(report.outputs.isEmpty());
}

QTEST_MAIN(TestBatch)
#include "tst_batch.moc"
