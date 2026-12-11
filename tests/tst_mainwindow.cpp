#include "app/mainwindow.h"

#include <QDir>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

class TestMainWindow : public QObject
{
    Q_OBJECT

private slots:
    void opensImageAndPlansPoster();
    void reportsUnreadableImage();
};

void TestMainWindow::opensImageAndPlansPoster()
{
    QTemporaryDir dir;
    QImage image(1600, 1200, QImage::Format_RGB32);
    {
        QPainter painter(&image);
        QLinearGradient gradient(0, 0, image.width(), image.height());
        gradient.setColorAt(0.0, QColor(0x1d, 0x4e, 0x89));
        gradient.setColorAt(1.0, QColor(0xf2, 0x9e, 0x4c));
        painter.fillRect(image.rect(), gradient);
        painter.setBrush(QColor(0xfa, 0xf3, 0xdd));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPoint(1050, 450), 260, 260);
    }
    const QString path = dir.filePath(QStringLiteral("photo.png"));
    QVERIFY(image.save(path));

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

    QTest::qWait(20); // let pending layout requests settle before the screenshot
    const QPixmap screenshot = window.grab();
    QVERIFY(!screenshot.isNull());
    if (const QString artifacts = qEnvironmentVariable("BB_TEST_ARTIFACTS"); !artifacts.isEmpty())
        QVERIFY(screenshot.save(QDir(artifacts).filePath(QStringLiteral("mainwindow.png"))));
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
