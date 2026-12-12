// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/actionicon.h"

#include <QApplication>
#include <QFile>
#include <QIconEngine>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPixmapCache>
#include <QStyle>
#include <QStyleOption>
#include <QSvgRenderer>

#include <algorithm>

namespace bb::app {

namespace {

// Renders the SVG whenever a size, mode or palette is new, with currentColor in the
// text colour of the palette at that moment; QPixmapCache keeps the results.
class ActionIconEngine final : public QIconEngine
{
public:
    explicit ActionIconEngine(const QString &name)
        : m_name(name)
    {
        QFile file(QStringLiteral(":/bleedbuddy/icons/actions/%1.svg").arg(name));
        if (file.open(QIODevice::ReadOnly))
            m_svg = file.readAll();
        Q_ASSERT_X(!m_svg.isEmpty(), "actionIcon", "no such icon in icons/actions");
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        const int side = std::min(rect.width(), rect.height());
        const QRect square(rect.x() + (rect.width() - side) / 2,
                           rect.y() + (rect.height() - side) / 2, side, side);
        const qreal scale = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        painter->drawPixmap(square, scaledPixmap(square.size(), mode, state, scale));
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }

    // size is in device-independent pixels; the pixmap is square and has scale as its
    // device pixel ratio.
    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State /*state*/,
                         qreal scale) override
    {
        const int side = qRound(std::min(size.width(), size.height()) * scale);
        if (m_svg.isEmpty() || side <= 0)
            return {};
        const QPalette palette = QGuiApplication::palette();
        const QString key = QStringLiteral("bb-action-icon:%1:%2:%3:%4")
                                .arg(m_name)
                                .arg(palette.cacheKey())
                                .arg(static_cast<int>(mode))
                                .arg(side);
        QPixmap result;
        if (QPixmapCache::find(key, &result)) {
            result.setDevicePixelRatio(scale);
            return result;
        }

        // A selected item of a view stands on the highlight; everything else, a menu
        // item under the mouse included, on the window or button colour.
        const QColor ink = palette.color(QPalette::Active, mode == QIcon::Selected
                                                               ? QPalette::HighlightedText
                                                               : QPalette::WindowText);
        QByteArray svg = m_svg;
        svg.replace("currentColor", ink.name(QColor::HexRgb).toLatin1());
        QSvgRenderer renderer(svg);
        QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter, QRectF(0, 0, side, side));
        painter.end();
        result = QPixmap::fromImage(image);

        // Greyed the way the style greys every other icon.
        if (mode == QIcon::Disabled && qobject_cast<QApplication *>(QCoreApplication::instance())) {
            QStyleOption option;
            option.palette = palette;
            result = QApplication::style()->generatedIconPixmap(QIcon::Disabled, result, &option);
        }
        QPixmapCache::insert(key, result);
        result.setDevicePixelRatio(scale);
        return result;
    }

    QIconEngine *clone() const override { return new ActionIconEngine(*this); }
    QString key() const override { return QStringLiteral("BleedBuddyActionIcon"); }
    QString iconName() override { return m_name; }
    bool isNull() override { return m_svg.isEmpty(); }

private:
    ActionIconEngine(const ActionIconEngine &) = default;

    QString m_name;
    QByteArray m_svg;
};

} // namespace

QIcon actionIcon(const QString &name)
{
    return QIcon(new ActionIconEngine(name));
}

} // namespace bb::app
