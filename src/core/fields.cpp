// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/fields.h"

#include "core/adjust.h"
#include "core/text.h"

#include <QLatin1StringView>

#include <algorithm>
#include <cstdlib>

namespace pk::core {
namespace {

// The placeholder that stands for the piece's number.
constexpr QLatin1StringView kNumber("n");

// A placeholder in a field's text: what it says between its braces, and where it ends.
struct Placeholder
{
    QStringView name;  // "Name", "n"
    QStringView shape; // after a colon: "000" in "{n:000}"; empty without
};

// Calls `literal` for the text between placeholders, a brace for "{{" and "}}", and
// `placeholder` for each placeholder, in order.
template <typename Literal, typename Found>
void scan(QStringView text, Literal literal, Found placeholder)
{
    qsizetype i = 0;
    while (i < text.size()) {
        const QChar c = text[i];
        if ((c == u'{' || c == u'}') && i + 1 < text.size() && text[i + 1] == c) {
            literal(text.sliced(i, 1));
            i += 2;
            continue;
        }
        if (c == u'{') {
            const qsizetype end = text.indexOf(u'}', i + 1);
            const qsizetype nested = text.indexOf(u'{', i + 1);
            if (end > i && (nested < 0 || nested > end)) {
                const QStringView inside = text.sliced(i + 1, end - i - 1);
                const qsizetype colon = inside.indexOf(u':');
                const Placeholder found{colon < 0 ? inside : inside.first(colon),
                                        colon < 0 ? QStringView() : inside.sliced(colon + 1)};
                placeholder(found, text.sliced(i, end - i + 1));
                i = end + 1;
                continue;
            }
        }
        literal(text.sliced(i, 1));
        ++i;
    }
}

// The digits a number shape such as "000" asks for; -1 for a shape that is none.
int shapeDigits(QStringView shape)
{
    if (shape.isEmpty() || shape.size() > 9)
        return -1;
    return std::all_of(shape.begin(), shape.end(), [](QChar c) { return c == u'0'; })
               ? static_cast<int>(shape.size())
               : -1;
}

bool isNumber(const Placeholder &placeholder)
{
    return placeholder.name == kNumber
           && (placeholder.shape.isNull() || shapeDigits(placeholder.shape) > 0);
}

void appendOnce(QStringList &list, const QString &value)
{
    if (!list.contains(value))
        list << value;
}

} // namespace

QString pieceNumber(const Numbering &numbering, int piece, int digits)
{
    const qint64 number =
        static_cast<qint64>(numbering.start) + static_cast<qint64>(piece) * numbering.step;
    const int width = std::max(digits < 0 ? numbering.digits : digits, 0);
    const QString magnitude =
        QStringLiteral("%1").arg(std::abs(number), width, 10, QLatin1Char('0'));
    return number < 0 ? u'-' + magnitude : magnitude;
}

QString fieldText(const QString &text, const Numbering &numbering, int piece,
                  const DataTable *table, int row)
{
    QString result;
    result.reserve(text.size());
    scan(
        text, [&result](QStringView literal) { result += literal; },
        [&](const Placeholder &placeholder, QStringView written) {
            if (isNumber(placeholder)) {
                result += pieceNumber(numbering, piece, placeholder.shape.isNull()
                                                            ? -1
                                                            : shapeDigits(placeholder.shape));
                return;
            }
            const int column =
                table && row >= 0 && placeholder.shape.isNull()
                    ? table->columnIndex(placeholder.name)
                    : -1;
            if (column >= 0)
                result += table->value(row, column);
            else
                result += written;
        });
    return result;
}

QStringList fieldColumns(const QString &text)
{
    QStringList columns;
    scan(
        text, [](QStringView) {},
        [&columns](const Placeholder &placeholder, QStringView) {
            if (!isNumber(placeholder) && placeholder.shape.isNull()
                && !placeholder.name.trimmed().isEmpty()) {
                appendOnce(columns, placeholder.name.trimmed().toString());
            }
        });
    return columns;
}

bool usesNumber(const FieldSettings &fields)
{
    for (const TextField &field : fields.fields) {
        bool found = false;
        scan(
            field.text, [](QStringView) {},
            [&found](const Placeholder &placeholder, QStringView) {
                found = found || isNumber(placeholder);
            });
        if (found)
            return true;
    }
    return false;
}

QStringList missingColumns(const FieldSettings &fields, const DataTable &table)
{
    QStringList missing;
    for (const TextField &field : fields.fields) {
        for (const QString &column : fieldColumns(field.text)) {
            if (table.columnIndex(column) < 0)
                appendOnce(missing, column);
        }
    }
    const QString picture = fields.pictureColumn.trimmed();
    if (!picture.isEmpty() && table.columnIndex(picture) < 0)
        appendOnce(missing, picture);
    return missing;
}

QRectF pieceToSheet(const QRectF &box, const QRectF &trim, int turns)
{
    return QRectF(uprightToSheet(box.topLeft(), trim, turns),
                  uprightToSheet(box.bottomRight(), trim, turns))
        .normalized();
}

QRectF sheetToPiece(const QRectF &rect, const QRectF &trim, int turns)
{
    // Back is the other way round: the trim, taken as standing upright, turned the other
    // way into the piece standing upright.
    const QRectF upright(QPointF(), turnedSize(trim.size(), turns));
    return pieceToSheet(rect.translated(-trim.topLeft()), upright, -turns);
}

std::vector<PieceFrame> pieceFrames(const Sheet &sheet, const std::vector<GridImage> &images)
{
    std::vector<PieceFrame> frames;
    if (sheet.back)
        return frames;
    for (const Placement &placement : sheet.placements) {
        const int own = placement.image >= 0 && placement.image < static_cast<int>(images.size())
                            ? images[static_cast<size_t>(placement.image)].adjust.quarterTurns
                            : 0;
        frames.push_back({placement.trim, normalizedTurns(placement.quarterTurns - own)});
    }
    return frames;
}

std::vector<GridImage> layoutPictures(const std::vector<GridImage> &images,
                                      const PieceData &data)
{
    std::vector<GridImage> all = images;
    all.insert(all.end(), data.pictures.begin(), data.pictures.end());
    return all;
}

void addPieceFields(Sheet &sheet, const PieceFrame &frame, const FieldSettings &fields,
                    int piece, const DataTable *table, int row)
{
    for (const TextField &field : fields.fields) {
        const QString text = fieldText(field.text, fields.numbering, piece, table, row);
        if (text.trimmed().isEmpty() || field.box.isEmpty())
            continue;
        PictureText item;
        item.text = text;
        item.centre = pieceToSheet(field.box, frame.trim, frame.turns).center();
        item.size = field.box.size();
        item.angle = 90.0 * frame.turns;
        item.alignment = field.alignment;
        item.fontSize = field.size;
        item.fit = field.fit;
        item.colour = field.colour & 0xffffffU;
        item.bold = field.bold;
        item.italic = field.italic;
        item.family = field.family;
        item.clip = frame.trim;
        sheet.texts.push_back(std::move(item));
    }
}

void addFields(Layout &layout, const std::vector<GridImage> &images,
               const FieldSettings &fields, int firstPiece)
{
    if (!fields.isOn())
        return;
    int piece = firstPiece;
    for (Sheet &sheet : layout.sheets) {
        for (const PieceFrame &frame : pieceFrames(sheet, images))
            addPieceFields(sheet, frame, fields, piece++, nullptr, -1);
    }
}

} // namespace pk::core
