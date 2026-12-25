# Prokrustes 🖨️✂️

[![CI](https://github.com/mbrada/Prokrustes/actions/workflows/ci.yml/badge.svg)](https://github.com/mbrada/Prokrustes/actions/workflows/ci.yml)

A lightweight, cross-platform open-source print layout studio for Linux and Windows.

Prokrustes takes the headache out of printing photos, multi-page tiled posters, contact sheets,
and batch print jobs. Designed with precision in mind, it gives you full control over bleeds,
overlaps, crop marks, and paper layouts without needing heavy DTP software.

Screenshots and an overview are on the website,
[prokrustes.miloslavbrada.cz](https://prokrustes.miloslavbrada.cz).

> **Status:** version 0.8.0. Everything below works; what comes next is in
> [docs/roadmap.md](docs/roadmap.md), and what each release changed in
> [CHANGELOG.md](CHANGELOG.md).

## Features

- **Multi-page poster tiling** — split large images across standard sheets (A4, A3, Letter, …)
  with overlap margins, overlap guides and sheet labels for easy assembly and gluing. Give the
  poster's width or height, or the number of sheets and let it grow as large as fits, so no
  sheet carries only a thin strip; the orientation is chosen for you. An assembly sheet at
  the end shows the whole poster small with the name of every sheet on it.
- **Precision bleeds & crop marks** — exact bleed areas, crop marks, cut lines and registration
  marks, and exact MediaBox, TrimBox and BleedBox in PDFs.
- **Photo grids & contact sheets** — grids by rows and columns or by cell size, gutters, one or
  two cuts between photos, shared crop marks and cut lines, and auto-rotation to save paper;
  cells can lie both ways on one sheet when that fits more, such as three 10 × 15 cm photos
  on A4, still cut with a guillotine; contact sheets with captions. Images go into a list by
  drag and drop, in the order you give them.
- **Step and repeat** — each image as many times as you need, or a whole sheet of it: business
  cards, ID photos and labels.
- **Label sheets** — 27 common sheets of labels built in, A4 by Avery, Avery Zweckform and
  Herma and Letter by Avery, named by their size, count and codes such as "A4, 21 labels
  63.5 × 38.1 mm (L7160, Herma 4677)": choosing one puts the cells exactly where the labels
  are, as the makers' templates place them. Cells can also be placed by hand for any other
  sheet, and with variable data each address of a CSV file goes on a label of its own.
- **Backs for two-sided printing** — business cards and postcards with a back: one picture on
  the back of all of them, or each front followed by its own back, such as the two pages of a
  card's PDF. Each back lands behind its front whether the printer turns the paper over on
  its long or its short edge, reads upright when the card is turned over, and can be moved a
  little for a printer that prints the second side off. PDFs ask viewers to print both sides.
- **Booklets** — the pages of a PDF, or any pictures, imposed for folding and binding: two
  pages to each side of a sheet, or four or eight on sheets folded twice or three times
  (quarto and octavo), printed on both sides, saddle stitched or in signatures for sewing,
  bound at the left or, for books read right to left, at the right, with pages as large as
  fit or of a size of their own, blank pages before the back cover where the pages do not
  fill the sheets and creep made up for, so that every page keeps its margin once the
  booklet is trimmed.
- **Captions and watermarks** — a line on every photo with its file name, the day it was
  taken (read from the camera's EXIF data, HEIC and AVIF included) or your own text such as a
  copyright, in a corner or the middle of an edge, upright on the photo even where it is
  turned to fit its cell; and a watermark such as PROOF across every photo, corner to corner,
  half seen through. In a PDF for a press the text is black ink alone.
- **Variable data** — text fields on every card of a grid or sheet of a photo: numbers such as
  No. 007 for tickets, and the values of a CSV file for name badges or certificates, a card or
  a sheet for each of its rows, with a photo of each guest if a column names one. Each field
  has its own place, size, font, style, colour and alignment, and shrinks, wraps or is cut
  off when its text is too long; drag it in the preview to move or resize it.
- **PDF and SVG as sources** — a poster from Canva, Inkscape or any PDF tiled sharp at any
  size, business cards from a PDF that already has its bleed: drawings go into PDFs as
  vectors ([ADR 0005](docs/adr/0005-vector-sources.md)), print-ready pages in CMYK, grey and
  spot colours into a CMYK PDF/X-4 too, their inks as they are; each page of a PDF is an
  image of its own, and a page exported with a bleed starts cut at its TrimBox, so the cut
  lands on its trim and the bleed comes from the artwork beyond it.
- **Photos straight from a phone** — HEIC from iPhones and AVIF besides JPEG, PNG, TIFF and
  WebP, turned the way they were taken and in their own colours. The packages bring the
  plugins of KImageFormats that read them.
- **Batch processing** — named presets and built-in ones; batches to a PDF per image, one PDF
  or the printer, in the background; job files that keep the images, their edits and the
  settings. The File menu lists the images and jobs opened last.
- **Smart scaling & cropping** — fit, fill and exact print sizes such as 10 × 15 cm (in mm, cm
  or inches); photo and custom paper sizes.
- **A simple image editor** — crop to the shape of the print, rotate by any angle in degrees
  to straighten a horizon (the picture is cut to the largest rectangle of its shape, so no
  corner stays empty), mirror left to right or top to bottom, and set brightness, contrast,
  gamma and saturation, seen as you change them. The file stays as it is: the edits go into
  the layout and job files.
- **Undo and redo** — every change of the images, their edits and the settings, each named in
  the Edit menu.
- **Direct print & PDF export** — RGB PDFs, or CMYK PDF/X-4 for a press with built-in FOGRA39
  and FOGRA47 profiles or a print shop's, marks in registration colour, a soft proof with
  gamut warning, and CMYK pictures with more ink than the press takes marked, or brought
  within its limit through the profile. Printing at actual size within the printer's margins on each side, and a
  calibration page to catch printers that scale. Photos are prepared at a print resolution of
  your choice, 300 dpi by default: larger ones are reduced to it, so a PDF stays as small as
  the print allows. Images too small for their print, below 150 dpi or a limit of your
  choice, are marked in the image list, named in the summary and in batch reports; drawings
  that stay vectors are named so, sharp at any size, and those rendered, as SVG drawings
  for a CMYK PDF, with the resolution they get. Export and print all sheets or only some, such as 1-3, 5 or
  the poster sheet B3 that came out wrong.
- **Cross-platform** — native on Linux and Windows.
- **In your language** — English, Czech, Polish and Slovak: the system's language, or the one
  chosen in *View › Language*. The command line stays English, so that scripts can read it.

## Installing

On Linux, the AppImage runs without installing, on x86-64 systems from Ubuntu 22.04 and
Debian 12 on: download `Prokrustes-<version>-x86_64.AppImage` from
[Releases](https://github.com/mbrada/Prokrustes/releases), make it executable and start it.
With `cli` as its first argument it runs the command line program, and so does a link to it
named `prokrustes-cli`:

```sh
chmod +x Prokrustes-*-x86_64.AppImage
./Prokrustes-*-x86_64.AppImage                                  # the window
./Prokrustes-*-x86_64.AppImage cli photo photo.jpg -o photo.pdf
ln -s "$PWD"/Prokrustes-*-x86_64.AppImage ~/.local/bin/prokrustes-cli
```

On Windows (10 or newer, 64-bit), run `Prokrustes-<version>-x64-setup.exe` from the same
page. It installs both programs for all users, with a Start menu entry, an optional desktop
shortcut and the `.pkjob` job file type, and lists Prokrustes under *Open with* for pictures;
*Apps* in Settings uninstalls it. The installer, the uninstaller and both programs are
signed with the project's own certificate, `Prokrustes-code-signing.cer` on the same page (SHA-1 thumbprint `F875B99D82809A1CD5AF54CE2C7F6EA302ED5B35`). Windows does not know
it by itself: added to the computer's trusted root certificates, as the
[website](https://prokrustes.miloslavbrada.cz/#certificate) explains, it makes Windows name
Miloslav Brada as the verified publisher. SmartScreen may still warn first (*More info*,
*Run anyway*), as it goes by how often a program was downloaded. `prokrustes-cli.exe` is in
the installation folder, `C:\Program Files\Prokrustes`. `/S` installs silently, and
`/D=<folder>`, as the last argument, installs elsewhere.

Every push to `main` builds both too, kept for a while as artifacts of the
[Packages workflow](https://github.com/mbrada/Prokrustes/actions/workflows/packages.yml).

## Building

Requirements: a C++20 compiler, CMake 3.25+, Ninja, Qt 6.8 or newer
(Core, Gui, Widgets, PrintSupport, Concurrent, Svg, Test), lcms2 2.8 or newer, which converts
pictures to CMYK ([ADR 0003](docs/adr/0003-colour-management.md)), and qpdf 10.6 or newer, which
writes exact trim and bleed boxes into PDFs ([ADR 0002](docs/adr/0002-pdf-page-boxes.md))
and places PDF pages into them as vectors (configure with `-DPK_WITH_QPDF=OFF` to build
without it). libpng and libtiff read parts of large PNG and TIFF pictures without decoding
them whole; zlib reads compressed SVG drawings. Qt PDF renders PDF pages used as
pictures (configure with `-DPK_WITH_QTPDF=OFF` to build without; SVG drawings still work).
The translations need Qt Linguist (LinguistTools); without it the build warns and the
program speaks English only.

On Debian or Ubuntu:

```sh
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-svg-dev qt6-pdf-dev \
    liblcms2-dev libqpdf-dev libpng-dev libtiff-dev qt6-tools-dev qt6-l10n-tools \
    qt6-translations-l10n
# optional: HEIC, AVIF, JPEG XL and RAW pictures
sudo apt install kimageformat6-plugins
```

Build and test:

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Run the app with `build/debug/src/app/prokrustes [image]`. On Linux,
`cmake --install build/release --prefix ~/.local` (after a release build) installs both
programs with a menu entry, the icon and the job file type, and `scripts/appimage.sh` builds
the AppImage from a Qt given by `QMAKE`, with the HEIC and AVIF plugins of KImageFormats
built by `packaging/kimageformats` and [vcpkg](https://vcpkg.io) in `VCPKG_ROOT`; see the
comment at its top.

Before sending a change, `scripts/check.sh` (Linux) builds and tests it as CI does: with
Qt 6.8, which it installs into `~/Qt` through [uv](https://docs.astral.sh/uv/) and
aqtinstall when missing, and under AddressSanitizer and UBSan, with warnings as errors.

Texts of the user interface go through `tr()`. After adding or changing one,
`cmake --build --preset debug --target update_translations` updates `translations/*.ts`;
translate the new entries there, for example with Qt Linguist. A new language needs its code
in `I18N_TRANSLATED_LANGUAGES` (top `CMakeLists.txt`), its name in `languages()`
(`src/app/application.cpp`), and its texts in the installers in `packaging`.

Windows builds use the same presets from a Visual Studio developer prompt, with Qt installed
by the Qt Online Installer or `aqtinstall` (with the `qtpdf` module), and lcms2, qpdf, libpng
and libtiff from [vcpkg](https://vcpkg.io): set
`CMAKE_TOOLCHAIN_FILE` to vcpkg's `scripts/buildsystems/vcpkg.cmake` and it installs what
`vcpkg.json` lists while CMake configures. `scripts/windows-installer.ps1` builds the
installer there, with windeployqt, the HEIC and AVIF plugins and
[NSIS](https://nsis.sourceforge.io); see its help (`Get-Help scripts\windows-installer.ps1`).

## Command line

```sh
prokrustes-cli poster photo.jpg --width 841mm -o poster.pdf
prokrustes-cli poster photo.jpg --height 100cm --paper A3 --overlap 15mm --orientation landscape
prokrustes-cli poster photo.jpg --columns 4 --rows 3   # largest poster on at most 4 x 3 sheets
prokrustes-cli poster photo.jpg --columns 4 --rows 3 --sheets B3  # that one sheet again
prokrustes-cli poster photo.jpg --columns 4 --assembly-sheet  # and a sheet showing where they go
prokrustes-cli poster photo.jpg --width 200cm --dpi 100 # seen from afar: a smaller PDF
prokrustes-cli poster photo.jpg --width 200cm --min-dpi 60  # and no warning above 60 dpi
prokrustes-cli photo photo.jpg                          # as large as fits on A4
prokrustes-cli photo photo.jpg --size 100x150mm --paper 10x15cm --margin 0
prokrustes-cli photo photo.jpg --fill --rotate 90 --crop 10,0,80,100
prokrustes-cli photo photo.jpg --rotate -1.5 --brightness 10 --contrast 15 --gamma 1.2
prokrustes-cli photo photo.jpg --saturation -100        # black and white
prokrustes-cli photo photo.jpg --mirror horizontal      # left and right swapped, for a transfer
prokrustes-cli grid holidays/ --cell 9x13cm --bleed 2mm --gap 4mm   # as many as fit per sheet
prokrustes-cli grid a.jpg b.jpg c.jpg --columns 2 --rows 2 --cut-lines
prokrustes-cli grid holidays/ --cell 10x15cm --margin 5mm --mixed  # three on A4, one across
prokrustes-cli grid card.png --cell 85x55mm --margin 5mm --copies fill  # business cards
prokrustes-cli grid cards.pdf --cell 85x55mm --bleed 3mm --copies fill  # each page, its own bleed
prokrustes-cli grid card.pdf --cell 85x55mm --copies fill --backs pairs  # page 2 on the back
prokrustes-cli grid a.png b.png logo.png --cell 85x55mm --copies fill --backs last --flip short-edge
prokrustes-cli grid holidays/ --cell 10x15cm --caption date      # the day each was taken
prokrustes-cli photo photo.jpg --caption-text "© 2026 Jan Novák" --caption-colour black-on-white
prokrustes-cli contact shoot/ --watermark PROOF --watermark-opacity 20   # proofs to choose from
prokrustes-cli booklet zine.pdf --margin 0 --no-marks           # A5 pages on A4, both sides
prokrustes-cli booklet novel.pdf --binding signatures --paper-thickness 0.1mm  # sewn, 16 pages each
prokrustes-cli booklet zine.pdf --folds 2 --margin 0 --no-marks  # A6 pages, four to a side of A4
prokrustes-cli booklet manga.pdf --binding-edge right --page-size 128x182mm  # read right to left
prokrustes-cli grid badge.png --cell 85x55mm --data guests.csv --fields badges.json  # a badge each
prokrustes-cli photo diploma.png --fill --margin 0 --data winners.csv --fields certificate
prokrustes-cli batch --preset badges.json --data guests.csv badge.png -o badges.pdf
prokrustes-cli poster design.pdf#page=2 --width 120cm   # page 2 of a PDF, sharp at any size
prokrustes-cli batch --preset labels-63-5x38-1-mm-avery-l7160-herma-4677 label.png -o labels.pdf
prokrustes-cli grid logo.png --labels L7160 --copies fill           # a sheet of 21 labels
prokrustes-cli grid blank.png --labels 5160 --data addresses.csv --fields address.json
prokrustes-cli labels                                              # the built-in label sheets
prokrustes-cli contact holidays/ --columns 5 --rows 6                # an overview with captions
prokrustes-cli presets                                             # built-in and saved presets
prokrustes-cli batch --preset a4-poster-3x3 *.jpg -o posters/      # a PDF for each image
prokrustes-cli batch --preset my-preset.json holidays/ -o all.pdf  # every sheet in one PDF
prokrustes-cli batch --job holiday.pkjob --names "{n}-{name}.pdf" -o prints/
prokrustes-cli poster photo.jpg --columns 3 --bleed 3mm --cmyk     # PDF/X-4 for a press
prokrustes-cli grid holidays/ --cell 9x13cm --profile shop.icc --intent perceptual
prokrustes-cli photo flyer.jpg --profile fogra47 --reduce-ink  # CMYK flyer within 300 % ink
prokrustes-cli calibration --paper A4 -o calibration.pdf  # a 100 mm square to measure
```

Lengths take `mm` (default), `cm`, `in` or `pt`; a decimal comma works too. `--paper` takes
a format name or any size such as `300x200mm`; `--crop` is x, y, width and height in
percent. `--rotate` takes any clockwise degrees: quarter turns, and up to 45 degrees either
way beyond them to straighten the picture. `--mirror horizontal` swaps left and right,
`vertical` top and bottom and `both` does both, before `--rotate`. `--brightness`,
`--contrast` and `--saturation` take -100 to 100, `--gamma` 0.2 to 5; they apply to every
image of the command.
`grid` and `contact` take several images, and a folder stands for the images in it. A PDF
stands for each of its pages and `file.pdf#page=2` for one; PDF pages and SVG drawings go
into the PDF as vectors, so they never print soft (with tones changed, for an SVG drawing
with filters, masks or transparency, and in a CMYK PDF for SVG drawings and for PDF pages
that paint with RGB or hold anything else a PDF/X-4 refuses, they are rendered as large as
the print resolution needs, up to 256 megapixels; a PDF page in CMYK, grey and spot colours
keeps its inks as they are), and a page exported with a bleed is cut at its
TrimBox unless `--crop` says otherwise. The summary line says which: `vector, sharp at any
size`, or `vector, printed at 300 dpi` for a drawing rendered, with a warning when 256
megapixels leave a large poster below the limit.
Photos are
loaded only as large as the print resolution needs: 300 dpi, or what `--dpi` or the preset
says (50 to 2400); a smaller photo is used as it is. A photo that prints below 150 dpi, or
what `--min-dpi` or the preset says, gets a warning, as it will look soft. `--sheets` writes
only some sheets: numbers, ranges and the names printed on poster sheets, such as
`1-3,5` or `B3`. `--backs` prints a back behind every photo of a grid: `last`, the last image
behind all the others, or `pairs`, every second image behind the one before it; `--flip`
names the edge the printer turns the paper over on (`long-edge`, the default, or
`short-edge`) and `--back-offset 0.5mm,-1mm` moves the backs right and down, as seen on the
back. Each back then follows its sheet. `--caption` puts a line on every photo of a photo or a
grid: `name`, `date` (the day it was taken, from its EXIF data) or `name-date`, or
`--caption-text` your own; `--caption-at` places it (`bottom-right`, the default, `bottom`,
`bottom-left`, `top-right`, `top` or `top-left`), `--caption-size` gives its size in points and
`--caption-colour` its colour (`white`, `black` or `black-on-white`). `--watermark` writes text
across every photo, contact sheets too, in `--watermark-colour` (`white` or `black`) at
`--watermark-opacity` (5 to 100 %, default 30). `booklet` folds each sheet `--folds` times
(1, the default, two pages to each side; 2, four; 3, eight, the top row upside down and the
head cut open when trimming), binds it at `--binding-edge` `left` or `right`, and makes its
pages `--page-size` large, such as `A6` or `100x140mm`, against the spine and trimmed at the
head, foot and fore-edge (by default as large as the folded sheet holds); `--binding
signatures` with `--sheets-per-signature` sews it in sections, and `--paper-thickness` moves
the pages of the inner leaves for creep. Text fields are made in the window and kept in
presets: `--fields` takes those of a preset for `grid` and `photo`, `batch` those of its
preset. In a field `{n}` is the piece's number, `{n:000}` with zeros in front, `{Name}` the
value of the column Name of the CSV file `--data` names, and `{{` and `}}` are braces; with
`--data` each row is one card of a grid, in place of `--copies`, or one sheet of a photo.
`--labels` lays a grid out on a built-in label sheet, named by any of its codes (`L7160`,
`J8160`, `Herma 4677` or `4677`) or by its key (`a4-21-63.5x38.1mm`), as `labels` lists
them: the sheet sets the paper, the margin and the cells, with no bleed and no marks unless
`--margin`, `--bleed`, `--registration-marks` or `--cut-lines` ask for them.
The CSV file is UTF-8, with commas, semicolons or tabs and a header row naming the columns;
a column the preset names as its picture column gives each row its own picture, a file
relative to the CSV file. `batch` takes a preset by its name or key, a
preset file, or a job file saved in the window; the window and the command line share the
saved presets (`PROKRUSTES_PRESETS` points them at another folder). PDFs are RGB unless
`--cmyk` or `--profile` asks for a CMYK PDF/X-4: `fogra39` (coated paper, the default),
`fogra47` (uncoated) or a print shop's `.icc` file, with `--intent` and `--no-bpc` for the
conversion; for `batch` they replace the preset's colour. CMYK pictures that go into such a
PDF unchanged (without a profile, or with the PDF's) get a warning when they have more ink
than the press takes: cyan, magenta, yellow and black added up over any square millimetre,
against the profile's own limit (330 % for `fogra39`, 300 % for `fogra47`) or
`--ink-limit`; `--reduce-ink` brings them within it through the profile.
See `prokrustes-cli --help`.

## Project layout

| Folder | Contents |
|---|---|
| `src/core` | Layout math: units, paper sizes, posters, photos, grids, presets. Qt Core only, no painting. |
| `src/render` | QPainter rendering shared by the preview, PDF export and printing; colour conversion. |
| `src/batch` | Presets and job files on disk, and batch runs. |
| `src/app` | Qt Widgets application (`prokrustes`). |
| `src/cli` | Command-line tool (`prokrustes-cli`). |
| `tests` | Qt Test unit and smoke tests. |
| `translations` | The user interface in Czech, Polish and Slovak (Qt Linguist `.ts` files). |
| `packaging` | Linux desktop entry, AppStream metadata, job file type and the AppImage's entry point; the Windows installer (NSIS) and program resources; the HEIC and AVIF plugins of KImageFormats for both packages. |
| `scripts` | `check.sh`: the checks to run before a push; `appimage.sh` and `windows-installer.ps1` build the packages; `make-icons.sh` renders the icon. |
| `docs` | Roadmap; architecture decisions in `docs/adr`. |

## License

Copyright © 2026 Miloslav Brada <email@miloslavbrada.cz>

Prokrustes is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3 of
the License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY;
see [LICENSE](LICENSE) for the full text.

The built-in CMYK profiles in `src/render/profiles` are by basICColor GmbH, under the zlib
licence; see the [README there](src/render/profiles/README.md).

The packages bring libraries under their own licences: Qt (LGPL-3.0), lcms2 (MIT), qpdf
(Apache-2.0), libpng (libpng licence), libtiff (libtiff licence) and, for HEIC and AVIF pictures, KImageFormats (LGPL-2.1-or-later), libheif and
libde265 (LGPL-3.0), libavif, libyuv and dav1d (BSD-style licences).
