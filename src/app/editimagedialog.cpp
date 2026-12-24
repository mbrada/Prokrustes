// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/editimagedialog.h"

#include "app/actionicon.h"
#include "app/cropeditor.h"
#include "render/sheet_renderer.h"
#include "render/tones.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace pk::app {
namespace {

const QRectF kWholeImage(0.0, 0.0, 1.0, 1.0);

// Sliders are this wide at least, so that a step of one is still a small move.
constexpr int kSliderWidth = 160;

QSpinBox *toneBox(const QString &name)
{
    auto *box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(-core::kMaxToneChange, core::kMaxToneChange);
    return box;
}

// A slider that moves with `box`, for the same value.
QSlider *sliderFor(QSpinBox *box)
{
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setObjectName(box->objectName() + QStringLiteral("Slider"));
    slider->setRange(box->minimum(), box->maximum());
    slider->setMinimumWidth(kSliderWidth);
    QObject::connect(slider, &QSlider::valueChanged, box, &QSpinBox::setValue);
    QObject::connect(box, &QSpinBox::valueChanged, slider, &QSlider::setValue);
    return slider;
}

// The gamma slider runs from -100 to 100 for kMinGamma (1 / kMaxGamma) to kMaxGamma, with
// 1 in the middle.
int gammaPosition(double gamma)
{
    return qRound(100.0 * std::log(gamma) / std::log(core::kMaxGamma));
}

double gammaAt(int position)
{
    return std::pow(core::kMaxGamma, position / 100.0);
}

} // namespace

EditImageDialog::EditImageDialog(const QImage &image, const core::ImageAdjust &adjust,
                                 double frameAspect, QWidget *parent)
    : QDialog(parent)
    , m_image(image)
    , m_frameAspect(frameAspect)
{
    setWindowTitle(tr("Edit Image"));

    m_editor = new CropEditor;

    // The print frame starts the way up the current crop is.
    const QSizeF picture = core::adjustedSize(QSizeF(m_image.size()), adjust);
    m_portraitFrame = picture.height() > picture.width();

    auto *rotateLeft =
        new QPushButton(actionIcon(QStringLiteral("rotate-left")), tr("Rotate &Left"));
    rotateLeft->setObjectName(QStringLiteral("rotateLeft"));
    auto *rotateRight =
        new QPushButton(actionIcon(QStringLiteral("rotate-right")), tr("Rotate &Right"));
    rotateRight->setObjectName(QStringLiteral("rotateRight"));
    m_rotation = new QDoubleSpinBox;
    m_rotation->setObjectName(QStringLiteral("rotation"));
    m_rotation->setRange(-179.9, 180.0);
    m_rotation->setDecimals(1);
    m_rotation->setSingleStep(0.1);
    m_rotation->setWrapping(true);
    m_rotation->setSuffix(QStringLiteral("°"));
    m_rotation->setToolTip(tr("Clockwise degrees. Beyond quarter turns, the picture turns up "
                              "to 45 degrees either way to straighten it, and is cut to the "
                              "largest rectangle of its shape, so no corner stays empty."));
    auto *mirrorHorizontally = new QPushButton(actionIcon(QStringLiteral("mirror-horizontally")),
                                               tr("Mirror &Horizontally"));
    mirrorHorizontally->setObjectName(QStringLiteral("mirrorHorizontally"));
    mirrorHorizontally->setToolTip(tr("Swap left and right"));
    auto *mirrorVertically = new QPushButton(actionIcon(QStringLiteral("mirror-vertically")),
                                             tr("Mirror &Vertically"));
    mirrorVertically->setObjectName(QStringLiteral("mirrorVertically"));
    mirrorVertically->setToolTip(tr("Swap top and bottom"));
    auto *rotationGroup = new QGroupBox(tr("Rotation and mirroring"));
    auto *turns = new QGridLayout;
    turns->addWidget(rotateLeft, 0, 0);
    turns->addWidget(rotateRight, 0, 1);
    turns->addWidget(mirrorHorizontally, 1, 0);
    turns->addWidget(mirrorVertically, 1, 1);
    auto *rotationForm = new QFormLayout;
    rotationForm->addRow(tr("&Angle:"), m_rotation);
    auto *rotationLayout = new QVBoxLayout(rotationGroup);
    rotationLayout->addLayout(turns);
    rotationLayout->addLayout(rotationForm);

    m_keepShape = new QCheckBox(tr("&Keep the shape of the print"));
    m_keepShape->setObjectName(QStringLiteral("keepShape"));
    m_keepShape->setEnabled(m_frameAspect > 0.0);
    m_keepShape->setChecked(m_frameAspect > 0.0);
    m_keepShape->setToolTip(tr("The layout cuts the picture to the shape of the print; "
                               "cropping to that shape here decides what is cut."));
    m_turnFrame = new QPushButton(tr("&Turn Frame"));
    m_turnFrame->setObjectName(QStringLiteral("turnFrame"));
    m_turnFrame->setToolTip(tr("Switch the print between portrait and landscape."));
    auto *cropGroup = new QGroupBox(tr("Crop"));
    auto *cropLayout = new QVBoxLayout(cropGroup);
    cropLayout->addWidget(m_keepShape);
    cropLayout->addWidget(m_turnFrame, 0, Qt::AlignLeft);

    m_brightness = toneBox(QStringLiteral("brightness"));
    m_contrast = toneBox(QStringLiteral("contrast"));
    m_gamma = new QDoubleSpinBox;
    m_gamma->setObjectName(QStringLiteral("gamma"));
    m_gamma->setRange(core::kMinGamma, core::kMaxGamma);
    m_gamma->setDecimals(2);
    m_gamma->setSingleStep(0.05);
    m_gamma->setToolTip(tr("Above 1 lightens the middle tones, below 1 darkens them; black "
                           "and white stay."));
    m_gammaSlider = new QSlider(Qt::Horizontal);
    m_gammaSlider->setObjectName(QStringLiteral("gammaSlider"));
    m_gammaSlider->setRange(-100, 100);
    m_gammaSlider->setMinimumWidth(kSliderWidth);
    m_saturation = toneBox(QStringLiteral("saturation"));
    m_saturation->setToolTip(tr("Below 0 fades the colours towards grey, down to black and "
                                "white at -100; above 0 makes them stronger, twice as strong "
                                "at 100."));
    auto *tonesGroup = new QGroupBox(tr("Tones"));
    auto *tonesLayout = new QGridLayout(tonesGroup);
    const auto addTone = [tonesLayout](const QString &text, QSlider *slider, QWidget *box) {
        auto *label = new QLabel(text);
        label->setBuddy(box);
        const int row = tonesLayout->rowCount();
        tonesLayout->addWidget(label, row, 0);
        tonesLayout->addWidget(slider, row, 1);
        tonesLayout->addWidget(box, row, 2);
    };
    addTone(tr("&Brightness:"), sliderFor(m_brightness), m_brightness);
    addTone(tr("&Contrast:"), sliderFor(m_contrast), m_contrast);
    addTone(tr("&Gamma:"), m_gammaSlider, m_gamma);
    addTone(tr("Sat&uration:"), sliderFor(m_saturation), m_saturation);

    auto *reset = new QPushButton(tr("Re&set"));
    reset->setObjectName(QStringLiteral("reset"));
    reset->setToolTip(tr("Back to the image as it is in the file."));

    auto *tools = new QVBoxLayout;
    tools->addWidget(rotationGroup);
    tools->addWidget(cropGroup);
    tools->addWidget(tonesGroup);
    tools->addStretch();
    tools->addWidget(reset, 0, Qt::AlignRight);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

    auto *main = new QHBoxLayout;
    main->addWidget(m_editor, 1);
    main->addLayout(tools);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(main, 1);
    layout->addWidget(buttons);

    setAdjust(adjust);

    connect(rotateLeft, &QPushButton::clicked, this, [this] { turnImage(-1); });
    connect(rotateRight, &QPushButton::clicked, this, [this] { turnImage(1); });
    connect(mirrorHorizontally, &QPushButton::clicked, this,
            [this] { mirrorImage(Qt::Horizontal); });
    connect(mirrorVertically, &QPushButton::clicked, this,
            [this] { mirrorImage(Qt::Vertical); });
    connect(m_rotation, &QDoubleSpinBox::valueChanged, this, &EditImageDialog::rotateTo);
    connect(m_keepShape, &QCheckBox::toggled, this, &EditImageDialog::updateShape);
    connect(m_turnFrame, &QPushButton::clicked, this, [this] {
        m_portraitFrame = !m_portraitFrame;
        // Start from the whole image, so the turned frame can grow to its full size.
        m_editor->setCrop(kWholeImage);
        updateShape();
    });
    for (QSpinBox *box : {m_brightness, m_contrast, m_saturation})
        connect(box, &QSpinBox::valueChanged, this, [this] { updatePicture(false); });
    connect(m_gammaSlider, &QSlider::valueChanged, this, [this](int position) {
        const QSignalBlocker blocker(m_gamma);
        m_gamma->setValue(gammaAt(position));
        updatePicture(false);
    });
    connect(m_gamma, &QDoubleSpinBox::valueChanged, this, [this](double gamma) {
        const QSignalBlocker blocker(m_gammaSlider);
        m_gammaSlider->setValue(gammaPosition(gamma));
        updatePicture(false);
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        m_portraitFrame = m_image.height() > m_image.width();
        setAdjust({});
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

core::ImageAdjust EditImageDialog::adjust() const
{
    return {m_quarterTurns, m_editor->crop(), m_straighten, tones(), m_mirror};
}

core::ImageTones EditImageDialog::tones() const
{
    return {m_brightness->value(), m_contrast->value(), m_gamma->value(), m_saturation->value()};
}

void EditImageDialog::setAdjust(const core::ImageAdjust &adjust)
{
    m_quarterTurns = core::normalizedTurns(adjust.quarterTurns);
    m_straighten = adjust.straighten;
    m_mirror = adjust.mirror;
    {
        // The picture is drawn once, below.
        const QSignalBlocker rotation(m_rotation);
        const QSignalBlocker brightness(m_brightness);
        const QSignalBlocker contrast(m_contrast);
        const QSignalBlocker gamma(m_gamma);
        const QSignalBlocker gammaSlider(m_gammaSlider);
        const QSignalBlocker saturation(m_saturation);
        m_rotation->setValue(core::rotationDegrees(adjust));
        m_brightness->setValue(adjust.tones.brightness);
        m_contrast->setValue(adjust.tones.contrast);
        m_gamma->setValue(adjust.tones.gamma);
        m_gammaSlider->setValue(gammaPosition(adjust.tones.gamma));
        m_saturation->setValue(adjust.tones.saturation);
    }
    // The blocked spin boxes did not move their sliders.
    for (QSpinBox *box : {m_brightness, m_contrast, m_saturation}) {
        auto *slider = findChild<QSlider *>(box->objectName() + QStringLiteral("Slider"));
        const QSignalBlocker blocker(slider);
        slider->setValue(box->value());
    }
    updatePicture(true);
    m_editor->setCrop(adjust.crop);
    updateShape();
}

void EditImageDialog::turnImage(int turns)
{
    m_rotation->setValue(core::rotationDegrees(core::turned(adjust(), turns)));
}

void EditImageDialog::rotateTo(double degrees)
{
    const core::ImageAdjust rotated = core::rotatedTo(adjust(), degrees);
    // The picture turned, and the print frame turns with it.
    if ((rotated.quarterTurns - m_quarterTurns) % 2)
        m_portraitFrame = !m_portraitFrame;
    const bool straighten = rotated.straighten != m_straighten;
    m_quarterTurns = rotated.quarterTurns;
    m_straighten = rotated.straighten;
    updatePicture(straighten);
    m_editor->setCrop(rotated.crop);
    updateShape();
}

void EditImageDialog::mirrorImage(Qt::Orientation direction)
{
    // The angle changes its sign with the picture, so every control follows.
    setAdjust(core::mirrored(adjust(), direction));
}

void EditImageDialog::updatePicture(bool straighten)
{
    if (straighten || m_straightened.isNull())
        m_straightened = render::straightenedImage(m_image, m_straighten);
    m_editor->setImage(render::withTones(m_straightened, tones()), m_quarterTurns,
                       m_mirror);
}

void EditImageDialog::updateShape()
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

} // namespace pk::app
