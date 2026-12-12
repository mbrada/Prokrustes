// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/application.h"

namespace bb::app {

QString applicationId()
{
    return QStringLiteral(BLEEDBUDDY_APP_ID);
}

QIcon applicationIcon()
{
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 64, 128, 256, 512})
        icon.addFile(QStringLiteral(":/bleedbuddy/icons/bleedbuddy-%1.png").arg(size),
                     QSize(size, size));
    return icon;
}

} // namespace bb::app
