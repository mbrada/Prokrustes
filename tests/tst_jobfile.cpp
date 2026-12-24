// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "batch/jobfile.h"
#include "batch/presetstore.h"
#include "core/labels.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

using namespace pk;

namespace {

batch::Job sampleJob(const QString &folder)
{
    batch::Job job;
    job.preset = batch::builtInPresets().front();
    batch::BatchImage turned{QDir(folder).filePath(QStringLiteral("photos/a.jpg")), {}};
    turned.adjust.quarterTurns = 3;
    turned.adjust.crop = QRectF(0.1, 0.0, 0.8, 0.5);
    job.images = {turned, {QDir(folder).filePath(QStringLiteral("b.png")), {}},
                  {QDir(folder).filePath(QStringLiteral("cards.pdf#page=2")), {}}};
    return job;
}

} // namespace

class TestJobFile : public QObject
{
    Q_OBJECT

private slots:
    void writesRelativePaths();
    void roundTripsThroughAFile();
    void keepsABooklet();
    void movesWithItsPhotos();
    void keepsStraighteningAndTones();
    void keepsTheDataFile();
    void keepsTheSaturation();
    void keepsTheMirroring();
    void keepsPlacedCells();
    void reducingInkNeedsVersion4();
    void rejectsBadJobs_data();
    void rejectsBadJobs();
    void reportsUnreadableFiles();
};

void TestJobFile::writesRelativePaths()
{
    const QString folder = QDir::cleanPath(QDir::tempPath() + QStringLiteral("/jobs"));
    batch::Job job = sampleJob(folder);
    job.images.push_back({QDir::cleanPath(folder + QStringLiteral("/../elsewhere/c.tif")), {}});
    const QJsonObject json = batch::jobToJson(job, folder);
    QCOMPARE(json.value(u"format").toString(), QStringLiteral("prokrustes-job"));
    QCOMPARE(json.value(u"version").toInt(), 1);
    QCOMPARE(json.value(u"preset").toObject(), core::presetToJson(job.preset));
    const QJsonArray images = json.value(u"images").toArray();
    QCOMPARE(images.size(), 4);
    QCOMPARE(images[0].toObject(),
             QJsonDocument::fromJson(R"({"path": "photos/a.jpg", "rotate": 270,
                 "crop": {"left": 0.1, "top": 0, "width": 0.8, "height": 0.5}})")
                 .object());
    QCOMPARE(images[1].toObject(),
             QJsonDocument::fromJson(R"({"path": "b.png"})").object());
    // A page of a PDF as a number of its own.
    QCOMPARE(images[2].toObject(),
             QJsonDocument::fromJson(R"({"path": "cards.pdf", "page": 2})").object());
    QCOMPARE(images[3].toObject().value(u"path").toString(), QStringLiteral("../elsewhere/c.tif"));
}

void TestJobFile::roundTripsThroughAFile()
{
    QTemporaryDir dir;
    const batch::Job job = sampleJob(dir.path());
    const QString path = dir.filePath(QStringLiteral("wall.pkjob"));
    QString error;
    QVERIFY2(batch::writeJobFile(path, job, &error), qPrintable(error));
    const std::optional<batch::Job> read = batch::readJobFile(path, &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(core::presetToJson(read->preset), core::presetToJson(job.preset));
    QCOMPARE(read->images.size(), job.images.size());
    for (size_t i = 0; i < job.images.size(); ++i) {
        QCOMPARE(read->images[i].path, job.images[i].path);
        QCOMPARE(read->images[i].adjust, job.images[i].adjust);
    }
}

void TestJobFile::keepsABooklet()
{
    // The pages of a PDF in signatures with creep, as the window saves them.
    QTemporaryDir dir;
    batch::Job job;
    job.preset.mode = core::LayoutMode::Booklet;
    job.preset.booklet.binding = core::Binding::Signatures;
    job.preset.booklet.sheetsPerSignature = 3;
    job.preset.booklet.paperThickness = core::mmToPt(0.1);
    for (int page = 1; page <= 3; ++page)
        job.images.push_back({dir.filePath(QStringLiteral("zine.pdf#page=%1").arg(page)), {}});
    const QString path = dir.filePath(QStringLiteral("zine.pkjob"));
    QString error;
    QVERIFY2(batch::writeJobFile(path, job, &error), qPrintable(error));
    const std::optional<batch::Job> read = batch::readJobFile(path, &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->preset.mode, core::LayoutMode::Booklet);
    QCOMPARE(read->preset.booklet.binding, core::Binding::Signatures);
    QCOMPARE(read->preset.booklet.sheetsPerSignature, 3);
    QVERIFY(qAbs(read->preset.booklet.paperThickness - core::mmToPt(0.1)) < 1e-9);
    QCOMPARE(read->images.size(), size_t(3));
    QCOMPARE(read->images[2].path, job.images[2].path);
    // Version 0.6.0 prints it as it is.
    QCOMPARE(batch::jobToJson(job, dir.path()).value(u"version").toInt(), 1);

    // Bound at the right, folded twice or with pages of their own size, as version 0.6.0 would
    // not print it: version 4.
    for (int change = 0; change < 3; ++change) {
        batch::Job newer = job;
        core::BookletSettings &booklet = newer.preset.booklet;
        if (change == 0)
            booklet.edge = core::BindingEdge::Right;
        else if (change == 1)
            booklet.folds = 2;
        else
            booklet.pageSize = QSizeF(core::mmToPt(100.0), core::mmToPt(140.0));
        const QJsonObject json = batch::jobToJson(newer, dir.path());
        QCOMPARE(json.value(u"version").toInt(), 4);
        const std::optional<batch::Job> again = batch::jobFromJson(json, dir.path(), &error);
        QVERIFY2(again, qPrintable(error));
        QCOMPARE(again->preset.booklet.edge, booklet.edge);
        QCOMPARE(again->preset.booklet.folds, booklet.folds);
        QCOMPARE(again->preset.booklet.pageSize.isEmpty(), booklet.pageSize.isEmpty());
        // Settings of a mode the job does not use count for nothing.
        newer.preset.mode = core::LayoutMode::Grid;
        QCOMPARE(batch::jobToJson(newer, dir.path()).value(u"version").toInt(), 1);
    }
}

void TestJobFile::movesWithItsPhotos()
{
    QTemporaryDir first;
    QTemporaryDir second;
    const QString name = QStringLiteral("job.pkjob");
    QVERIFY(batch::writeJobFile(QDir(first.path()).filePath(name), sampleJob(first.path())));
    QVERIFY(QFile::copy(QDir(first.path()).filePath(name), QDir(second.path()).filePath(name)));

    const std::optional<batch::Job> moved = batch::readJobFile(QDir(second.path()).filePath(name));
    QVERIFY(moved);
    QCOMPARE(moved->images[0].path, QDir(second.path()).filePath(QStringLiteral("photos/a.jpg")));
    QCOMPARE(moved->images[1].path, QDir(second.path()).filePath(QStringLiteral("b.png")));
}

// Version 2: any rotation, written as the quarter turns plus the straightening, and the
// tones; a job without them stays version 1.
void TestJobFile::keepsStraighteningAndTones()
{
    const QString folder = QDir::tempPath();
    batch::Job job = sampleJob(folder);
    core::ImageAdjust &adjust = job.images[0].adjust;
    adjust.quarterTurns = 1;
    adjust.straighten = 2.5;
    adjust.tones = {10, -5, 1.2};
    job.images[1].adjust.straighten = -3.0;

    const QJsonObject json = batch::jobToJson(job, folder);
    QCOMPARE(json.value(u"version").toInt(), 2);
    const QJsonArray images = json.value(u"images").toArray();
    const QJsonObject first = images[0].toObject();
    QCOMPARE(first.value(u"rotate").toDouble(), 92.5);
    QCOMPARE(first.value(u"brightness").toInt(), 10);
    QCOMPARE(first.value(u"contrast").toInt(), -5);
    QCOMPARE(first.value(u"gamma").toDouble(), 1.2);
    QCOMPARE(images[1].toObject().value(u"rotate").toDouble(), -3.0);
    QVERIFY(!images[1].toObject().contains(u"brightness"));

    QString error;
    const std::optional<batch::Job> read = batch::jobFromJson(json, folder, &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->images[0].adjust, adjust);
    QCOMPARE(read->images[1].adjust, job.images[1].adjust);
}

// Version 3: a data file, relative to the job like the images.
void TestJobFile::keepsTheDataFile()
{
    QTemporaryDir dir;
    batch::Job job = sampleJob(dir.path());
    job.dataPath = QDir(dir.path()).filePath(QStringLiteral("lists/names.csv"));
    const QJsonObject json = batch::jobToJson(job, dir.path());
    QCOMPARE(json.value(u"version").toInt(), 3);
    QCOMPARE(json.value(u"data").toString(), QStringLiteral("lists/names.csv"));

    QTemporaryDir other;
    QString error;
    const std::optional<batch::Job> moved = batch::jobFromJson(json, other.path(), &error);
    QVERIFY2(moved, qPrintable(error));
    QCOMPARE(moved->dataPath, QDir(other.path()).filePath(QStringLiteral("lists/names.csv")));
    // Without one, nothing of it is written.
    QVERIFY(!batch::jobToJson(sampleJob(dir.path()), dir.path()).contains(u"data"));
    QVERIFY(batch::jobFromJson(batch::jobToJson(sampleJob(dir.path()), dir.path()), dir.path())
                ->dataPath.isEmpty());
}

// Version 4: the saturation, only when an image has it.
void TestJobFile::keepsTheSaturation()
{
    QTemporaryDir dir;
    batch::Job job = sampleJob(dir.path());
    job.images[1].adjust.tones.saturation = -40;
    QJsonObject json = batch::jobToJson(job, dir.path());
    QCOMPARE(json.value(u"version").toInt(), 4);
    const QJsonArray images = json.value(u"images").toArray();
    QCOMPARE(images[1].toObject().value(u"saturation").toInt(), -40);
    QVERIFY(!images[0].toObject().contains(u"saturation"));
    QVERIFY(!images[1].toObject().contains(u"gamma"));

    QString error;
    const std::optional<batch::Job> read = batch::jobFromJson(json, dir.path(), &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->images[1].adjust, job.images[1].adjust);

    // A data file, which needs version 3, leaves it at 4.
    job.dataPath = QDir(dir.path()).filePath(QStringLiteral("names.csv"));
    QCOMPARE(batch::jobToJson(job, dir.path()).value(u"version").toInt(), 4);
    // Other tones alone stay at version 2.
    job.dataPath.clear();
    job.images[1].adjust.tones = {10, 0, 1.0, 0};
    QCOMPARE(batch::jobToJson(job, dir.path()).value(u"version").toInt(), 2);
}

// Version 5: mirrored images, which older versions would print unmirrored.
void TestJobFile::keepsTheMirroring()
{
    QTemporaryDir dir;
    batch::Job job = sampleJob(dir.path());
    core::ImageAdjust &adjust = job.images[1].adjust;
    adjust.quarterTurns = 1;
    adjust.straighten = 2.5;
    adjust.crop = QRectF(0.0, 0.0, 0.5, 1.0);
    adjust.mirror.vertical = true;
    QJsonObject json = batch::jobToJson(job, dir.path());
    QCOMPARE(json.value(u"version").toInt(), 5);
    const QJsonArray images = json.value(u"images").toArray();
    QVERIFY(!images[0].toObject().contains(u"mirror"));
    QCOMPARE(images[1].toObject().value(u"mirror").toString(), QStringLiteral("vertical"));
    // As shown, the mirrored picture leans the other way.
    QCOMPARE(images[1].toObject().value(u"rotate").toDouble(), 87.5);

    QString error;
    const std::optional<batch::Job> read = batch::jobFromJson(json, dir.path(), &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->images[0].adjust, job.images[0].adjust);
    QCOMPARE(read->images[1].adjust, adjust);

    QJsonObject image = images[1].toObject();
    image[u"mirror"] = QStringLiteral("sideways");
    json[u"images"] = QJsonArray{image};
    QVERIFY(!batch::jobFromJson(json, dir.path(), &error));
    QCOMPARE(error, QStringLiteral("The mirroring of image 1 of the job is unknown."));
}

// Version 4 also for a grid's placed cells, which a label sheet lays out.
void TestJobFile::keepsPlacedCells()
{
    QTemporaryDir dir;
    batch::Job job = sampleJob(dir.path());
    core::applyLabelSheet(job.preset, *core::findLabelSheet(u"L7160"));
    const QJsonObject json = batch::jobToJson(job, dir.path());
    QCOMPARE(json.value(u"version").toInt(), 4);
    QString error;
    const std::optional<batch::Job> read = batch::jobFromJson(json, dir.path(), &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(core::labelSheetOf(read->preset), core::findLabelSheet(u"L7160"));

    // Cells of a size stay at version 1, as do placed cells of a mode that has none.
    job.preset.grid.cells.cells = core::GridCells::Size;
    QCOMPARE(batch::jobToJson(job, dir.path()).value(u"version").toInt(), 1);
    job.preset.grid.cells.cells = core::GridCells::Placed;
    job.preset.mode = core::LayoutMode::Photo;
    QCOMPARE(batch::jobToJson(job, dir.path()).value(u"version").toInt(), 1);
}

// Version 4 also when the job reduces the ink of a CMYK PDF, which prints differently; an
// ink limit alone only names pictures.
void TestJobFile::reducingInkNeedsVersion4()
{
    QTemporaryDir dir;
    batch::Job job = sampleJob(dir.path());
    job.preset.colour.cmyk = true;
    job.preset.colour.inkLimit = 300;
    QCOMPARE(batch::jobToJson(job, dir.path()).value(u"version").toInt(), 1);
    job.preset.colour.reduceInk = true;
    const QJsonObject json = batch::jobToJson(job, dir.path());
    QCOMPARE(json.value(u"version").toInt(), 4);
    QString error;
    const std::optional<batch::Job> read = batch::jobFromJson(json, dir.path(), &error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->preset.colour, job.preset.colour);
    // Without CMYK there is nothing to reduce.
    job.preset.colour.cmyk = false;
    QCOMPARE(batch::jobToJson(job, dir.path()).value(u"version").toInt(), 1);
}

void TestJobFile::rejectsBadJobs_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<QString>("error");

    const QByteArray preset = R"("preset": {"format": "prokrustes-preset", "version": 1,
                                            "mode": "photo"})";
    QTest::newRow("preset file")
        << QByteArray(R"({"format": "prokrustes-preset", "version": 1, "mode": "photo"})")
        << QStringLiteral("This is not a Prokrustes job.");
    QTest::newRow("newer") << QByteArray(R"({"format": "prokrustes-job", "version": 7})")
                           << QStringLiteral("The job needs a newer Prokrustes (format version 7).");
    QTest::newRow("no preset") << QByteArray(R"({"format": "prokrustes-job", "version": 1})")
                               << QStringLiteral("The job has no preset.");
    QTest::newRow("bad preset")
        << QByteArray(R"({"format": "prokrustes-job", "version": 1,
                          "preset": {"format": "prokrustes-preset", "version": 1}})")
        << QStringLiteral("The preset has no mode.");
    QTest::newRow("no images")
        << QByteArray(R"({"format": "prokrustes-job", "version": 1, )" + preset + "}")
        << QStringLiteral("The job lists no images.");
    QTest::newRow("data without a path")
        << QByteArray(R"({"format": "prokrustes-job", "version": 3, )" + preset
                      + R"(, "images": [], "data": 5})")
        << QStringLiteral("The job's data file has no path.");
    QTest::newRow("no path")
        << QByteArray(R"({"format": "prokrustes-job", "version": 1, )" + preset
                      + R"(, "images": [{"path": "a.jpg"}, {"rotate": 90}]})")
        << QStringLiteral("Image 2 of the job has no path.");
    QTest::newRow("rotate")
        << QByteArray(R"({"format": "prokrustes-job", "version": 1, )" + preset
                      + R"(, "images": [{"path": "a.jpg", "rotate": "left"}]})")
        << QStringLiteral("The rotation of image 1 of the job is no number of degrees.");
    QTest::newRow("brightness")
        << QByteArray(R"({"format": "prokrustes-job", "version": 2, )" + preset
                      + R"(, "images": [{"path": "a.jpg", "brightness": 101}]})")
        << QStringLiteral("The brightness, contrast, gamma or saturation of image 1 of the job "
                          "is out of range.");
    QTest::newRow("gamma")
        << QByteArray(R"({"format": "prokrustes-job", "version": 2, )" + preset
                      + R"(, "images": [{"path": "a.jpg", "gamma": 0}]})")
        << QStringLiteral("The brightness, contrast, gamma or saturation of image 1 of the job "
                          "is out of range.");
    QTest::newRow("saturation")
        << QByteArray(R"({"format": "prokrustes-job", "version": 4, )" + preset
                      + R"(, "images": [{"path": "a.jpg", "saturation": -101}]})")
        << QStringLiteral("The brightness, contrast, gamma or saturation of image 1 of the job "
                          "is out of range.");
    QTest::newRow("page")
        << QByteArray(R"({"format": "prokrustes-job", "version": 1, )" + preset
                      + R"(, "images": [{"path": "a.pdf", "page": 0}]})")
        << QStringLiteral("Image 1 of the job has no valid page number.");
    QTest::newRow("fraction of a page")
        << QByteArray(R"({"format": "prokrustes-job", "version": 1, )" + preset
                      + R"(, "images": [{"path": "a.pdf", "page": 1.5}]})")
        << QStringLiteral("Image 1 of the job has no valid page number.");
    QTest::newRow("crop")
        << QByteArray(R"({"format": "prokrustes-job", "version": 1, )" + preset
                      + R"(, "images": [{"path": "a.jpg", "crop": {"left": 0.5, "width": 0.7}}]})")
        << QStringLiteral("The crop of image 1 of the job leaves the image.");
}

void TestJobFile::rejectsBadJobs()
{
    QFETCH(QByteArray, text);
    QFETCH(QString, error);
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(text, &parseError);
    QVERIFY2(parseError.error == QJsonParseError::NoError, qPrintable(parseError.errorString()));
    QString message;
    QVERIFY(!batch::jobFromJson(document.object(), QDir::tempPath(), &message));
    QCOMPARE(message, error);
}

void TestJobFile::reportsUnreadableFiles()
{
    QTemporaryDir dir;
    QString error;
    QVERIFY(!batch::readJobFile(dir.filePath(QStringLiteral("none.pkjob")), &error));
    QVERIFY(!error.isEmpty());

    const QString broken = dir.filePath(QStringLiteral("broken.pkjob"));
    QFile file(broken);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{\"format\": \"prokrustes-job\",");
    file.close();
    QVERIFY(!batch::readJobFile(broken, &error));
    QVERIFY2(error.startsWith(QStringLiteral("This is not JSON:")), qPrintable(error));

    QVERIFY(!batch::writeJobFile(dir.filePath(QStringLiteral("no/such/folder.pkjob")),
                                 batch::Job(), &error));
    QVERIFY(!error.isEmpty());
}

QTEST_GUILESS_MAIN(TestJobFile)
#include "tst_jobfile.moc"
