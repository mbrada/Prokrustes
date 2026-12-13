// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/adjust.h"
#include "core/ink.h"
#include "core/preset.h"
#include "render/colour.h"

#include <QMarginsF>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>
#include <vector>

class QPagedPaintDevice;

namespace pk::batch {

// An image of a batch: a file and the rotation, crop and tones it gets.
struct BatchImage
{
    QString path; // a page of a PDF as "poster.pdf#page=2" (render::splitSource())
    core::ImageAdjust adjust;
};

enum class BatchOutput {
    PdfFiles,    // a PDF for each image, in a folder; a grid, contact sheet or booklet one
    CombinedPdf, // every sheet in one PDF
    Printer,
};

inline constexpr char kDefaultNameTemplate[] = "{name}-{mode}.pdf";

// An image as a layout of `preset` sees it, read from its file: its size (invalid, with
// `error` set, when the file cannot be read), its adjustment, its name, whether it is a
// drawing and whether `output` keeps that as vectors (render::keepsVectors(); a PDF output
// is in the preset's colours) and, when the preset's captions show it, the day it was
// taken. The same for batches and the command line.
core::GridImage layoutImage(const core::LayoutPreset &preset, const BatchImage &image,
                            QString *error = nullptr, BatchOutput output = BatchOutput::PdfFiles);

// The ink maps (core/ink.h) of the pictures at `paths`, each with its tones from `tones`
// (none beyond them), for a CMYK PDF of `profile`: each read small
// (render::loadInkSample()) and measured when it goes into the PDF unchanged, an empty map
// for any other. The same for batches and the command line.
std::vector<core::InkMap> inkMaps(const QStringList &paths,
                                  const std::vector<core::ImageTones> &tones,
                                  const render::OutputProfile &profile);

// The name of the folder the picture at `path` is in: a contact sheet's title, and the name
// of the files of a layout of several pictures.
QString folderName(const QString &path);

// Images and one preset, and where the sheets go.
struct BatchSpec
{
    core::LayoutPreset preset;
    std::vector<BatchImage> images;
    BatchOutput output = BatchOutput::PdfFiles;
    QString target; // the folder for PdfFiles, the file for CombinedPdf
    QString nameTemplate = QString::fromLatin1(kDefaultNameTemplate); // for PdfFiles
    // For Printer: what the printer cannot print on, for the paper upright; each layout keeps
    // clear of it the way its sheets lie (core::printerLayout()).
    std::optional<QMarginsF> printerMargins;
    // A CSV file whose rows are the pieces of photos and grids, one document of them all
    // (batch/data.h); empty for none.
    QString dataPath;
};

// The file name of an output of BatchOutput::PdfFiles. In the template, {name} is `name`
// (documentBaseName(): the image's file name without its suffix and with a PDF page's
// number after a dash, or for a grid or a contact sheet of several images the folder's or
// the PDF's they are pages of),
// {folder} the name of the image's folder, {mode} the preset's mode
// ("poster"), {preset} the preset's key ("a4-poster-3x3"), or the mode when it has no
// name, and {n} `number` padded with zeros to the width of `count`. Characters that do
// not belong in a file name become '_', and ".pdf" is added when it is missing.
QString outputName(const QString &nameTemplate, const QString &name, const QString &folder,
                   const core::LayoutPreset &preset, int number, int count);

// What a document of the pictures at `paths` laid out in `mode` is named after: for pieces
// made from the rows of the data file at `dataPath` (core::printsFields()) its name without
// its suffix, for a layout of several pictures together (core::usesAllImages()) the name of
// the folder the first one is in (folderName()), or of the PDF when they are all pages of
// one, otherwise the first picture's name without its suffix and with a PDF page's number
// after a dash ("cards-2", render::sourceBaseName()).
QString documentBaseName(const QStringList &paths, core::LayoutMode mode,
                         const QString &dataPath = {});

// The file name a PDF of the pictures at `paths` laid out with `preset`, and the data file
// at `dataPath`, gets unless told otherwise: kDefaultNameTemplate with documentBaseName(),
// "holiday-contact.pdf". The window, the command line and batches name their files so.
QString documentName(const QStringList &paths, const core::LayoutPreset &preset,
                     const QString &dataPath = {});

// How a printer turns the paper over between the sides of the batch's sheets
// (core::presetDuplex()), a booklet's page shape read from its first image; nullopt for one
// side.
std::optional<core::DuplexFlip> batchDuplex(const BatchSpec &spec);

// A PDF, or the print job, of a batch.
struct BatchDocument
{
    std::vector<int> images; // indices into BatchSpec::images
    QString output;          // the PDF file; empty for the printer
};

// What the batch writes, in order: for posters and photos in PdfFiles one document per
// image, otherwise, and for photos made from data, one with every image. Names two
// documents would share get " (2)", " (3)" and so on.
std::vector<BatchDocument> batchDocuments(const BatchSpec &spec);

struct BatchProblem
{
    QString path; // the image, or the output file
    QString message;
};

struct BatchReport
{
    int images = 0; // images that made it onto paper
    int pieces = 0; // pieces made from the rows of the data file
    int sheets = 0;
    QStringList outputs; // the files written
    std::vector<BatchProblem> problems;
    // Images that print below the preset's minimum resolution, or its print resolution
    // when that is lower (core::softResolutionLimit()), so they look soft. Not a problem:
    // they are printed all the same.
    std::vector<BatchProblem> softImages;
    // Pictures of CMYK PDFs that go into them unchanged with more ink than the limit
    // (render::inkLimit()), which may smear or set off in print; not a problem either. With
    // ColourSettings::reduceInk they are brought within it, and notes name them instead.
    std::vector<BatchProblem> inkImages;
    // Worth knowing, and no problem either: photos whose captions leave out the day they
    // were taken, which their files do not say, documents whose margins left out marks
    // (core::missingMarks()), as the window's summary says, and fonts of fields that this
    // computer does not have, printed in a default font.
    std::vector<BatchProblem> notes;
    bool cancelled = false;

    bool succeeded() const { return !cancelled && problems.empty(); }
};

struct BatchCallbacks
{
    // How many of the `total` images are done, and the file of the next one; at the end
    // `done` equals `total` and `current` is empty.
    std::function<void(int done, int total, const QString &current)> progress;
    // Asked before every sheet; true stops the batch.
    std::function<bool()> cancelled;
};

// Lays out the documents and writes them, or prints them on `printer`, which
// BatchOutput::Printer needs. Images are read one at a time, only as large as the print
// needs. An image that cannot be read is left out, a document that cannot be written is
// skipped, and the report lists both; neither stops the batch. A data file that cannot be
// read stops it before it starts; columns it lacks and pictures its rows name that cannot
// be read are problems too. Runs on any thread.
BatchReport runBatch(const BatchSpec &spec, QPagedPaintDevice *printer = nullptr,
                     const BatchCallbacks &callbacks = {});

} // namespace pk::batch
