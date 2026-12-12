// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/imagefiledialog.h"

#include <QDir>
#include <QFile>
#include <QFileSystemModel>
#include <QLabel>
#include <QListView>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

using pk::app::ImageFileDialog;
using pk::app::ImagePreviewPanel;

namespace {

QString infoText(const ImagePreviewPanel &panel)
{
    const auto *info = panel.findChild<QLabel *>(QStringLiteral("previewInfo"));
    return info ? info->text() : QString();
}

bool hasThumbnail(const ImagePreviewPanel &panel)
{
    const auto *image = panel.findChild<QLabel *>(QStringLiteral("previewImage"));
    return image && !image->pixmap().isNull();
}

} // namespace

class TestImageFileDialog : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void panelShowsSizeAndPrintSize();
    void panelRejectsNonImage();
    void panelClearsForFolder();
    void dialogListsImagesWhateverTheCase();
    void dialogPreviewsCurrentFile();
    void dialogPreselectsLastImage();

private:
    QTemporaryDir m_dir;
    QString m_photo; // 1600 x 1200 px
};

void TestImageFileDialog::initTestCase()
{
    QImage image(1600, 1200, QImage::Format_RGB32);
    QPainter painter(&image);
    QLinearGradient gradient(0, 0, image.width(), image.height());
    gradient.setColorAt(0.0, QColor(0x1d, 0x4e, 0x89));
    gradient.setColorAt(1.0, QColor(0xf2, 0x9e, 0x4c));
    painter.fillRect(image.rect(), gradient);
    painter.setBrush(QColor(0xfa, 0xf3, 0xdd));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QPoint(1050, 450), 260, 260);
    painter.end();

    m_photo = m_dir.filePath(QStringLiteral("photo.png"));
    QVERIFY(image.save(m_photo));
    // Camera files often have upper-case extensions.
    QVERIFY(image.save(m_dir.filePath(QStringLiteral("CAMERA.JPG")), "jpeg"));
    QFile notes(m_dir.filePath(QStringLiteral("notes.txt")));
    QVERIFY(notes.open(QIODevice::WriteOnly));
    notes.write("not an image\n");
}

void TestImageFileDialog::panelShowsSizeAndPrintSize()
{
    ImagePreviewPanel panel;
    panel.showFile(m_photo);
    // 1600 px at 300 dpi = 135.5 mm, 1200 px = 101.6 mm; at 150 dpi twice that.
    QTRY_VERIFY2(infoText(panel).contains(QStringLiteral("1600 × 1200 px")),
                 qPrintable(infoText(panel)));
    QVERIFY2(infoText(panel).contains(QStringLiteral("300 dpi: 135 × 102 mm")),
             qPrintable(infoText(panel)));
    QVERIFY2(infoText(panel).contains(QStringLiteral("150 dpi: 271 × 203 mm")),
             qPrintable(infoText(panel)));
    QVERIFY(hasThumbnail(panel));
}

void TestImageFileDialog::panelRejectsNonImage()
{
    ImagePreviewPanel panel;
    panel.showFile(m_dir.filePath(QStringLiteral("notes.txt")));
    QTRY_VERIFY2(infoText(panel).startsWith(QStringLiteral("No preview")),
                 qPrintable(infoText(panel)));
    QVERIFY(!hasThumbnail(panel));
}

void TestImageFileDialog::panelClearsForFolder()
{
    ImagePreviewPanel panel;
    panel.showFile(m_photo);
    QTRY_VERIFY(hasThumbnail(panel));
    panel.showFile(m_dir.path());
    QVERIFY(!hasThumbnail(panel));
    // A load still running for the photo must not come back.
    QTest::qWait(300);
    QVERIFY(!hasThumbnail(panel));
}

void TestImageFileDialog::dialogListsImagesWhateverTheCase()
{
    ImageFileDialog dialog(nullptr, m_dir.path());
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    auto *view = dialog.findChild<QListView *>(QStringLiteral("listView"));
    QVERIFY(view);
    // photo.png and CAMERA.JPG, not notes.txt.
    QTRY_COMPARE(view->model()->rowCount(view->rootIndex()), 2);
}

void TestImageFileDialog::dialogPreviewsCurrentFile()
{
    ImageFileDialog dialog(nullptr, m_dir.path());
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QVERIFY(dialog.previewPanel());

    auto *model = dialog.findChild<QFileSystemModel *>();
    auto *view = dialog.findChild<QListView *>(QStringLiteral("listView"));
    QVERIFY(model && view);
    QTRY_COMPARE(view->model()->rowCount(view->rootIndex()), 2);

    // What a click or the arrow keys do: make the photo the current item.
    view->setCurrentIndex(model->index(m_photo));
    QTRY_VERIFY2(infoText(*dialog.previewPanel()).contains(QStringLiteral("1600 × 1200 px")),
                 qPrintable(infoText(*dialog.previewPanel())));
}

void TestImageFileDialog::dialogPreselectsLastImage()
{
    ImageFileDialog dialog(nullptr, m_dir.path());
    dialog.preselectFile(m_photo);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QTRY_VERIFY2(infoText(*dialog.previewPanel()).contains(QStringLiteral("1600 × 1200 px")),
                 qPrintable(infoText(*dialog.previewPanel())));
    QTRY_COMPARE(dialog.selectedFiles().value(0), m_photo);

    if (const QString artifacts = qEnvironmentVariable("PK_TEST_ARTIFACTS"); !artifacts.isEmpty()) {
        QTest::qWait(50);
        dialog.grab().save(QDir(artifacts).filePath(QStringLiteral("open-dialog.png")));
    }
}

QTEST_MAIN(TestImageFileDialog)
#include "tst_imagefiledialog.moc"
