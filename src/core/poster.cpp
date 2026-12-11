#include "core/poster.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>

namespace bb::core {
namespace {

// Tolerance for lengths coming out of unit conversions (0.001 pt is ~0.35 µm).
constexpr double kEpsilon = 1e-3;

QString tr(const char *text)
{
    return QCoreApplication::translate("bb::core::PosterPlan", text);
}

// Sheets needed along one axis. Each sheet shows `content`; neighbours share
// `overlap`, so every sheet after the first adds `content - overlap`.
double sheetsAlong(double length, double content, double overlap)
{
    if (length <= content + kEpsilon)
        return 1.0;
    return 1.0 + std::ceil((length - content - kEpsilon) / (content - overlap));
}

PosterPlan planFor(const PosterSpec &spec, Orientation orientation, QSizeF portraitPaper)
{
    PosterPlan plan;
    plan.orientation = orientation;
    plan.sheetSize =
        orientation == Orientation::Portrait ? portraitPaper : portraitPaper.transposed();
    plan.margins = spec.margins;
    plan.overlap = spec.overlap;
    plan.posterSize = spec.posterSize;

    const double contentWidth =
        plan.sheetSize.width() - spec.margins.left() - spec.margins.right();
    const double contentHeight =
        plan.sheetSize.height() - spec.margins.top() - spec.margins.bottom();
    if (contentWidth <= kEpsilon || contentHeight <= kEpsilon) {
        plan.error = tr("The margins leave no room for the image on the sheet.");
        return plan;
    }

    const QSizeF poster = spec.posterSize;
    const bool splitsHorizontally = poster.width() > contentWidth + kEpsilon;
    const bool splitsVertically = poster.height() > contentHeight + kEpsilon;
    if ((splitsHorizontally && spec.overlap >= contentWidth - kEpsilon)
        || (splitsVertically && spec.overlap >= contentHeight - kEpsilon)) {
        plan.error = tr("The overlap must be smaller than the printable area of a sheet.");
        return plan;
    }

    const double columns = sheetsAlong(poster.width(), contentWidth, spec.overlap);
    const double rows = sheetsAlong(poster.height(), contentHeight, spec.overlap);
    if (columns * rows > kMaxPosterSheets) {
        plan.error = tr("The poster would need more than %1 sheets.").arg(kMaxPosterSheets);
        return plan;
    }
    plan.columns = static_cast<int>(columns);
    plan.rows = static_cast<int>(rows);

    const double stepX = contentWidth - spec.overlap;
    const double stepY = contentHeight - spec.overlap;
    const QPointF contentOrigin(spec.margins.left(), spec.margins.top());
    plan.tiles.reserve(static_cast<size_t>(plan.columns * plan.rows));
    for (int row = 0; row < plan.rows; ++row) {
        for (int column = 0; column < plan.columns; ++column) {
            const double x = column * stepX;
            const double y = row * stepY;
            const QRectF source(x, y, std::min(contentWidth, poster.width() - x),
                                std::min(contentHeight, poster.height() - y));
            plan.tiles.push_back({row, column, source, QRectF(contentOrigin, source.size())});
        }
    }
    return plan;
}

QString validate(const PosterSpec &spec)
{
    if (!(spec.posterSize.width() > 0.0 && spec.posterSize.height() > 0.0))
        return tr("The poster size must be positive.");
    if (!(spec.paperSize.width() > 0.0 && spec.paperSize.height() > 0.0))
        return tr("The paper size must be positive.");
    const QMarginsF &m = spec.margins;
    if (m.left() < 0.0 || m.top() < 0.0 || m.right() < 0.0 || m.bottom() < 0.0)
        return tr("Margins cannot be negative.");
    if (spec.overlap < 0.0)
        return tr("The overlap cannot be negative.");
    return {};
}

} // namespace

PosterPlan planPoster(const PosterSpec &spec)
{
    if (QString error = validate(spec); !error.isEmpty()) {
        PosterPlan plan;
        plan.error = std::move(error);
        return plan;
    }

    const QSizeF paper = spec.paperSize;
    const QSizeF portrait(std::min(paper.width(), paper.height()),
                          std::max(paper.width(), paper.height()));

    switch (spec.orientation) {
    case OrientationMode::Portrait:
        return planFor(spec, Orientation::Portrait, portrait);
    case OrientationMode::Landscape:
        return planFor(spec, Orientation::Landscape, portrait);
    case OrientationMode::Auto:
        break;
    }

    PosterPlan portraitPlan = planFor(spec, Orientation::Portrait, portrait);
    PosterPlan landscapePlan = planFor(spec, Orientation::Landscape, portrait);
    if (!portraitPlan.isValid())
        return landscapePlan.isValid() ? landscapePlan : portraitPlan;
    if (!landscapePlan.isValid())
        return portraitPlan;
    return landscapePlan.sheetCount() < portraitPlan.sheetCount() ? landscapePlan : portraitPlan;
}

QString tileLabel(int row, int column)
{
    QString letters;
    for (int n = row + 1; n > 0; n = (n - 1) / 26)
        letters.prepend(QChar(char16_t(u'A' + (n - 1) % 26)));
    return letters + QString::number(column + 1);
}

} // namespace bb::core
