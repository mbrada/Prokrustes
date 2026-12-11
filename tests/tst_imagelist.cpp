// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/imagelist.h"

#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

using bb::app::ImageList;
using bb::app::ImageListView;

class TestImageList : public QObject
{
    Q_OBJECT

private slots:
    void readsImagesInTheBackground();
    void unreadableFileSaysSo();
    void addLoadedNeedsNoWaiting();
    void reordersAndRemoves();
    void keepsAnAdjustmentPerImage();
    void takesDroppedFilesAndFolders();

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
    bb::render::ImagePreview preview;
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
    bb::core::ImageAdjust adjust;
    adjust.quarterTurns = 5;
    list.setAdjust(1, adjust);
    QCOMPARE(list.entry(1)->adjust.quarterTurns, 1);
    QCOMPARE(list.entry(0)->adjust, bb::core::ImageAdjust{});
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
    QCOMPARE(bb::app::droppedImageFiles(&mime), expected);

    // What the view takes is added to the list. (Without a window system, Qt delivers
    // no drop events, so the view's signal stands in for one.)
    ImageList list;
    auto *view = list.findChild<ImageListView *>(QStringLiteral("imageList"));
    emit view->filesDropped(expected);
    QCOMPARE(list.paths(), expected);
    QTRY_VERIFY(!list.isLoading());
}

QTEST_MAIN(TestImageList)
#include "tst_imagelist.moc"
