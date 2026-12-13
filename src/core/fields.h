// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/datatable.h"
#include "core/grid.h"
#include "core/layout.h"
#include "core/units.h"

#include <QRectF>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <Qt>

#include <memory>
#include <vector>

// Variable data: text fields on every piece of a layout (a card of a grid, the sheet of a
// photo), numbered pieces, and pieces made from the rows of a table.
namespace pk::core {

inline constexpr double kDefaultFieldSize = 12.0; // points

// A box of text on every piece. Its text may hold placeholders (fieldText()), so that each
// piece gets its own number or its row's values.
struct TextField
{
    QString text;
    // On the piece standing upright, in points from its top-left corner: it turns with a
    // picture turned to fit its cell.
    QRectF box{mmToPt(5.0), mmToPt(5.0), mmToPt(50.0), mmToPt(10.0)};
    QString family; // of the font, one installed on the system; empty for the default
    double size = kDefaultFieldSize; // in points: the largest, which `fit` may make smaller
    bool bold = false;
    bool italic = false;
    quint32 colour = 0x000000; // 0xRRGGBB
    Qt::Alignment alignment = Qt::AlignLeft | Qt::AlignVCenter; // in the box
    TextFit fit = TextFit::Shrink; // Shrink, Wrap or Clip

    bool operator==(const TextField &) const = default;
};

// How pieces are numbered: the first gets `start`, each next one `step` more.
struct Numbering
{
    int start = 1;
    int step = 1;
    int digits = 0; // at least this many, with zeros in front: 3 writes 7 as "007"

    bool operator==(const Numbering &) const = default;
};

// The fields every piece gets and how they read the pieces' data.
struct FieldSettings
{
    std::vector<TextField> fields;
    Numbering numbering;
    // The column of the data that names each row's picture file, relative to the data
    // file's folder; empty when every piece shows the same picture.
    QString pictureColumn;

    bool isOn() const { return !fields.empty(); }
    bool operator==(const FieldSettings &) const = default;
};

// Pieces made from the rows of a table, one for each row, as a layout gets them: the table,
// and each row's picture already read from its file.
struct PieceData
{
    std::shared_ptr<const DataTable> table; // none without data
    QString name; // of the data file, for summaries: "names.csv"
    // The pictures the rows name (FieldSettings::pictureColumn), each once. A layout calls
    // them by their index after the images it is given: images.size() + i.
    std::vector<GridImage> pictures;
    // For each row its picture in `pictures`, or -1 for the layout's own picture.
    std::vector<int> rowPictures;
    // The number of the first piece, counted from 0, for a job laid out in parts such as
    // a batch of photos, one sheet after another.
    int firstPiece = 0;

    bool hasTable() const { return table != nullptr; }
    int rowCount() const { return table ? table->rowCount() : 0; }
};

// The number of piece `piece` (from 0): numbering.start + piece × numbering.step, with at
// least `digits` digits, or numbering.digits when `digits` is negative.
QString pieceNumber(const Numbering &numbering, int piece, int digits = -1);

// The text of a field on piece `piece` (from 0), made from `row` of `table` (no row when the
// table is null or `row` is negative). In `text`, "{n}" stands for the piece's number
// (pieceNumber()), "{n:000}" for the number with at least as many digits as zeros, and
// "{Name}" for the row's value in the column "Name" (DataTable::columnIndex()); "{{" and "}}"
// write a brace. A placeholder of a column the table does not have, or of any column
// without a row, stays as written, so that a misspelt name shows on the print.
QString fieldText(const QString &text, const Numbering &numbering, int piece,
                  const DataTable *table, int row);

// The columns the placeholders of `text` name, each once, in order; not the number.
QStringList fieldColumns(const QString &text);
// Whether any field shows the piece's number.
bool usesNumber(const FieldSettings &fields);
// The columns the fields and the picture column name that `table` does not have, each
// once, in order.
QStringList missingColumns(const FieldSettings &fields, const DataTable &table);

// A rectangle on a piece standing upright, in points from its top-left corner, on the
// sheet, where the piece lies in `trim` turned `turns` quarters clockwise; and back.
QRectF pieceToSheet(const QRectF &box, const QRectF &trim, int turns);
QRectF sheetToPiece(const QRectF &rect, const QRectF &trim, int turns);

// A piece on a sheet as its fields see it: where it is cut, and how many quarters
// clockwise it lies turned from its picture standing upright.
struct PieceFrame
{
    QRectF trim;
    int turns = 0;
};

// The pieces of a front sheet, in the order of its placements, whose pictures are
// `images` (Placement::image): none on a back, which shows the other side of each piece.
std::vector<PieceFrame> pieceFrames(const Sheet &sheet, const std::vector<GridImage> &images);

// The images of a layout with data: `images` followed by the data's pictures.
std::vector<GridImage> layoutPictures(const std::vector<GridImage> &images,
                                      const PieceData &data);

// The fields of piece `piece` (from 0), made from `row` of `table`, added to `sheet` as
// PictureText over the piece in `frame`: each field's box turned with it and clipped to its
// trim. Fields whose text comes out empty are left out.
void addPieceFields(Sheet &sheet, const PieceFrame &frame, const FieldSettings &fields,
                    int piece, const DataTable *table, int row);

// Adds the fields to every piece of the layout's fronts (pieceFrames()), the pieces
// numbered in the order of the sheets and their placements from `firstPiece` on, without
// a row of data: a grid's cells as its copies make them, the sheets of photos.
void addFields(Layout &layout, const std::vector<GridImage> &images,
               const FieldSettings &fields, int firstPiece = 0);

} // namespace pk::core
