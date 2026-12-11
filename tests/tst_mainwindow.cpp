// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/mainwindow.h"
#include "core/units.h"

#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPainter>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>

namespace {

// A 4:3 photo stand-in: 1600 x 1200 px.
QString writeSamplePhoto(const QTemporaryDir &dir)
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

    const QString path = dir.filePath(QStringLiteral("photo.png"));
    return image.save(path) ? path : QString();
}

// Saves a screenshot when BB_TEST_ARTIFACTS names a folder.
void saveScreenshot(QWidget &window, const QString &name)
{
    const QString artifacts = qEnvironmentVariable("BB_TEST_ARTIFACTS");
    if (artifacts.isEmpty())
        return;
    QTest::qWait(20); // let pending layout requests settle first
    window.grab().save(QDir(artifacts).filePath(name));
}

template <typename T>
T *child(QObject &parent, const char *name)
{
    return parent.findChild<T *>(QString::fromLatin1(name));
}

} // namespace

class TestMainWindow : public QObject
{
    Q_OBJECT

private slots:
    void opensImageAndPlansPoster();
    void fitsPosterToSheets();
    void reportsUnreadableImage();
};

void TestMainWindow::opensImageAndPlansPoster()
{
    QTemporaryDir dir;
    const QString path = writeSamplePhoto(dir);
    QVERIFY(!path.isEmpty());

    bb::app::MainWindow window;
    window.resize(1100, 750);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QString error;
    QVERIFY2(window.openImage(path, &error), qPrintable(error));
    QVERIFY2(window.plan().isValid(), qPrintable(window.plan().error));
    // Default: 841 mm wide, 4:3, on A4 with 10 mm margins and overlap -> 5 x 3.
    QCOMPARE(window.plan().columns, 5);
    QCOMPARE(window.plan().rows, 3);
    QVERIFY(!window.grab().isNull());
    saveScreenshot(window, QStringLiteral("mainwindow.png"));
}

void TestMainWindow::fitsPosterToSheets()
{
    QTemporaryDir dir;
    const QString path = writeSamplePhoto(dir);
    QVERIFY(!path.isEmpty());

    bb::app::MainWindow window;
    window.resize(1100, 750);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.openImage(path));

    auto *sizeMode = child<QComboBox>(window, "sizeMode");
    auto *posterWidth = child<QDoubleSpinBox>(window, "posterWidth");
    auto *across = child<QSpinBox>(window, "sheetsAcross");
    auto *down = child<QSpinBox>(window, "sheetsDown");
    auto *summary = child<QLabel>(window, "summary");
    QVERIFY(sizeMode && posterWidth && across && down && summary);
    QVERIFY(posterWidth->isVisibleTo(&window));
    QVERIFY(!across->isVisibleTo(&window));

    // 560 mm across needs a fourth portrait column for the last 20 mm.
    posterWidth->setValue(560.0);
    QCOMPARE(window.plan().columns, 4);
    QVERIFY2(summary->text().contains(QStringLiteral("last column is only 20 mm")),
             qPrintable(summary->text()));
    saveScreenshot(window, QStringLiteral("mainwindow-thin-strip.png"));

    // Fit to 3 x 2: three portrait columns give 550 mm, the height (412.5 mm) fits two rows.
    sizeMode->setCurrentIndex(1);
    QVERIFY(!posterWidth->isVisibleTo(&window));
    QVERIFY(across->isVisibleTo(&window));
    across->setValue(3);
    down->setValue(2);
    const bb::core::PosterPlan &plan = window.plan();
    QVERIFY2(plan.isValid(), qPrintable(plan.error));
    QCOMPARE(plan.columns, 3);
    QCOMPARE(plan.rows, 2);
    QCOMPARE(bb::core::ptToMm(plan.posterSize.width()), 550.0);
    QVERIFY2(!summary->text().contains(QStringLiteral("only")), qPrintable(summary->text()));
    QCOMPARE(posterWidth->value(), 550.0);
    saveScreenshot(window, QStringLiteral("mainwindow-fit.png"));

    // Back to "Poster width": the fitted size stays.
    sizeMode->setCurrentIndex(0);
    QCOMPARE(window.plan().columns, 3);
    QCOMPARE(window.plan().rows, 2);
}

void TestMainWindow::reportsUnreadableImage()
{
    bb::app::MainWindow window;
    QString error;
    QVERIFY(!window.openImage(QStringLiteral("/nonexistent/photo.png"), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(window.plan().tiles.empty());
}

QTEST_MAIN(TestMainWindow)
#include "tst_mainwindow.moc"
