// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/imagelist.h"
#include "render/drawing.h"
#include "render/imageio.h"
#include "render/pdf_boxes.h"

#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

using cs::app::ImageList;
using cs::app::ImageListView;

class TestImageList : public QObject
{
    Q_OBJECT

private slots:
    void readsImagesInTheBackground();
    void unreadableFileSaysSo();
    void addLoadedNeedsNoWaiting();
    void reordersAndRemoves();
    void keepsAnAdjustmentPerImage();
    void showsResolutionsAndSoftImages();
    void takesDroppedFilesAndFolders();
    void saysWhatTheUserChanged();
    void restoresAState();
    void readsAgainWhatLeftUnread();
    void restoreKeepsTheTrimOfAPdfPage();

private:
    QString writeImage(const QString &name, QSize size);
    QTemporaryDir m_dir;
};

QString TestImageList::writeImage(const QString &name, QSize size)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    const QString path = m_dir.filePath(name);
    return image.save(path) ? path : QString();
}

void TestImageList::readsImagesInTheBackground()
{
    const QString wide = writeImage(QStringLiteral("wide.png"), QSize(1200, 800));
    const QString tall = writeImage(QStringLiteral("tall.png"), QSize(300, 600));
    ImageList list;
    QSignalSpy changed(&list, &ImageList::changed);
    QSignalSpy current(&list, &ImageList::currentChanged);
    list.addFiles({wide, tall});
    QCOMPARE(list.count(), 2);
    QCOMPARE(list.currentIndex(), 0); // the first one added
    QVERIFY(!current.isEmpty());
    QTRY_VERIFY(!list.isLoading());
    QVERIFY(changed.size() >= 3); // the add, and each image read

    QCOMPARE(list.entry(0)->pixels, QSize(1200, 800));
    QCOMPARE(list.entry(1)->pixels, QSize(300, 600));
    QVERIFY(list.entry(0)->isReady());
    // Thumbnails are small, whatever the image.
    QCOMPARE(list.entry(0)->thumbnail.width(), ImageList::kThumbnailSide);
    QCOMPARE(list.entry(1)->thumbnail.size(), QSize(192, 384));
    QCOMPARE(list.paths(), QStringList({wide, tall}));
    QCOMPARE(list.findChild<QLabel *>(QStringLiteral("imageCount"))->text(),
             QStringLiteral("2 images"));

    // Adding more selects the first of them, and only that.
    list.addFiles({tall});
    QCOMPARE(list.currentIndex(), 2);
    QCOMPARE(list.findChild<ImageListView *>(QStringLiteral("imageList"))->selectedItems().size(),
             1);
    QTRY_VERIFY(!list.isLoading());
}

void TestImageList::unreadableFileSaysSo()
{
    ImageList list;
    list.addFiles({m_dir.filePath(QStringLiteral("missing.jpg"))});
    QTRY_VERIFY(!list.isLoading());
    QVERIFY(!list.entry(0)->isReady());
    QVERIFY(!list.entry(0)->error.isEmpty());
    auto *view = list.findChild<ImageListView *>(QStringLiteral("imageList"));
    QVERIFY(view->item(0)->text().contains(QStringLiteral("Cannot read")));
}

void TestImageList::addLoadedNeedsNoWaiting()
{
    ImageList list;
    cs::render::ImagePreview preview;
    preview.pixelSize = QSize(4000, 3000);
    preview.thumbnail = QImage(2048, 1536, QImage::Format_RGB32);
    list.addLoaded(QStringLiteral("big.jpg"), preview);
    QVERIFY(!list.isLoading());
    QVERIFY(list.currentEntry()->isReady());
    QCOMPARE(list.currentEntry()->pixels, QSize(4000, 3000));
    QCOMPARE(list.currentEntry()->thumbnail.width(), ImageList::kThumbnailSide);
}

void TestImageList::reordersAndRemoves()
{
    const QString a = writeImage(QStringLiteral("a.png"), QSize(40, 30));
    const QString b = writeImage(QStringLiteral("b.png"), QSize(40, 30));
    const QString c = writeImage(QStringLiteral("c.png"), QSize(40, 30));
    ImageList list;
    list.addFiles({a, b, c});
    QTRY_VERIFY(!list.isLoading());

    QSignalSpy changed(&list, &ImageList::changed);
    list.moveImage(0, 2);
    QCOMPARE(list.paths(), QStringList({b, c, a}));
    QCOMPARE(list.currentIndex(), 2); // the moved image stays current
    QCOMPARE(changed.size(), 1);
    QVERIFY(list.entry(2)->isReady()); // its entry moved with it

    auto *view = list.findChild<ImageListView *>(QStringLiteral("imageList"));
    auto *remove = list.findChild<QPushButton *>(QStringLiteral("removeImages"));
    view->clearSelection();
    QVERIFY(!remove->isEnabled());
    view->item(0)->setSelected(true);
    view->item(2)->setSelected(true);
    QVERIFY(remove->isEnabled());
    remove->click();
    QCOMPARE(list.paths(), QStringList({c}));

    list.clear();
    QCOMPARE(list.count(), 0);
    QCOMPARE(list.currentEntry(), nullptr);
}

void TestImageList::keepsAnAdjustmentPerImage()
{
    const QString a = writeImage(QStringLiteral("d.png"), QSize(40, 30));
    ImageList list;
    list.addFiles({a, a});
    QTRY_VERIFY(!list.isLoading());
    cs::core::ImageAdjust adjust;
    adjust.quarterTurns = 5;
    list.setAdjust(1, adjust);
    QCOMPARE(list.entry(1)->adjust.quarterTurns, 1);
    QCOMPARE(list.entry(0)->adjust, cs::core::ImageAdjust{});
}

void TestImageList::showsResolutionsAndSoftImages()
{
    const QString a = writeImage(QStringLiteral("e.png"), QSize(40, 30));
    ImageList list;
    list.addFiles({a, a, a});
    QTRY_VERIFY(!list.isLoading());
    auto *view = list.findChild<ImageListView *>(QStringLiteral("imageList"));
    const QImage plainIcon = view->item(0)->icon().pixmap(64).toImage();

    QSignalSpy changed(&list, &ImageList::changed);
    // The third does not print; an entry missing at the end counts as 0.
    list.setResolutions({300.4, 92.0}, 150);
    QCOMPARE(changed.size(), 0); // the window sets them after laying out: no loop
    QCOMPARE(list.entry(0)->dpi, 300.4);
    QVERIFY(view->item(0)->text().endsWith(QStringLiteral("40 × 30 px, 300 dpi")));
    QVERIFY(view->item(1)->text().endsWith(QStringLiteral("40 × 30 px, 92 dpi")));
    QVERIFY(view->item(2)->text().endsWith(QStringLiteral("40 × 30 px")));

    // The soft one says so, in its tooltip and with a warning on its icon.
    QVERIFY(!view->item(0)->toolTip().contains(QStringLiteral("Low resolution")));
    QVERIFY(view->item(1)->toolTip().contains(
        QStringLiteral("Low resolution, below 150 dpi: it will look soft in print.")));
    QVERIFY(!view->item(1)->data(Qt::AccessibleDescriptionRole).toString().isEmpty());
    QCOMPARE(view->item(0)->icon().pixmap(64).toImage(), plainIcon);
    QVERIFY(view->item(1)->icon().pixmap(64).toImage() != plainIcon);

    // A lower limit takes the warning away.
    list.setResolutions({300.4, 92.0}, 90);
    QVERIFY(!view->item(1)->toolTip().contains(QStringLiteral("Low resolution")));
    QCOMPARE(view->item(1)->icon().pixmap(64).toImage(), plainIcon);

    // Moving an image takes its resolution along until the next layout.
    list.moveImage(1, 0);
    QCOMPARE(list.entry(0)->dpi, 92.0);
    list.setResolutions({}, 150);
    QCOMPARE(list.entry(0)->dpi, 0.0);
    QVERIFY(view->item(0)->text().endsWith(QStringLiteral("40 × 30 px")));
}

void TestImageList::takesDroppedFilesAndFolders()
{
    QTemporaryDir folder;
    QImage image(20, 10, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(folder.filePath(QStringLiteral("img10.png"))));
    QVERIFY(image.save(folder.filePath(QStringLiteral("img2.png"))));
    const QString single = writeImage(QStringLiteral("e.png"), QSize(40, 30));

    // The folder's images in natural order; web addresses are left out.
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(single), QUrl::fromLocalFile(folder.path()),
                  QUrl(QStringLiteral("https://example.org/photo.jpg"))});
    const QStringList expected{single, folder.filePath(QStringLiteral("img2.png")),
                               folder.filePath(QStringLiteral("img10.png"))};
    QCOMPARE(cs::app::droppedImageFiles(&mime), expected);

    // What the view takes is added to the list. (Without a window system, Qt delivers
    // no drop events, so the view's signal stands in for one.)
    ImageList list;
    auto *view = list.findChild<ImageListView *>(QStringLiteral("imageList"));
    emit view->filesDropped(expected);
    QCOMPARE(list.paths(), expected);
    QTRY_VERIFY(!list.isLoading());
}

// Removing, moving and dropping files on the list are the user's changes; what the window
// does through the list is not.
void TestImageList::saysWhatTheUserChanged()
{
    const QString a = writeImage(QStringLiteral("a.png"), QSize(40, 30));
    const QString b = writeImage(QStringLiteral("b.png"), QSize(40, 30));
    const QString c = writeImage(QStringLiteral("c.png"), QSize(40, 30));
    ImageList list;
    QSignalSpy edited(&list, &ImageList::edited);
    list.addFiles({a, b, c});
    QTRY_VERIFY(!list.isLoading());
    list.setAdjust(0, {1, {}});
    QCOMPARE(edited.size(), 0);

    list.moveImage(0, 2);
    QCOMPARE(edited.size(), 1);
    QCOMPARE(edited.last().at(1).toString(), QStringLiteral("Move Image"));
    auto before = edited.last().at(0).value<cs::app::ImageListState>();
    QCOMPARE(before.images.size(), size_t(3));
    QCOMPARE(before.images.front().entry.path, a);

    // Dragging moves a row of the model.
    auto *view = list.findChild<ImageListView *>(QStringLiteral("imageList"));
    QVERIFY(view->model()->moveRow(QModelIndex(), 0, QModelIndex(), 3));
    QCOMPARE(list.paths(), QStringList({c, a, b}));
    QCOMPARE(edited.size(), 2);
    before = edited.last().at(0).value<cs::app::ImageListState>();
    QCOMPARE(before.images.front().entry.path, b);

    list.setCurrentIndex(1);
    list.removeSelected();
    QCOMPARE(edited.size(), 3);
    QCOMPARE(edited.last().at(1).toString(), QStringLiteral("Remove Image"));
    QCOMPARE(list.paths(), QStringList({c, b}));

    list.clear();
    QCOMPARE(edited.size(), 3);
}

void TestImageList::restoresAState()
{
    const QString a = writeImage(QStringLiteral("a.png"), QSize(40, 30));
    const QString b = writeImage(QStringLiteral("b.png"), QSize(30, 40));
    const QString c = writeImage(QStringLiteral("c.png"), QSize(50, 30));
    ImageList list;
    list.addFiles({a, b, c});
    QTRY_VERIFY(!list.isLoading());
    list.setCurrentIndex(1);
    const cs::app::ImageListState three = list.state();
    QCOMPARE(three.images.size(), size_t(3));
    QCOMPARE(three.current, three.images[1].id);

    list.setAdjust(2, {1, {}});
    list.moveImage(2, 0);
    list.setCurrentIndex(0);
    list.removeSelected();
    QCOMPARE(list.paths(), QStringList({a, b}));
    QVERIFY(!cs::app::sameImages(list.state(), three));

    QSignalSpy changed(&list, &ImageList::changed);
    QSignalSpy current(&list, &ImageList::currentChanged);
    list.restore(three);
    QCOMPARE(list.paths(), QStringList({a, b, c}));
    QVERIFY(cs::app::sameImages(list.state(), three));
    QCOMPARE(list.entry(2)->adjust, cs::core::ImageAdjust{});
    QCOMPARE(list.entry(2)->pixels, QSize(50, 30)); // as read, not read again
    QVERIFY(!list.isLoading());
    QCOMPARE(list.currentIndex(), 1);
    QCOMPARE(changed.size(), 1);
    QCOMPARE(current.size(), 1);
    QVERIFY(list.findChild<QLabel *>(QStringLiteral("imageCount"))->text().startsWith(
        QStringLiteral("3 images")));
}

// An image that left the list before it was read is read when it comes back.
void TestImageList::readsAgainWhatLeftUnread()
{
    const QString a = writeImage(QStringLiteral("a.png"), QSize(40, 30));
    ImageList list;
    list.addFiles({a});
    const cs::app::ImageListState added = list.state();
    // Under load the reading can end before addFiles() returns, as then() runs at once
    // when it has: then nothing is left unread to take away.
    if (!added.images.front().entry.loading)
        QSKIP("the image was read before it could be taken away");
    list.clear();
    QTest::qWait(50); // what it read finds no image
    list.restore(added);
    QCOMPARE(list.count(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(list.entry(0)->isReady(), 30000);
    QCOMPARE(list.entry(0)->pixels, QSize(40, 30));
}

// A PDF page starts cut at its TrimBox once read; going back to the list as it was when
// the page was added keeps that cut.
void TestImageList::restoreKeepsTheTrimOfAPdfPage()
{
    if (!cs::render::canReadPdf() || !cs::render::canWritePageBoxes())
        QSKIP("built without Qt PDF or qpdf");
    const QString page = cs::render::pageSource(QFINDTESTDATA("data/vector/cards.pdf"), 1);
    ImageList list;
    list.addFiles({page});
    const cs::app::ImageListState added = list.state();
    // Rendering a PDF page can take a while when every test runs at once.
    QTRY_VERIFY_WITH_TIMEOUT(!list.isLoading(), 30000);
    const QRectF trim = list.entry(0)->adjust.crop;
    QVERIFY(trim.width() < 0.99);
    list.setAdjust(0, {1, QRectF(0.2, 0.2, 0.5, 0.5)});
    list.restore(added);
    QCOMPARE(list.entry(0)->adjust, (cs::core::ImageAdjust{0, trim}));
}

QTEST_MAIN(TestImageList)
#include "tst_imagelist.moc"
