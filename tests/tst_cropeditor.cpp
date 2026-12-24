// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/cropeditor.h"
#include "app/editimagedialog.h"

#include <QCheckBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTest>

using pk::app::EditImageDialog;
using pk::app::CropEditor;

namespace {

constexpr double kTolerance = 1e-6;

// A 2:1 image.
QImage wideImage()
{
    QImage image(400, 200, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    return image;
}

// Width / height of a crop in image pixels.
double pixelAspect(const QRectF &crop, QSize turnedImage)
{
    return (crop.width() * turnedImage.width()) / (crop.height() * turnedImage.height());
}

void saveScreenshot(QWidget &widget, const QString &name)
{
    const QString artifacts = qEnvironmentVariable("PK_TEST_ARTIFACTS");
    if (!artifacts.isEmpty())
        widget.grab().save(QDir(artifacts).filePath(name));
}

} // namespace

class TestCropEditor : public QObject
{
    Q_OBJECT

private slots:
    void drawsCropOverTheImage();
    void dragInsideMovesTheCrop();
    void dragCornerKeepsTheShape();
    void shapeFitsInsideTheCrop();
    void dialogTurnsImageAndCrop();
    void dialogMirrorsImageAndCrop();
    void dialogStraightensAndTones();
    void dialogKeepsThePrintShape();
};

void TestCropEditor::drawsCropOverTheImage()
{
    CropEditor editor;
    editor.resize(424, 424); // 400 x 400 inside the padding
    editor.setImage(wideImage(), 0);
    const QRectF image = editor.imageRect();
    QCOMPARE(image.size(), QSizeF(400, 200));
    QCOMPARE(image.center(), QRectF(editor.rect()).center());

    editor.setCrop(QRectF(0.25, 0.0, 0.5, 1.0));
    QCOMPARE(editor.cropOnScreen(), QRectF(image.left() + 100, image.top(), 200, 200));

    // A quarter turn stands the image up.
    editor.setImage(wideImage(), 1);
    QCOMPARE(editor.imageRect().size(), QSizeF(200, 400));
}

void TestCropEditor::dragInsideMovesTheCrop()
{
    CropEditor editor;
    editor.resize(424, 424);
    editor.setImage(wideImage(), 0);
    editor.setCrop(QRectF(0.25, 0.25, 0.5, 0.5));
    editor.show();
    QVERIFY(QTest::qWaitForWindowExposed(&editor));

    const QPoint start = editor.cropOnScreen().center().toPoint();
    QTest::mousePress(&editor, Qt::LeftButton, {}, start);
    QTest::mouseMove(&editor, start + QPoint(40, 0));
    QTest::mouseRelease(&editor, Qt::LeftButton, {}, start + QPoint(40, 0));
    QVERIFY(qAbs(editor.crop().left() - 0.35) < kTolerance);
    QCOMPARE(editor.crop().size(), QSizeF(0.5, 0.5));

    // It stops at the edge of the image.
    const QPoint again = editor.cropOnScreen().center().toPoint();
    QTest::mousePress(&editor, Qt::LeftButton, {}, again);
    QTest::mouseMove(&editor, again + QPoint(500, 0));
    QTest::mouseRelease(&editor, Qt::LeftButton, {}, again + QPoint(500, 0));
    QVERIFY(qAbs(editor.crop().right() - 1.0) < kTolerance);
}

void TestCropEditor::dragCornerKeepsTheShape()
{
    CropEditor editor;
    editor.resize(424, 424);
    editor.setImage(wideImage(), 0);
    editor.setCrop(QRectF(0.25, 0.25, 0.5, 0.5));
    editor.setAspectRatio(1.0); // square in pixels
    editor.show();
    QVERIFY(QTest::qWaitForWindowExposed(&editor));
    QVERIFY(qAbs(pixelAspect(editor.crop(), QSize(400, 200)) - 1.0) < kTolerance);

    const QPoint corner = editor.cropOnScreen().bottomRight().toPoint();
    QTest::mousePress(&editor, Qt::LeftButton, {}, corner);
    QTest::mouseMove(&editor, corner + QPoint(30, 10));
    QTest::mouseRelease(&editor, Qt::LeftButton, {}, corner + QPoint(30, 10));
    QVERIFY(qAbs(pixelAspect(editor.crop(), QSize(400, 200)) - 1.0) < 0.01);
    QVERIFY(editor.crop().width() > 0.25);
}

void TestCropEditor::shapeFitsInsideTheCrop()
{
    CropEditor editor;
    editor.setImage(wideImage(), 0);
    // The whole 2:1 image cut to 3:2: full height, centred across.
    editor.setAspectRatio(1.5);
    QVERIFY(qAbs(editor.crop().height() - 1.0) < kTolerance);
    QVERIFY(qAbs(editor.crop().width() - 0.75) < kTolerance);
    QVERIFY(qAbs(editor.crop().center().x() - 0.5) < kTolerance);
}

void TestCropEditor::dialogTurnsImageAndCrop()
{
    pk::core::ImageAdjust adjust;
    adjust.crop = QRectF(0.0, 0.0, 0.5, 1.0); // left half
    EditImageDialog dialog(wideImage(), adjust, 0.0);
    QVERIFY(!dialog.findChild<QCheckBox *>(QStringLiteral("keepShape"))->isEnabled());

    dialog.findChild<QPushButton *>(QStringLiteral("rotateRight"))->click();
    QCOMPARE(dialog.adjust().quarterTurns, 1);
    // Turned clockwise, the left half is now the top half.
    QVERIFY(qAbs(dialog.adjust().crop.top()) < kTolerance);
    QVERIFY(qAbs(dialog.adjust().crop.height() - 0.5) < kTolerance);
    QVERIFY(qAbs(dialog.adjust().crop.width() - 1.0) < kTolerance);

    dialog.findChild<QPushButton *>(QStringLiteral("rotateLeft"))->click();
    QCOMPARE(dialog.adjust(), adjust);
}

void TestCropEditor::dialogMirrorsImageAndCrop()
{
    pk::core::ImageAdjust adjust;
    adjust.crop = QRectF(0.0, 0.0, 0.5, 0.75);
    adjust.straighten = 5.0;
    EditImageDialog dialog(wideImage(), adjust, 0.0);
    auto *rotation = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("rotation"));
    auto *across = dialog.findChild<QPushButton *>(QStringLiteral("mirrorHorizontally"));
    auto *down = dialog.findChild<QPushButton *>(QStringLiteral("mirrorVertically"));

    across->click();
    QCOMPARE(dialog.adjust().mirror, (pk::core::Mirror{true, false}));
    QCOMPARE(dialog.adjust().crop, QRectF(0.5, 0.0, 0.5, 0.75));
    QCOMPARE(rotation->value(), -5.0);
    // The angle is the one that shows.
    rotation->setValue(-4.0);
    QCOMPARE(dialog.adjust().straighten, 4.0);
    rotation->setValue(-5.0);

    down->click();
    QCOMPARE(dialog.adjust().mirror, (pk::core::Mirror{true, true}));
    QCOMPARE(dialog.adjust().crop, QRectF(0.5, 0.25, 0.5, 0.75));
    QCOMPARE(rotation->value(), 5.0);

    across->click();
    down->click();
    QCOMPARE(dialog.adjust(), adjust);

    across->click();
    dialog.findChild<QPushButton *>(QStringLiteral("reset"))->click();
    QCOMPARE(dialog.adjust(), pk::core::ImageAdjust{});
}

void TestCropEditor::dialogStraightensAndTones()
{
    using pk::core::ImageAdjust;
    using pk::core::ImageTones;
    EditImageDialog dialog(wideImage(), {}, 0.0);
    auto *rotation = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("rotation"));
    QVERIFY(rotation);
    rotation->setValue(100.0);
    QCOMPARE(dialog.adjust().quarterTurns, 1);
    QVERIFY(qAbs(dialog.adjust().straighten - 10.0) < kTolerance);
    dialog.findChild<QPushButton *>(QStringLiteral("rotateRight"))->click();
    QCOMPARE(dialog.adjust().quarterTurns, 2);
    QVERIFY(qAbs(dialog.adjust().straighten - 10.0) < kTolerance);
    QVERIFY(qAbs(rotation->value() + 170.0) < kTolerance);

    auto *brightness = dialog.findChild<QSpinBox *>(QStringLiteral("brightness"));
    auto *brightnessSlider = dialog.findChild<QSlider *>(QStringLiteral("brightnessSlider"));
    brightnessSlider->setValue(30);
    QCOMPARE(brightness->value(), 30);
    dialog.findChild<QSpinBox *>(QStringLiteral("contrast"))->setValue(-20);
    QCOMPARE(dialog.findChild<QSlider *>(QStringLiteral("contrastSlider"))->value(), -20);
    dialog.findChild<QSlider *>(QStringLiteral("gammaSlider"))->setValue(100);
    QCOMPARE(dialog.findChild<QDoubleSpinBox *>(QStringLiteral("gamma"))->value(), 5.0);
    dialog.findChild<QSlider *>(QStringLiteral("saturationSlider"))->setValue(-40);
    QCOMPARE(dialog.findChild<QSpinBox *>(QStringLiteral("saturation"))->value(), -40);
    QCOMPARE(dialog.adjust().tones, (ImageTones{30, -20, 5.0, -40}));
    dialog.resize(900, 520);
    saveScreenshot(dialog, QStringLiteral("editimagedialog.png"));

    dialog.findChild<QPushButton *>(QStringLiteral("reset"))->click();
    QCOMPARE(dialog.adjust(), ImageAdjust{});
    QCOMPARE(brightnessSlider->value(), 0);
    QCOMPARE(rotation->value(), 0.0);

    // An edited image opens with its edits.
    ImageAdjust edited;
    edited.straighten = -2.5;
    edited.tones = {10, 5, 0.8, 25};
    EditImageDialog again(wideImage(), edited, 0.0);
    QCOMPARE(again.adjust(), edited);
    QCOMPARE(again.findChild<QSlider *>(QStringLiteral("brightnessSlider"))->value(), 10);
    QCOMPARE(again.findChild<QSlider *>(QStringLiteral("saturationSlider"))->value(), 25);
    QCOMPARE(again.findChild<QSlider *>(QStringLiteral("gammaSlider"))->value(), -14);
}

void TestCropEditor::dialogKeepsThePrintShape()
{
    // A 10 x 15 cm print of the 2:1 image: the crop starts at 3:2, landscape.
    EditImageDialog dialog(wideImage(), {}, 2.0 / 3.0);
    dialog.resize(700, 500);
    auto *keepShape = dialog.findChild<QCheckBox *>(QStringLiteral("keepShape"));
    QVERIFY(keepShape->isChecked());
    QVERIFY(qAbs(pixelAspect(dialog.adjust().crop, QSize(400, 200)) - 1.5) < kTolerance);

    // Turn the frame: a portrait print from the landscape image.
    dialog.findChild<QPushButton *>(QStringLiteral("turnFrame"))->click();
    QVERIFY(qAbs(pixelAspect(dialog.adjust().crop, QSize(400, 200)) - 2.0 / 3.0) < kTolerance);
    QVERIFY(qAbs(dialog.adjust().crop.height() - 1.0) < kTolerance);
    saveScreenshot(dialog, QStringLiteral("cropdialog.png"));

    // Without the shape, the crop is free and stays as it is.
    keepShape->setChecked(false);
    QCOMPARE(dialog.editor()->aspectRatio(), 0.0);
}

QTEST_MAIN(TestCropEditor)
#include "tst_cropeditor.moc"
