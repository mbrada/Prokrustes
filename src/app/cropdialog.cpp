// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/cropdialog.h"

#include "app/cropeditor.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace bb::app {

CropDialog::CropDialog(const QImage &image, const core::ImageAdjust &adjust, double frameAspect,
                       QWidget *parent)
    : QDialog(parent)
    , m_image(image)
    , m_quarterTurns(core::normalizedTurns(adjust.quarterTurns))
    , m_frameAspect(frameAspect)
{
    setWindowTitle(tr("Crop and Rotate"));

    m_editor = new CropEditor;
    m_editor->setImage(m_image, m_quarterTurns);
    m_editor->setCrop(adjust.crop);

    // The print frame starts the way up the current crop is.
    const QSizeF picture = core::adjustedSize(QSizeF(m_image.size()), adjust);
    m_portraitFrame = picture.height() > picture.width();

    auto *rotateLeft = new QPushButton(QIcon::fromTheme(QIcon::ThemeIcon::ObjectRotateLeft),
                                       tr("Rotate &Left"));
    rotateLeft->setObjectName(QStringLiteral("rotateLeft"));
    auto *rotateRight = new QPushButton(QIcon::fromTheme(QIcon::ThemeIcon::ObjectRotateRight),
                                        tr("Rotate &Right"));
    rotateRight->setObjectName(QStringLiteral("rotateRight"));
    m_keepShape = new QCheckBox(tr("&Keep the shape of the print"));
    m_keepShape->setObjectName(QStringLiteral("keepShape"));
    m_keepShape->setEnabled(m_frameAspect > 0.0);
    m_keepShape->setChecked(m_frameAspect > 0.0);
    m_keepShape->setToolTip(tr("The layout cuts the picture to the shape of the print; "
                               "cropping to that shape here decides what is cut."));
    m_turnFrame = new QPushButton(tr("&Turn Frame"));
    m_turnFrame->setObjectName(QStringLiteral("turnFrame"));
    m_turnFrame->setToolTip(tr("Switch the print between portrait and landscape."));
    auto *reset = new QPushButton(tr("Re&set"));
    reset->setObjectName(QStringLiteral("reset"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

    auto *tools = new QHBoxLayout;
    tools->addWidget(rotateLeft);
    tools->addWidget(rotateRight);
    tools->addSpacing(12);
    tools->addWidget(m_keepShape);
    tools->addWidget(m_turnFrame);
    tools->addStretch();
    tools->addWidget(reset);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_editor, 1);
    layout->addLayout(tools);
    layout->addWidget(buttons);

    connect(rotateLeft, &QPushButton::clicked, this, [this] { turnImage(-1); });
    connect(rotateRight, &QPushButton::clicked, this, [this] { turnImage(1); });
    connect(m_keepShape, &QCheckBox::toggled, this, &CropDialog::updateShape);
    connect(m_turnFrame, &QPushButton::clicked, this, [this] {
        m_portraitFrame = !m_portraitFrame;
        // Start from the whole image, so the turned frame can grow to its full size.
        m_editor->setCrop(QRectF(0.0, 0.0, 1.0, 1.0));
        updateShape();
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        m_editor->setCrop(QRectF(0.0, 0.0, 1.0, 1.0));
        updateShape();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateShape();
}

core::ImageAdjust CropDialog::adjust() const
{
    return {m_quarterTurns, m_editor->crop()};
}

void CropDialog::turnImage(int turns)
{
    const core::ImageAdjust turned = core::turned(adjust(), turns);
    m_quarterTurns = turned.quarterTurns;
    m_editor->setImage(m_image, m_quarterTurns);
    m_editor->setCrop(turned.crop);
    // The picture turned, and the print frame turns with it.
    if (turns % 2)
        m_portraitFrame = !m_portraitFrame;
    updateShape();
}

void CropDialog::updateShape()
{
    const bool keep = m_keepShape->isChecked() && m_frameAspect > 0.0;
    m_turnFrame->setEnabled(keep);
    if (!keep) {
        m_editor->setAspectRatio(0.0);
        return;
    }
    const double wide = std::max(m_frameAspect, 1.0 / m_frameAspect);
    m_editor->setAspectRatio(m_portraitFrame ? 1.0 / wide : wide);
}

} // namespace bb::app
