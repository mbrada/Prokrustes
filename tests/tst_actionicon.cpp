// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/actionicon.h"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QPalette>
#include <QPixmap>
#include <QTest>

namespace {

QStringList iconNames()
{
    QStringList names;
    const QStringList files = QDir(QStringLiteral(":/bleedbuddy/icons/actions"))
                                  .entryList({QStringLiteral("*.svg")}, QDir::Files);
    for (const QString &file : files)
        names << QFileInfo(file).completeBaseName();
    return names;
}

// The colour of the most opaque pixel: the ink of a line drawing.
QColor inkOf(const QImage &image)
{
    QColor ink;
    int alpha = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor colour = image.pixelColor(x, y);
            if (colour.alpha() > alpha) {
                alpha = colour.alpha();
                ink = colour;
            }
        }
    }
    return ink;
}

bool hasPaint(const QImage &image)
{
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixelColor(x, y).alpha() > 0)
                return true;
        }
    }
    return false;
}

QPalette withInk(const QColor &ink)
{
    QPalette palette = QApplication::palette();
    palette.setColor(QPalette::WindowText, ink);
    return palette;
}

} // namespace

class TestActionIcon : public QObject
{
    Q_OBJECT

private slots:
    void everyIconDraws()
    {
        const QStringList names = iconNames();
        QVERIFY(names.size() >= 20);
        for (const QString &name : names) {
            const QIcon icon = bb::app::actionIcon(name);
            QVERIFY2(!icon.isNull(), qPrintable(name));
            for (const qreal scale : {1.0, 2.0}) {
                const QPixmap pixmap = icon.pixmap(QSize(24, 24), scale);
                QCOMPARE(pixmap.deviceIndependentSize(), QSizeF(24, 24));
                QCOMPARE(pixmap.size(), QSize(24, 24) * scale);
                QVERIFY2(hasPaint(pixmap.toImage()), qPrintable(name));
            }
        }
    }

    // The lines follow the palette, also when it changes after the first drawing.
    void inkFollowsThePalette()
    {
        const QPalette original = QApplication::palette();
        const QIcon icon = bb::app::actionIcon(QStringLiteral("next-sheet"));

        QApplication::setPalette(withInk(QColor(0x10, 0x20, 0x30)));
        QCOMPARE(inkOf(icon.pixmap(QSize(32, 32), 1.0).toImage()).rgb(), qRgb(0x10, 0x20, 0x30));

        QApplication::setPalette(withInk(QColor(0xf0, 0xe0, 0xd0)));
        QCOMPARE(inkOf(icon.pixmap(QSize(32, 32), 1.0).toImage()).rgb(), qRgb(0xf0, 0xe0, 0xd0));

        QApplication::setPalette(original);
    }

    // A disabled action loses its colours, the magenta warning triangle included.
    void disabledIsGrey()
    {
        const QIcon icon = bb::app::actionIcon(QStringLiteral("gamut-warning"));
        const QColor normal = inkOf(icon.pixmap(QSize(32, 32), 1.0).toImage());
        QCOMPARE(normal.rgb(), qRgb(0xff, 0x00, 0xff));
        const QImage disabled = icon.pixmap(QSize(32, 32), 1.0, QIcon::Disabled).toImage();
        QVERIFY(hasPaint(disabled));
        for (int y = 0; y < disabled.height(); ++y) {
            for (int x = 0; x < disabled.width(); ++x) {
                const QColor colour = disabled.pixelColor(x, y);
                if (colour.alpha() > 0)
                    QVERIFY(colour.hsvSaturation() < 40);
            }
        }
    }
};

QTEST_MAIN(TestActionIcon)
#include "tst_actionicon.moc"
