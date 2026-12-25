# Roadmap

Date: 2026-12-11. Starting point: commit `2e5ab6f`.

Poster tiling works end to end: `planPoster`/`planPosterToFit` in core, `paintPosterSheet` in
render, the preview, PDF export, printing and the CLI. The whole chain is poster specific
(`PosterPlan` → `paintPosterSheet` → one settings form in `MainWindow`). Photos, grids and batches
need a shared sheet model, so Phase 0 builds it before any new feature.

Every step is one commit with tests; the build and `ctest` stay green on Linux and Windows.

## Decisions

| Topic | Decision |
|---|---|
| PDF boxes | Post-process the PDF with the qpdf library (Apache-2.0) to write exact `MediaBox`, `TrimBox` and `BleedBox`. CMake option `PK_WITH_QPDF`, on by default; without it PDFs have no bleed boxes. |
| UI | One window: a shared image list, a mode switch (Poster, Photo, Grid, Contact sheet) with one settings panel per mode, and one preview. |
| CI | GitHub Actions builds and tests on Linux and on Windows with MSVC. |
| Colour | CMYK output is in scope: PDF/X-4 with an output intent and images converted with lcms2 (MIT). RGB stays the default and the path for direct printing. |
| Name | BleedBuddy until version 0.2, then Prokrustes (2026-12-12): bleedbuddy.com, a paid web service for PDF bleeds since 2025, had the name first, and Cropsmith, the name tried next for an hour, is a crop consultancy's (cropsmith.com since 2005). The old repository was deleted; nothing of BleedBuddy carries over, as no one had it installed. |

## Phase 0: foundations (no visible change)

- [x] **GitHub repository and CI.** Workflow with two jobs, Linux and Windows (MSVC `/W4 /utf-8`):
      configure, build and `ctest` with the presets. Qt 6.8+ from `aqtinstall` on both runners
      (Ubuntu 24.04 ships Qt 6.4). Later dependencies (qpdf, lcms2) come from apt on Linux and
      from a `vcpkg.json` manifest on Windows.
- [x] **`core/layout.h`**, the shared model:
      - `Placement { int image; QRectF source; QRectF trim; QMarginsF bleed; int quarterTurns; }`:
        `source` is the part of the image in 0..1 coordinates, `trim` the final cut size on the
        sheet in points.
      - `Sheet { QSizeF size; Orientation orientation; placements; cropMarks; cutLines; guides;
        registrationMarks; labels; }`
      - `Layout { QString error; std::vector<Sheet> sheets; }`
      - Core decides where marks go, render only draws them, so mark geometry gets unit tests
        without painting.
- [x] **`core::posterLayout(const PosterPlan &, const MarkOptions &)`**: move the crop mark,
      overlap guide and label geometry out of `poster_renderer.cpp`.
- [x] **`render/sheet_renderer`**: `paintSheet()`, `renderLayout()`, `exportPdf()` and
      `pageLayoutFor(const Sheet &)`. Images come from an `ImageSource` (`QImage(int index)`), so
      grids and batches can load them on demand.
- [x] `PagePreview` draws a `Sheet`; remove `paintPosterSheet`.
- [x] Check: existing tests, and CLI output rendered with `pdftoppm` before and after is identical
      pixel for pixel.

## Phase 1: scaling and cropping, Photo mode

- [x] **`core/fit.h`**: `alignedRect()`, `fitRect()` and `fillShare()` (the part of an image that
      fills a frame of another shape). No stretch mode: distorting a photo is never wanted.
- [x] **Non-destructive adjustments**: `ImageAdjust { int quarterTurns; QRectF crop; }`. Order: EXIF
      orientation, user rotation, crop, placement part. Placements carry the turns and the
      renderer turns the image while drawing, so nothing is copied. Posters take an adjustment
      as well.
- [x] **Paper**: photo sizes (10×15, 13×18, 15×20 cm, 4×6″, 5×7″, 8×10″) and custom sizes
      (`--paper 100x150mm` on the command line).
- [x] **`core::planPhoto()`**: one image per sheet at an exact size, or fit or fill, with alignment.
      An exact frame turns to the orientation of the image.
- [x] **One-window UI**: split `MainWindow` into a mode switch and per-mode panels (`PosterPanel`,
      `PhotoPanel`) that each return a `Layout`; `MainWindow` only assembles them.
      `LengthSpinBox` shows lengths in mm, cm or in, as the user prefers. `QSettings` keeps the
      last paper, margins, folder and window geometry.
- [x] **`CropEditor`**: handles, drag to move, aspect lock to the target frame, 90° rotation, reset.
- [x] CLI: `prokrustes-cli photo img.jpg --size 100x150mm | --fill`, and `--rotate`/`--crop` for
      both commands.

## Phase 2: bleeds, crop and registration marks, PDF boxes

- [x] **Bleed**: picture beyond the trim, past a crop too, where the image has it; otherwise the
      picture grows just enough to cover the bleed. Posters: outer edges only, with one scale
      for the whole poster so the tiles still meet.
- [x] **Marks**: crop marks offset by the bleed plus a gap, registration marks (cross in a circle)
      beside the middle of each edge; marks that do not fit in the margin are left out. Cut
      lines move to Phase 3, where grids need them.
- [x] **UI and CLI**: bleed and mark settings, and a summary note when marks do not fit.
- [x] **ADR 0002** on PDF post-processing with qpdf.
- [x] **`render/pdf_boxes`** behind `exportPdf()`: exact `MediaBox`, `TrimBox` and `BleedBox`.
      Qt flips the y axis against the page height rounded to whole points (842 instead of
      841.89 pt for A4); `MediaBox [0 0.110236 595.275591 842]` keeps the content in place,
      since a MediaBox need not start at zero. Verified on real output; it also fixes the
      bottom edge Qt cut off sheets whose height rounds down.
- [x] Tests: mark positions and counts in core, bleed pixels beyond the trim, boxes read back from
      the PDF, `qpdf --check` on CLI output where the qpdf tool is installed.

## Phase 3: photo grids and contact sheets

- [x] **`core::planGrid()`**: cells from rows × columns or from a fixed cell size (9×13 cm, as many
      as fit), horizontal and vertical gaps, fit or fill per cell, several pages for N images.
      Gap 0 means one cut between cells and bleed on the outside only; a gap of at least twice
      the bleed means a double cut; anything in between is an error.
- [x] **Auto-rotation**: pick the sheet and cell orientation that fits more cells, and turn a photo
      by 90° when its orientation does not match the cell. Mixed portrait and landscape cells on
      one sheet (bin packing) is a later extension.
- [x] Shared crop marks between neighbouring cells without duplicates; cut lines for a guillotine.
      One mark per cut on each side of the cells in use; a photo bleeds into an empty
      neighbouring cell, so a half-full last sheet cuts cleanly too.
- [x] **Contact sheet**: caption under each photo (file name, pixel size), header with the folder
      and page number.
- [x] **Memory**: `loadImageForPrint(path, targetPixels)` with `QImageReader::setScaledSize`, behind
      an `ImageSource` with a small cache; a 9×13 cm cell at 300 dpi needs about 1063×1535 px, not
      24 Mpx.
- [x] **UI**: image list with thumbnails (add several files, drag and drop, reorder), page
      navigation in the preview, thumbnails loaded in the background like `ImagePreviewPanel`.
      Grid and Contact Sheet tabs print every image of the list; Poster and Photo print the
      current one. Each image keeps its own turns and crop; export and printing load from
      the files through `printImages()`.
- [x] CLI: `grid` and `contact` commands. Folders stand for the images in them, in natural
      order; a file that cannot be read leaves its cell empty with a warning.

## Phase 4: batches, presets, job files

- [x] **`core::LayoutPreset`**: a mode and its parameters as versioned JSON (`QJsonObject` is in
      QtCore, so it may live in core). Lengths are text with a unit ("10 mm"), paper of a known
      size is its key, and a file keeps the settings of its own mode only. The window's panels
      and the command line plan through the preset, so all three lay out alike.
- [x] Named presets in `AppConfigLocation`, plus built-in ones (A4 poster 3×3, 10×15 borderless,
      A4 contact sheet). `batch::PresetStore` keeps one JSON file per preset, named by its key
      ("a4-poster-3x3"), in `GenericConfigLocation/Prokrustes/presets` rather than
      `AppConfigLocation`, which differs between the window and the command line;
      `PROKRUSTES_PRESETS` names another folder. The Presets menu applies, saves
      and deletes them; the Poster tab can now size a poster by its height as well.
- [x] **Batch queue**: images plus one preset. Output: one PDF per image, one combined PDF, or the
      printer. Output name template such as `{name}-poster.pdf`. `batch::runBatch()` takes
      `{name}`, `{folder}`, `{mode}`, `{preset}` and `{n}`; a grid or a contact sheet is one
      document, and names two images would share get " (2)". Images are read one at a time
      at print size; a file that cannot be read is listed and the batch goes on.
- [x] **Background run** with `QtConcurrent` and `QFutureWatcher`: progress, cancel, one image in
      memory at a time. A broken file does not stop the batch; the summary lists it at the end.
      Painting on a `QPrinter` from a worker thread is supported; the print dialog stays on the
      GUI thread. File › Batch… opens `BatchDialog` for the images of the list with the current
      settings or a named preset; stopping uses a flag of its own, because a cancelled
      `QFuture` drops the report.
- [x] **Job file `.pkjob`**: images with paths relative to the job file, their crops and the preset.
      Turns are written as `"rotate": 90` and crops as shares of the image, both only when they
      change something. File › Open Job… and Save Job…; `prokrustes holiday.pkjob` opens one.
- [x] CLI: `prokrustes-cli batch --preset … -o outdir *.jpg` and `--job file.pkjob`. `-o` ending in
      `.pdf` writes one PDF, `--names` sets the template, and `presets` lists the presets; options
      that change the sheet are refused for `batch`, because the preset decides.
- [x] **Print resolution** as a setting instead of a fixed 300 dpi: `LayoutPreset::printDpi`
      (50–2400, default 300) is `"dpi"` in preset and job files (older versions ignore it),
      Resolution in the Paper group of the window (100 to 720 dpi from a list, or Custom for
      any other), and `--dpi` on the command line, where it also replaces a batch preset's.
      Images are loaded only as large as that needs, now for posters and photos on the
      command line too; the summary says when one is reduced.

## Phase 5: print-ready PDF (CMYK) and printing

- [x] **ADR 0003** on colour management: lcms2, built-in basICColor profiles, conversion in the
      image source, registration colour for marks, and what Qt's PDF/X-4 support does and leaves
      to us (RGB images stay DeviceRGB in the CMYK colour model).
- [x] **PDF/X-4**: `QPdfWriter::setPdfVersion(PdfVersion_X4)` with `setOutputIntent()` and
      `setColorModel()`; needs the exact boxes from Phase 2. `exportPdf()` writes it when given
      a CMYK `ColourConverter`; the output intent names a built-in profile by its registered
      characterisation (`FOGRA39`) and a file's by its description. The qpdf post-processing
      also maps the DeviceRGB that QPdfWriter selects on every page to DeviceCMYK. The colour
      is part of the preset (`"colour"` in preset and job files, left out for RGB), so batches
      follow it; the command line takes `--cmyk`, `--profile`, `--intent` and `--no-bpc`. The
      window has a PDF colour group (RGB, the built-in profiles or a profile file, intent and
      black point compensation), remembered and taken from presets; the settings now scroll
      when the window is too short for them.
- [x] **CMYK conversion with lcms2** in render: source profile from the image (`QColorSpace`,
      sRGB when there is none) to the output profile, with a choice of rendering intent and black
      point compensation, into `QImage::Format_CMYK8888`. Qt can also convert to CMYK
      (`QImage::convertedToColorSpace(space, Format_CMYK8888)`), but it offers no intent and no
      black point compensation. Conversion happens in the `ImageSource`, never inside drawing code.
      `render::ColourConverter` keeps one lcms2 transform per source profile for any number of
      threads; `printImages()` converts each image once and caches the result.
- [x] **Profiles**: bundle the free basICColor profiles (Zlib licence, Debian
      `icc-profiles-free`): `ISOcoated_v2_bas.ICC` (FOGRA39) and `PSO_Uncoated_ISO12647_bas.ICC`
      as defaults, and let the user pick any `.icc` file, e.g. the one a print shop provides.
      Built in as Qt resources with keys `fogra39` and `fogra47`; `readOutputProfile()` accepts
      CMYK printer profiles only, and only ones Qt can write into a PDF output intent.
- [x] **Marks in CMYK**: crop and registration marks in registration colour (100 % C, M, Y and K),
      labels in black only. Mark colours come from the render options, the same for preview and
      PDF. `render::SheetColours`: cut lines too; guides in black ink over paper white.
- [x] **Soft proof** in the preview (lcms2 proofing transform), optionally with a gamut warning.
      View › Soft Proof (Ctrl+Y) and Gamut Warning (Shift+Ctrl+Y) for CMYK output: preview images
      go through `ColourConverter::proof()`, cached by image, for an sRGB screen; colours the
      press cannot print turn magenta, and a label under the preview names the profile.
- [x] Verify that Qt embeds `Format_CMYK8888` images as DeviceCMYK unchanged and whether it
      recompresses photos as JPEG (`pdfimages -list`); the print resolution setting already
      keeps a poster from a 50 Mpx photo from producing a 500 MB PDF. It does, uninverted, and
      it compresses every colour picture as JPEG at quality 94. A picture with a colour space
      attached gets the whole profile embedded in its JPEG, so converted pictures have none.
- [x] **Printing** stays RGB: hardware margins per side instead of the largest of the four, print
      at actual size, remember the printer, a calibration page with a 100 mm square to catch
      printers that scale. `core::printerMargins()` takes the printer's margins for the paper
      upright; a landscape sheet takes the larger of the two sides that may turn to each edge,
      as drivers turn landscape either way. CUPS gets `print-scaling=none` (Qt's private
      `PPK_CupsOptions` key). File › Print Calibration Page… and `prokrustes-cli calibration`
      draw a 100 mm square (50 mm on small paper) with millimetre scales.
- [x] Tests: `pdfinfo` (version, boxes), output intent present, CMYK images in the PDF,
      `qpdf --check`; veraPDF in CI if it is practical. veraPDF checks PDF/A and PDF/UA, not
      PDF/X; `tests/check_pdfx.cmake` checks CLI output with qpdf, `pdfimages` and Ghostscript's
      `inkcov` instead (version, output intent and profile, XMP key, a TrimBox on every page, no
      DeviceRGB, CMYK pictures, registration colour), and `tst_render` the same without tools.

## Phase 6: packaging and translations (ongoing)

- [x] Windows: `windeployqt` and an installer (Inno Setup or WiX), built by CI. NSIS instead,
      as the user chose (2026-12-12): `scripts/windows-installer.ps1` installs a release build
      with the MSVC runtime (`InstallRequiredSystemLibraries`) into a staging folder, deploys
      Qt with windeployqt and packs it with `packaging/windows/prokrustes.nsi`, English and
      Czech: all users, Program Files, Start menu, optional desktop shortcut and `.pkjob`
      type, *Open with* for pictures, Apps & features entry; an update first runs the old
      uninstaller, and the uninstaller removes only the files listed when it was built. The
      programs carry the icon and version details (`packaging/windows/resources.rc.in`).
      CI (`packages.yml`) installs it silently, checks every imported DLL, runs both
      programs and uninstalls it; a tag puts it on the release next to the AppImage.
- [x] Linux: AppImage or Flatpak with a `.desktop` file and an icon. An AppImage, built by
      `scripts/appimage.sh` with linuxdeploy and its Qt plugin, on Ubuntu 22.04 in CI
      (`packages.yml`) with Qt 6.12, its Wayland plugin and TIFF and WebP; every push to `main`
      keeps it as an artifact, a tag `v*` puts it on the release. `cli` as the first argument,
      or a link named `prokrustes-cli`, runs the command line program. The icon (a page on a
      fan of sheets bleeding past crop marks) is `src/app/icons/prokrustes.svg`, rendered to
      PNGs by `scripts/make-icons.sh`, also the window icon. `cmake --install` puts the desktop
      entry, the icon, AppStream metadata and the job file type under the prefix; the
      application id is `cz.miloslavbrada.Prokrustes`. qpdf 10.6 without a CMake package is
      found through pkg-config.
- [x] Icons for the actions of the menus, the toolbar and the image list, bundled because Windows
      and many Linux desktops have no icon theme: SVG in `src/app/icons/actions` in the colours
      of the application icon, drawn through Qt SVG by `app::actionIcon()`, whose lines take the
      text colour of the palette (light or dark) and which greys them the way the style does.
- [x] Translations with `qt_add_translations`, Czech first; UI strings already go through `tr()`.
      Czech, Polish and Slovak (the user's choice, 2026-12-12) in `translations/*.ts`, built
      into the UI library when Qt Linguist is there (optional, a warning without it). The
      window speaks the system's language or the one chosen in View › Language (kept in the
      settings, used from the next start), with Qt's own translations for its dialogs; the
      command line stays English. The local `tr()` helpers in core, batch and render became
      `Q_DECLARE_TR_FUNCTIONS` structs, as lupdate gave their strings the wrong context.
      The desktop entry, AppStream summary, job file type and the NSIS installer speak the
      same languages; the AppImage and the installer carry Qt's translations.
- [x] Very large sources: tiled loading with libvips (LGPL-2.1+) only if `QImage` memory use
      becomes a real problem (20 000 × 15 000 px is about 1.2 GB).
      Done without libvips (ADR 0004): `render/imageregion` reads a part of a picture at a
      given size, JPEG through Qt's clip and scaled reading, PNG with libpng row by row and
      TIFF with libtiff strip by strip or tile by tile, shrinking as it reads; other formats
      are decoded whole as before. Previews and small prints use it, and `printImages()`
      hands the renderer bands of a picture larger than 256 MB at the size the layout needs
      (`PicturePart`, `PartSource`), so a 2 m poster from a 20 000 × 15 000 px picture takes
      about 300 MB instead of 1.25 GB, and one from 40 000 × 30 000 px, refused before,
      about 350 MB. Writing the page boxes goes through files instead of memory.
- [x] **Release `v0.1.0`**: the packages are ready, but nothing has been released yet, so the
      website has nothing to link to. Tag it, check both packages on the release page, and
      point the website's download links at it. `CHANGELOG.md` describes each release; the
      Packages workflow takes the section of the tag's version as the text of the GitHub
      release (`scripts/release-notes.sh`, which joins wrapped lines, as GitHub shows every
      line break), and the test `release_notes` fails when the project's version has no
      section there or is not the newest release in the AppStream metadata.
- [x] **Signed Windows installer**: with the project's own, self-signed certificate (the user's
      choice, 2026-12-12; SignPath Foundation would sign free of charge, but in its own name).
      `scripts/make-signing-cert.sh` made it, RSA 3072, valid until 2036, for code signing only,
      and put its key into the repository secrets; in the Packages workflow
      `scripts/sign-windows.ps1` signs both programs, and through `!uninstfinalize` and
      `!finalize` the uninstaller and the installer, with a time stamp, and the job checks
      every signature with the certificate among the trusted roots. A tag without the key
      fails. The public certificate, `packaging/windows/Prokrustes-code-signing.cer`, comes
      with every release and from the website, which tells how to add it to the computer's
      trusted roots, after which Windows names the publisher. SmartScreen goes by reputation,
      not by the certificate, so it may still warn about a fresh download.
- [ ] Flathub and winget listings, once a release exists. On Flathub, Qt PDF comes with
      the `io.qt.qtwebengine.BaseApp` base app on top of the KDE runtime, or the build
      turns `PK_WITH_QTPDF` off.

## Phase 7: print checks, repeats, more sources

Proposed on 2026-12-12, in this order: small steps that save paper first, then the larger
features.

- [x] **Resolution per image**: the summary already gives the lowest resolution of a layout and
      warns below a fixed 100 dpi, but it does not say which image is the soft one. Mark each
      image in the image list with the resolution it prints at (a warning badge below the
      limit), make the limit a setting (default 150 dpi), list low images in the batch report,
      and warn on the command line too. `core::placementDpi()` already gives the resolution
      of a placement; the check against the limit goes into core, with unit tests.
      `core::imageResolutions()` gives each image's lowest resolution in a layout and
      `softImages()` those below `softResolutionLimit()`: the preset's `minimumDpi`
      (`"minDpi"`, default 150), or its print resolution when that is lower, since a chosen
      100 dpi for a poster should not warn. Warn below in the Paper group; the image list
      shows "… px, 214 dpi" and the style's warning icon on a soft thumbnail, the summary
      names up to three soft images, `BatchReport::softImages` lists them without failing the
      batch, and the command line warns after its summary line, `--min-dpi` setting the
      limit. Contact sheets are an overview and are not checked
      (`core::checksResolution()`). `CHANGELOG.md` gained an Unreleased section, which the
      release test skips.
- [x] **Print or export a page range**: "only sheet B3 again" when one tile of a poster comes out
      wrong. A range field (`1-3, 5`) for PDF export and printing, and `--pages` on the command
      line; core parses the range and picks the sheets. `core::parseSheetRange()` reads
      numbers, ranges (`2-5`, `7-`, `-3`) and sheet names, `Sheet::name`, which posters set
      to the tile label ("B3"); `selectSheets()` and `sheetRangeText()` go with it. The field
      is *Print* in the bar under the preview, for Export and Print alike; it is not saved.
      The summary says which sheets go out, and a range the layout does not have disables
      both actions and says why. Print checks the range again against the layout on the
      printer's paper. The command line calls it `--sheets`, as everything else there
      speaks of sheets, for poster, photo, grid and contact.
- [x] **Poster assembly sheet**: an optional extra page with the whole poster small and a grid of
      the sheet labels over it, so it is clear which sheet goes where and which edges overlap.
      Geometry in core, drawn by `paintSheet()` like any other sheet.
      `core::posterAssemblySheet()` comes last, so sheet numbers still match the labels on
      the tiles: the poster under a two-line title, as large as the paper allows either way
      up, each tile's part outlined with guides (both edges of an overlap, so overlaps show
      as narrow bands; shared edges once without overlap) and named in its middle. Names
      are `SheetLabel`s with `onPicture`, which the renderer gives a patch of paper. No
      marks and no trim box. `PosterSettings::assemblySheet` (`"assemblySheet"`, written
      only when on), the Assembly sheet box on the Poster tab, `--assembly-sheet`.
- [x] **Step and repeat**: one image N times on a sheet, or the sheet filled with it, for
      business cards (85 × 55 mm), labels and ID photos (35 × 45 mm). Copies per image as a
      grid setting, `"copies"` in preset and job files, `--copies` on the command line.
      Built-in presets for label sheets (Herma, Avery) with their exact margins and gaps.
      `gridLayout()` takes the copies, `kFillSheet` for a sheet of each; images keep their
      order and the last sheet of one image is shared with the next. `GridSettings::copies`
      (`"copies"`: a number or `"fill"`, written when not 1) goes into job files with the
      preset. Label sheets have a gap between columns and none between rows, so
      `CellSettings` has `columnGap` and `rowGap` (`"gap"` and, when different, `"rowGap"`;
      `--row-gap`); the Grid tab shows both, the contact sheet keeps one. Label presets rely
      on the sheets being symmetric: the grid is centred, and one margin just below the
      narrowest keeps the count; the geometry comes from Avery's Word and PDF templates and
      Herma's die-cut drawings, checked to 0.01 mm in `tst_presetstore`. Business cards
      (85 × 55 mm, 10 on A4 with 5 mm margins so the crop marks fit) and ID photos (8 on
      10 × 15 cm, cells turned, cut lines) are built in too.
- [x] **PDF and SVG as sources**: tile a vector poster from Canva or Inkscape sharp at any size,
      or print business cards from a PDF that already has its bleed. Qt PDF (`QPdfDocument`)
      and Qt SVG render a page at the print resolution into a `QImage`, so they fit behind
      `ImageSource`; each PDF page is one entry of the image list. The output stays raster;
      passing vectors through unchanged (qpdf form XObjects) is a later extension. Check
      that Qt PDF is available for every supported Qt version on Linux and Windows, and
      bundle it in both packages.
      Done: `render/drawing` loads a page or a drawing once for its natural size (points
      for PDF, CSS pixels for SVG) and renders it on white at the size asked for, at most
      256 megapixels (`kMaxDrawingPixels`, a poster of 1.8 m² at 300 dpi). A page is the
      path `file.pdf#page=N` (the fragment PDF viewers know), so lists, batches, presets and
      the command line keep plain paths; job files write it as `"path"` and `"page"`.
      `expandSources()` turns a PDF of several pages into its pages wherever files come in.
      Drawings have no resolution to check: the list says "Vector", summaries "printed at
      300 dpi", and no warning. A page with a TrimBox inside its CropBox starts cropped to
      it (read with qpdf, turned with `/Rotate`), so the bleed comes from the artwork
      beyond the trim through the crop the core already uses for bleeds; with one cut
      between cards, the cut lands on each trim. Qt PDF is optional (`PK_WITH_QTPDF`, on
      by default): Debian has `qt6-pdf-dev`; aqtinstall 3.3 installs `qtpdf` for Qt 6.8 to
      6.11 on Linux and 6.10 on Windows but cannot read Qt 6.12's new extension layout,
      so CI builds the Qt 6.12 job without it and the AppImage moved to Qt 6.11. Both
      packages render a PDF page and an SVG in their CI check. Later: a page's own crop
      marks and bleed boxes beyond the TrimBox, and rendering only the visible share of a
      very large poster per sheet.
- [x] **Simple image editor** (the user's request, 2026-12-12): rotation by any angle in degrees,
      and brightness, contrast and gamma. `ImageAdjust` gained `straighten` (-45 to 45
      degrees; quarter turns do the rest, `rotatedTo()` splits a whole rotation) and
      `ImageTones`. Straightening comes first: the picture turns about its centre and is cut
      to the largest rectangle of its shape (`straightenScale()`, a hair smaller so that
      smoothing stays inside), so the existing shares, crops and bleeds stay in 0..1 of that
      rectangle. Placements carry the angle like the turns, and the renderer turns the image
      as it draws, clipped to the frame, with only the part it shows; `placementDpi()` and
      `pixelsNeeded()` count the smaller rectangle. Tones are a lookup table from
      `toneLevel()` (brightness, then contrast about the middle grey, then gamma), applied in
      the `ImageSource` (`printImages()`, the preview) before any CMYK conversion; CMYK
      pictures change in the light their inks leave. *Edit Image* (the crop dialog renamed
      `EditImageDialog`) shows the picture straightened and toned as the controls move. Job
      files write `"rotate"` as quarter turns plus straightening and the tones, and are
      version 2 only when they use them; the command line takes `--rotate` with any angle,
      `--brightness`, `--contrast` and `--gamma`.
- [x] **Undo and redo** with `QUndoStack`: crops, turns, adding, removing and reordering images,
      and settings changes. Done: a step (`JobCommand`) keeps the job before and after a
      change, its settings, its images or both: the settings as the window keeps them
      between runs (`MainWindow::jobSettings()`, the panels' `settings()` as a `QVariantMap`
      instead of writing to `QSettings`, plus what belongs to one job alone, the contact
      sheet's title), the images as `ImageListState` (ids, entries, the current one). The
      window records its own actions (open, add, turn, edit, reset, preset, job); the list
      reports removing, moving and dropping with `edited()`; a change of the controls is a
      step once a zero timer finds them settled, so a cell size that sets the width and the
      height too is one step, and changes of the same settings in a row merge. Undoing or
      redoing first takes the state it leaves again, so images read since, another current
      image and a poster width that follows its sheets stay; an image restored keeps what
      reading it found, or is read again if it left the list unread, and a PDF page added
      before it was read keeps its trim. Steps are named after the label of the first control
      changed, reusing the labels' translations. Ctrl+Shift+Z redoes, as Ctrl+Y is the soft
      proof's; an application event filter lets Ctrl+Z through spin boxes, and through text
      fields with no typing of their own to take back.
- [x] **Release `v0.2.0`** (the user's request, 2026-12-12): the steps of this phase so far,
      the signed Windows installer of Phase 6, and the image editor. Version 0.2.0 in CMake,
      its section in `CHANGELOG.md` and its release in the AppStream metadata; the website's
      download links point at it, and its texts no longer single out 0.1.0 as unsigned.
- [x] **HEIC and AVIF** from phones: bundle KImageFormats (LGPL) with libheif and libavif in the
      AppImage and the Windows installer, and test that a sample file loads in both.
      Done: the program itself is unchanged, as it reads every picture with `QImageReader`:
      with the plugins `kimg_heif` and `kimg_avif` of KImageFormats, Qt reads both, file
      dialogs and folders take their suffixes, and HEIC's turns (`irot`, `imir`) come as the
      transformation the reader applies, like EXIF's. `packaging/kimageformats` builds the
      two plugins against the Qt being packaged, from download.kde.org (version and hashes
      pinned there). vcpkg builds libheif with the libde265 decoder alone (not the default
      x265 encoder, which is large and GPL-2.0) and libavif with dav1d, static and release
      only (`x64-linux-release`, `x64-windows-static-md-release`), so each plugin is one
      file of about 4 MB that needs only Qt. KImageFormats 6.33 needs Qt 6.10, libheif 1.17
      and libavif 1, newer than the Ubuntu 22.04 the AppImage is built on has.
      `scripts/appimage.sh` (vcpkg from `VCPKG_ROOT` or the runners'
      `VCPKG_INSTALLATION_ROOT`, and nasm) and `scripts/windows-installer.ps1` put them next
      to Qt's image plugins; the installer signs them with the programs. In CI both packages
      print `tests/data/phone/photo.heic`, stored landscape with a quarter turn and in
      Display P3 as a phone held upright saves it, and `photo.avif`; `tst_imageio` checks
      their size, turn and colours where Qt has the plugins (here the system Qt with
      `kimageformat6-plugins`) and skips elsewhere.
- [x] **Mixed orientation on one sheet**: portrait and landscape cells side by side (bin packing),
      the extension Phase 3 left for later. A packing algorithm in core with unit tests; the
      cut lines must still work for a guillotine, or the layout says it needs crop marks only.
      Done as two blocks, so every layout is a guillotine's: `GridSpec::mixedOrientation`
      (cells of a given size that turn) lets `planGrid()` add a second block of turned
      cells above, below or beside the first, parted by one cut right across the sheet, when
      that holds more cells than one block either way; it tries every height of the first
      block, one above the other before side by side and the cells as given first.
      `GridPlan::blocks` holds them, `cells` stays a flat list, and `columns`, `rows` and
      `cellSize` are the first block's. With a bleed but no gap, the blocks lie twice the
      bleed apart, as their cells do not line up and must bleed in full. Each block has its
      own crop marks and cut lines: none in the space between the blocks, which goes with
      the first cut, and none along the other block. On each sheet the photos take the
      cells lying their way where they can (`gridLayout()`): a photo lying the other way
      than its cell trades places with the first cell lying its way that holds no photo
      lying right there, so as few as possible turn and the rest keep their order; in
      a plan of one block the order stays as it was. Off by default, as label sheets need
      their cells where the labels are: *Mix portrait and landscape cells* on the Grid tab,
      `"mixedOrientation"` in presets (written only when on), `--mixed` on the command line.
      Three 10 × 15 cm on A4 with 5 mm margins instead of two, six on A3 instead of four.
- [x] **Release `v0.3.0`** (the user's request, 2026-12-12): the first as Prokrustes, after the
      rename from BleedBuddy, with HEIC and AVIF and the mixed orientation. Version 0.3.0 in
      CMake, its section in `CHANGELOG.md` and its release in the AppStream metadata, whose
      older releases lost their links with the old repository; the website moved to
      prokrustes.miloslavbrada.cz with download links for it.
- [x] **Backs for duplex printing**: business cards with a back, laid out mirrored so that each
      back lands behind its front on a long-edge or short-edge flip, with an optional offset
      to make up for a printer that shifts the back side.
      Done for grids, where business cards and postcards are laid out: `BackSettings` in
      `core/duplex` (`GridSettings::backs`, `"backs"` in presets) says which images are
      backs (`BackImages::Last`, the last image behind every other, or `Pairs`, every second
      one behind the one before it, so a card's two-page PDF prints as it is), the edge the
      paper turns over on and the offset. `gridLayout()` follows each sheet with its back
      (`Sheet::back`, `Layout::duplex`): a back fills the cell `behind()` its front's, which
      mirrors the sheet sideways (an upright sheet on its long edge, one lying across on its
      short edge) or top to bottom, bleeds where the front does, and turns by
      `backTurns()`, so that its top lies behind the top of the front and the cut card reads
      upright turned over sideways (head to head): a back turns the other way from its
      front when the sheet turns over sideways, and stands on its head when it turns over
      top to bottom. Crop and registration marks and page boxes are mirrored onto the back
      with the offset, so they line up against the light; cut lines, guides and labels stay
      on the front. Printing sets the printer's duplex mode before its dialog, the batch's
      printer too; RGB PDFs ask viewers to print both sides (`/Duplex`, PDF 1.7), PDF/X
      does not. The window marks backs in the image list and back sheets under the
      preview, and warns when a sheet range parts a front from its back
      (`core::unpairedSheets()`); the command line takes `--backs`, `--flip` and
      `--back-offset`. Photo mode has no backs yet: postcards go through the grid.
- [x] **Text and watermark**: captions on photos (file name, date taken from EXIF, free text) and
      a watermark or copyright line across them. Text positions in core, drawn in render with
      `fontSizeFor()`; in CMYK output text is black only, like the labels.
      Done as `TextSettings` in `core/text` (`LayoutPreset::text`, `"caption"` and
      `"watermark"` in presets, each written only when on): a caption (`CaptionContent`: the
      file's name, the day taken, both, or text of one's own) and a watermark.
      `addPictureText()` adds them to a finished layout as `Sheet::texts`
      (`PictureText`: a box by its centre, size and angle, clipped to the picture's trim),
      upright on each picture as it stands, so a photo turned to fit its cell
      (`Placement::quarterTurns` beyond its adjustment's) gets them turned with it. A caption
      runs along the top or bottom edge, inside it by `captionInset()`, in white, black, or
      black on a strip of paper like the labels on posters; backs get none, as they show the
      other side of a photo. The watermark rises from the bottom-left corner to the top-right
      one, a fifth of the shorter side high, bold and half seen through; the renderer fits
      its size to the box, as only it measures text. Black is `SheetColours::ink`, white the
      paper, so in CMYK both stay off the colour plates. Photos and grids print all of it,
      contact sheets the watermark alone beside their own captions, posters none
      (`core::modeText()`). The day taken comes from `render::photoTakenOn()`, a small EXIF
      reader of its own for JPEG, TIFF, PNG, WebP, HEIF/AVIF and JPEG XL files (the
      original date, then the digitised and changed ones), which the image list runs with
      each preview, the command line and batches when a caption asks for the date. The
      window has the shared *Text* group below *Marks*; the summary and the command line
      name photos whose files have no date. On the command line: `--caption`,
      `--caption-text`, `--caption-at`, `--caption-size`, `--caption-colour`,
      `--watermark`, `--watermark-colour` and `--watermark-opacity`.
- [x] **Release `v0.4.0`** (the user's request, 2026-12-12): backs for duplex printing and the
      text and watermark. Version 0.4.0 in CMake, its section in `CHANGELOG.md` and its
      release in the AppStream metadata; the website's download links point at it.
- [x] **Release `v0.5.0`** (the user's request, 2026-12-13): very large pictures read in parts.
      Version 0.5.0 in CMake, its section in `CHANGELOG.md` and its release in the AppStream
      metadata; the website's download links point at it.
- [x] **Booklet mode** (the user's request, 2026-12-13): pages imposed for folding and binding,
      a fifth mode, `booklet`, whose pages are every image of the list in order
      (`usesAllImages()`), PDF pages and drawings included.
      Done in `core/booklet`: `bookletPages()` makes the pages up to whole sheets of four with
      blanks before the last page, which stays the back cover (a single page is the front
      cover alone); `imposeBooklet()` nests the sheets of each signature (`Binding`: one
      signature of every sheet for a saddle stitch, or `sheetsPerSignature` each, the last
      with only the sheets its pages need), the outermost carrying the signature's first two
      and last two pages; `bookletCreep()` moves the pages of the sheet `depth` sheets inside
      its signature's outermost one toward the fold by `depth` × the paper thickness, derived
      in its comment from each sheet wrapping one thickness per sheet inside it, so that
      every page keeps its distance from the trimmed face. `planBooklet()` sizes the page as
      large as half the sheet holds inside the margins (the wider of left and right, none at
      the fold), the bleed (none at the fold) and room for crop or registration marks
      (`bookletMarkRoom()`, 6.5 mm, since pages filling their half would leave none), with
      the first page's shape, against the fold and centred down; Auto takes the orientation
      with the larger page. `bookletLayout()` fits each page whole and centred into it,
      moved by its creep and cut off at the fold, bleeding on its outer edges only; crop
      marks, registration marks and the trim box go round the two pages of a side as one
      piece, fold marks (`Sheet::guides`) at both ends of the fold on the front. Each sheet
      is followed by its back (`backSheet()`), each back page `behind()` the page it backs,
      turned over on `bookletFlip()`: the edge on which `turnsSideways()`, the short edge of
      a landscape sheet, which `Layout::duplex` gives the printer. `pagesOfAnotherShape()`
      names pages that print smaller than the page. No cut lines (`markSupport()`), and the
      watermark but no captions (`modeText()`), as the pages are a document's.
      `BookletSettings` (`"booklet": {"binding": "saddle"` or `"signatures"`,
      `"sheetsPerSignature"` for signatures, `"paperThickness"` when not 0`}`), limits
      `kMaxSheetsPerSignature` (16) and `kMaxPaperThickness` (1 mm); `core::presetDuplex()`
      and `batch::batchDuplex()` tell the batch's printer dialog how the paper turns over
      before laying out. The Booklet tab (`BookletPanel`: binding, sheets per signature,
      paper thickness in millimetres, "None" for no creep), `prokrustes-cli booklet` with
      `--binding`, `--sheets-per-signature` and `--paper-thickness`, batch notes for pages of
      another shape, and the built-in preset "A5 booklet on A4" (no margins and no crop
      marks: A5 pages at their size). Pages are fitted, never filled or turned; right to
      left binding, a page size of one's own and sheets of more than two pages a side
      (quarto and up) are left for later.
- [x] **Vectors of PDF and SVG sources** (the later extension of *PDF and SVG as sources*): a
      drawing stays vectors in the output instead of being rendered at the print resolution,
      so a poster from a logo or a sheet of cards from a print-ready PDF is sharp at any
      size and the files stay small. See `docs/adr/0005-vector-sources.md`.
      Done: `PicturePart::vector` carries a `VectorPicture` (file, page, natural size, and
      `raster` for outputs that need pixels, rendered through `printImages()`'s cache), which
      `printImages()` hands out for a drawing in RGB with neutral tones. The renderer maps it
      onto the sheet with `pictureTransform()`, the geometry raster pictures are drawn with,
      so crops, bleeds, turns and straightening need nothing of their own. SVG drawings are
      drawn with Qt SVG on any painter (`drawSvgPicture()`): RGB PDFs and printers. PDF pages
      in RGB PDFs are recorded by `exportPdf()` (`PlacedPdfPage`) and put under each sheet's
      content by `writePageBoxes()` with qpdf (`render/pdf_pages`): a form XObject of the page
      with its CropBox as the bounding box (qpdf's default, the TrimBox, would cut off the
      bleed), one per page however often it is placed, drawn clipped to the drawn rectangle
      on white by a matrix from `pdfPageTransform()` (its CropBox turned by `/Rotate`) and
      `pictureTransform()`, before Qt's content, so marks and text stay on top; annotations
      are flattened into the page first, as Qt PDF renders them. Rendered as before: CMYK
      PDFs, tones that are not neutral, SVG drawings with filters, masks, patterns or an
      opacity below 1 (Qt SVG paints them through images of the device's resolution, which it
      drops past 256 MB; `svgNeedsPixels()` reads the drawing's text, `.svgz` through zlib),
      PDF pages on printers, PDF pages without qpdf, and pages qpdf reads at another size than
      Qt PDF. Batches and the command line got vectors without changes of their own; batches
      ask `PicturePart::isNull()` for pictures that cannot be read. A 3 m poster from the test
      card takes 170 KB instead of 7 MB. `tst_vectors` compares the vector and raster output
      of the same layouts rendered by Qt PDF (at most 0.4 % of the pixels differ, at
      anti-aliased edges), plain, cropped with a bleed, turned and straightened, for an SVG
      drawing, the card cut at its TrimBox, a page with a CropBox and `/Rotate 270`, and
      one with an annotation.
      The summaries still say "printed at 300 dpi" for drawings, which holds for those
      rendered.
- [x] **Variable data on cards and sheets** (the user's request, 2026-12-13): numbering and a
      CSV merge, free text fields, and an editor in the window that drags them in the
      preview, for grids (a card for each row) and photos (a sheet for each row).
      Done in `core/datatable` and `core/fields`: `parseCsv()` reads UTF-8 with or without a
      byte order mark, the separator (comma, semicolon or tab) from the header row, quotes
      with `""` and line breaks inside them, at most 10 000 rows. `TextField` is a box on
      the piece standing upright, in points from its top-left corner, with a font family,
      size, bold, italic, an RGB colour (core has no `QColor`), alignment and `TextFit`
      (shrink, wrap then shrink, or clip); `Numbering` (start, step, digits) and the picture
      column make `FieldSettings`, `LayoutPreset::fields`. `fieldText()` expands `{n}`,
      `{n:000}` and `{Column}` (the exact name, then in any case), `{{` and `}}` for braces;
      a placeholder of a column the table lacks stays as written, so the misspelling shows,
      and `missingColumns()` names it. `presetLayout()` takes `PieceData`: with a table each
      row is one piece, a grid's cell (the copies do not count) or a photo's sheet, showing
      the row's own picture (after the images given, `images.size() + i`) or the first
      image; a grid whose backs are the last image keeps it as every row's back, backs in
      pairs go with no table. Without a table the fields go on every piece, numbered as a
      grid's copies make them, or for photos from `PieceData::firstPiece`, so batches number
      their sheets one after another. Fields become `PictureText` (now with a family,
      italic, a colour and `TextFit`) placed by `pieceToSheet()`, turned with the piece and
      clipped to its trim; render fits the text, as only it measures, draws black as
      `SheetColours::ink` and white as the paper, and converts other colours through
      `SheetColours::convert`, which a CMYK PDF sets to the new
      `ColourConverter::toCmyk(QColor)`; `missingFontFamilies()` names fonts the computer
      lacks, which Qt replaces with a default one. `batch/data` reads a data file for a
      preset: the table and each row's picture, relative to the CSV's folder and read once
      however many rows name it; a picture that cannot be read leaves its row the image of
      the list. Presets keep `"fields"`, `"numbering"` and `"pictureColumn"` (limits in
      `core/preset.h`), job files the data file as `"data"` (version 3, only then), and
      `BatchSpec::dataPath` makes one document of every row named after the data file;
      missing columns and pictures are problems of a batch, missing fonts notes. The
      window's *Variable data* group has the data file, the picture column, the numbering
      and the list of fields with the chosen one's settings, *Insert* for the number and the
      columns; `PagePreview` draws the boxes on the first piece of the sheet shown and moves
      and resizes them with the mouse within the piece, a whole drag one step of the undo
      history. Each field's settings are settings of their own (`data/field1/x`), so that
      undo names a step after its control. The command line takes `--data` for grid, photo
      and batch and `--fields` (a preset's fields, numbering and picture column) for grid and
      photo, as fields are made in the window and kept in presets; `--copies` does not go
      with `--data`. Pieces need a picture: blank cards take a white image.
- [x] **Release `v0.6.0`** (the user's request, 2026-12-13): booklets, variable data and
      vector drawings, with the shared limits, keys, warnings, names and printing of the
      window, the command line and batches. Version 0.6.0 in CMake, its section in
      `CHANGELOG.md` and its release in the AppStream metadata; the website's download links
      point at it.
- [x] **Saturation in the image editor** (the user's request, 2026-12-13): `ImageTones`
      gained `saturation` (-100 to 100), a mix of the three channels from
      `saturationMix()`: each colour drawn towards its grey (Rec. 709 weights) or pushed
      away from it, -100 grey, 100 twice as far, greys unchanged. `withTones()` applies it
      after the levels; a CMYK picture mixes its cyan, magenta and yellow (rows that add up
      to 1 mix inks as they mix light) and keeps its black, a grey one stays as it is. *Edit
      Image* has a *Saturation* row under the tones, the command line `--saturation`, and
      job files write `"saturation"` as version 4, only when it is set, so that older
      versions refuse a job they would print without it.

## Phase 8: finishing touches and more print checks

Proposed on 2026-12-13, when Phase 7 was done; the user chose to go on with the program
before the Flathub and winget listings. The steps are independent, each built at the same
time by its own agent.

- [x] **Summaries name drawings as vectors**: the summaries say "printed at 300 dpi" for
      drawings that stay vectors in the output. Say that they are vectors, sharp at any size,
      and keep them out of the lowest resolution and its warning, in the window, on the
      command line and in batch reports; drawings that are rendered keep their resolution.
      Done: `keepsVectors()` (`render/vectoroutput`) is the one place that decides whether
      an output, `render::Output` (an RGB or a CMYK PDF, or a printer), keeps a drawing as
      vectors, from its tones and what its file allows, `DrawingVectors` read by
      `drawingVectors()` (an SVG drawing that Qt SVG draws wholly as vectors, a PDF page that
      qpdf reads at Qt PDF's size); `mayKeepVectors()` says it without reading the file.
      `printImages()` asks it, now told the output, so printers get PDF pages rendered
      straight away, and so do the summaries. `GridImage::keepsVectors` carries the answer
      into core: `imageResolutions()` takes the print resolution and gives a drawing kept as
      vectors none, and one that is rendered the print resolution, or less where
      `drawingRenderSize()` holds a poster beyond 1.8 m² at 300 dpi to 256 megapixels, which
      then warns like a soft photo; `drawingRenderSize()` and `kMaxDrawingPixels` moved into
      core for it, beside `imagePixelsNeeded()`, which `printImages()` shares. The window
      reads what the file allows with the image (`ImagePreview::vectors`) and decides for the
      PDF of the Paper group's colour, as printing lays out again on the printer's paper
      anyway: the summary says "Vector drawing, sharp at any size" or "Vector drawing,
      printed at 300 dpi", the image list "Vector, printed at 300 dpi" for a rendered drawing,
      and both follow a change between RGB and CMYK or of the tones. `batch::layoutImage()`
      and `jobData()` take the `BatchOutput`, so a batch for a printer counts PDF pages as
      rendered. The command line says "vector, sharp at any size" or "vector, printed at
      300 dpi", and grids and booklets of drawings for a press "300 dpi or finer" instead of
      "vector". The rule for CMYK PDFs is still that they render every drawing.
- [x] **PDF pages as vectors in CMYK PDFs**: a page whose content paints only with
      DeviceCMYK, DeviceGray, ICC-based and spot colours goes into a PDF/X-4 unchanged, as a
      form XObject, as it does in RGB PDFs. A page with DeviceRGB content is still rendered
      and converted with the output profile, so the file stays PDF/X-4 (the user's choice,
      2026-12-13).
      Done in `render/pdf_cmyk`: `checkPdfPageForCmyk()` reads the page as it is placed,
      annotations flattened (`readPdfForPlacing()`, shared with `PdfPageUnderlay`), and walks
      its content streams with qpdf's parser and every resource it reaches, recursively:
      form XObjects, transparency groups and soft masks, patterns, shadings, images, inline
      images with their abbreviations, Type 3 glyphs, fonts and graphics states. It passes
      DeviceCMYK, DeviceGray, ICC-based (profiles 2 to 4.1, of the colours `/N` says),
      CalGray, CalRGB, Lab and spot colours not built on DeviceRGB, and gives the first
      obstacle otherwise (`PdfCmykObstacle`): DeviceRGB anywhere (`rg`, `RG`, colour spaces
      used or not, inline `/RGB`, Indexed bases, spot alternates, DeviceN process colours,
      blending spaces), other colour spaces, fonts not embedded, transfer functions,
      halftones, black generation and undercolour removal, unknown blend modes and
      rendering intents, layers, and PostScript, reference XObjects, OPI, alternate and
      interpolated images, external streams, LZW, `BX`/`EX` and unknown operators, JPEG
      2000 without its colour space, PDF 1.6's limits, loops, and content qpdf warns about.
      It returns the spot colours too (`PdfCmykCheck::spots`). The rule is part of
      `keepsVectors()`: `drawingVectors()` fills `DrawingVectors::cmyk` and `spots`,
      `Output::CmykPdf` keeps such PDF pages, so the summaries say "sharp at any size" for
      them, `printImages()` hands them out with `VectorPicture::cmyk` and renders a page whose
      spot colour of one name is defined otherwise than an earlier page's
      (`spotColoursAgree()`), and `exportPdf()` hands them to `writePageBoxes()` as in RGB
      PDFs. Their CMYK values pass as they are, taken as already in the output profile like
      CMYK pictures without one. `tst_pdfcmyk` checks 109 hand-made pages, `tst_vectors`
      that the CMYK fixture `data/vector/cmyk.pdf` goes in as a form XObject with its spot
      colour, agrees with its rendering, and separates with Ghostscript's `tiffsep` into
      exactly its inks, that a page with `rg` is rendered, and that a second definition of a
      spot colour is; `check_pdfx.cmake` takes `FORMS` for the command line's grid of it.
- [x] **More booklets**: right to left binding, a page size of one's own, and sheets of more
      than two pages a side (quarto and up), which *Booklet mode* left for later.
      Done in `core/booklet`: `BookletSpec::folds` (`kMinFolds` to `kMaxFolds`) folds each
      sheet once (folio, two pages a side), twice (quarto, four) or three times (octavo,
      eight), every fold across the one before, the last the spine; `foldedPages()` gives the
      columns × rows of pages on a side (2 × 1, 2 × 2, 4 × 2) and `pagesPerSheet()` the pages
      of a sheet, which `bookletPages()` now makes the pages up to. `imposeBooklet()` derives
      where each page goes from unfolding the folded sheet, a stack of leaves read from the
      top (no tables): the spine opens at the left, the head at the top, the first fold of an
      octavo at the right, each opening turning the top half of the leaves over the edge,
      mirrored. That gives the common schemes (quarto 5 4 upside down over 8 1, back 3 6 over
      2 7; octavo 5 12 9 8 over 4 13 16 1, back 7 10 11 6 over 2 15 14 3), heads to heads with
      the top row turned 180°, and nests folded sheets into signatures as before.
      `BookletSheet` now holds the pages of each side row by row and, for each, the leaves
      wrapped round its leaf at the spine and at the head fold. `BindingEdge::Right` mirrors
      the columns of both sides for books read right to left. Creep (`bookletCreep()`) counts
      every fold of paper round a leaf at a fold: at the spine the nested sheets and the
      sheet's own layers (a quarto's inner pair of leaves moves one thickness, the sheet
      inside it two and three), at the head an octavo's inner pair one thickness, at a first
      fold nothing; pages move toward the spine and the head fold by it, and what passes a
      fold is cut off there. `BookletSpec::pageSize` is the trimmed page, turned to the pages'
      shape: each page lies against the spine of its part of the sheet (the folded sheet,
      `BookletPlan::foldedSize()`), the sheet folds in exact halves, and the folded sheet is
      trimmed to the page at the head, the foot and the fore-edge. In one row the page is
      centred between the top and bottom margins; in two it lies `headTrim` from the head
      fold, centred in its part where the margins, the bleed and the marks at its foot let
      it and else nearer the fold, at least the bleed away, the row above mirroring the row
      below. A page larger than the folded sheet, or than its margins and bleed leave, is an
      error (marks make do with the room left); Auto takes the orientation whose folded sheet
      is nearer the page's shape. Without a size the page is as large as its part holds,
      as before. Pictures bleed at the head and between pages facing across a cut fold only
      as far as the fold; crop marks go round the pages of a side as one block with marks in
      line with the cuts inside it (`cutMarks()` per side, so rows that creep differently
      keep their own), fold marks at the ends of every fold that is not a cut.
      `foldingNote()` says how to fold, in the summary and batch reports. Presets keep
      `"bindingEdge"`, `"folds"` and `"pageSize"` (limits `kMinBookletPageSide` and
      `kMaxBookletPageSide`), each only when set, and job files that use them are version 4.
      The Booklet tab has *Folds*, *Bound at* and *Page size* (a list and a custom width and
      height), the command line `--folds`, `--binding-edge` and `--page-size`, and the
      built-in preset "A6 booklet, quarto, on A4". Folds beyond three (16mo and up), which
      the unfolding would give but A4 and Letter sheets make too small, and mixed schemes
      such as a quarto inset into a folio are left out.
- [x] **Total ink coverage**: CMYK output checks the ink of pictures that pass into it as
      CMYK unchanged against a limit, a setting whose default comes from the output profile,
      and marks those over it in the image list, the summary, on the command line and in
      batch reports. An option brings them within the limit through the output profile
      (CMYK to Lab and back) (the user's choice, 2026-12-13).
      Done (ADR 0003, *Ink coverage*): `render::passesUnchanged()` tells the pictures
      `toCmyk()` leaves as they are, CMYK without a profile or with the output profile.
      `render::loadInkSample()` reads such a picture as the window reads a thumbnail, at most
      384 px (`kInkSampleSide`), and `render::inkMap()` makes a `core::InkMap` of it with its
      tones, C + M + Y + K in percent for each pixel. `core::placementCoverage()` gives the
      most ink any square of 1 mm on the sheet (`kInkSquareSide`), or one cell where a cell
      is larger, gets on average in the part of the map a placement shows, straightened and
      turned placements included; `imageCoverages()` the most of each image in a layout,
      `overInkLimit()` those over the limit in whole percent, so isolated pixels and thin
      lines do not count. The limit is `ColourSettings::inkLimit` (100 to 400 %, presets'
      `"inkLimit"`), or when 0 the profile's own, `OutputProfile::inkLimit`, estimated with
      lcms2 from the darkest colours its tables give: 330 % for FOGRA39, 300 % for FOGRA47,
      which no converted picture exceeds. `ColourSettings::reduceInk` (`"reduceInk"`; job
      files that use it are version 4) reduces the pictures over the limit in
      `printImages()`, whose conversion now gets the picture's index
      (`cmykConversion(converter, reduced, limit)`): `ColourConverter::reduceInk()` takes
      them through the output profile to itself with lcms2's black-preserving relative
      colorimetric intent, so black text stays black ink alone and colours within the
      limit keep their inks, then cuts cyan, magenta and yellow where a lower limit is still
      exceeded. The window's *PDF colour* group has *Ink limit*, following the profile until
      set, and *Reduce ink over the limit*; the image list shows "Ink 400 %, over 330 %"
      and the warning icon on such a picture (no warning once it is reduced), and the
      summary names up to three, with their ink, as over the limit or reduced.
      `BatchReport::inkImages` lists them in the batch report, or its notes when reduced,
      and the command line warns after its summary line or notes the reduction, with
      `--ink-limit` and `--reduce-ink`. PDF pages are left out: Qt PDF renders them only to
      RGB, so the ink of those that go into a CMYK PDF as vectors is not known; the
      window's summary names them as not checked (`vectorInkNote()`, by
      `render::keepsVectors()`).
- [x] **Label sheet templates**: built-in templates of common label sheets for Grid mode,
      named by their size and count with the manufacturers' codes they match, such as
      "A4, 21 labels 63.5 × 38.1 mm (L7160)" (the user's choice, 2026-12-13), which set the
      paper, margins, label size and gaps; with variable data they print address labels from
      a CSV file.
      Done: a grid could only centre its cells inside one margin, so a third kind of cells,
      `GridCells::Placed`, puts `columns` × `rows` cells of `cellSize` with the gaps between
      them at `GridSpec::firstCell`, measured from the sheet's top-left corner, where
      `planGrid()` refuses them unless they and their bleed lie inside the margins; they do
      not turn, and Automatic orientation keeps the sheet upright where they fit. Presets
      write them as `"cells": "placed"` with `"columns"`, `"rows"`, `"cell"` and
      `"firstCell": {"left", "top"}` (versions that predate it refuse them, as contact
      sheets do), and job files with placed cells are version 4. `core/labels` holds the
      table: `LabelSheet` keeps each sheet as its maker publishes it, in millimetres for A4
      and inches for Letter (paper, label size, columns, rows, the first label's top and
      left margins, pitch across and down, the codes laid out alike), and gives points;
      `labelSheets()` lists 20 A4 and 7 Letter sheets, `findLabelSheet()` finds one by any
      code (with or without the maker's name, in any case) or by its `key()` such as
      `a4-21-63.5x38.1mm`, `labelSheetName()` names it through `tr()` with `%n` and the
      locale's decimal separator, `applyLabelSheet()` lays a preset out on it (paper upright,
      the narrowest paper beside the labels as the margin, placed cells, no bleed, no marks,
      no turning) and `labelSheetOf()` recognises the sheet a preset's grid lays out to a
      hundredth of a point. The A4 geometry comes from Herma's die-cut drawings
      (`herma.co.uk`, *Stanzvorlage* of each article), the Avery and Avery Zweckform codes on
      it from LibreOffice's label database where it lays the sheet out the same to 0.1 mm
      (Avery's own pages refuse to be read by a program); the Letter geometry from Avery's
      Word and PDF templates (`avery.com`, whose pages list the codes sharing a template),
      checked against LibreOffice. gLabels, read too, disagrees with the makers on most of
      these sheets. Left out for want of a maker's figures that a second source confirms:
      Avery L7159, L7166 to L7169, L7651 and L7656, Herma 4645 and 4254, Avery 5161 and
      5395, and round labels. Unit tests check that every sheet fits its paper, that its
      margins match on opposite sides (every layout listed is symmetric), that the grid puts
      every cell on its label and that keys, codes and names find and name the right sheet.
      The Grid tab has *Label sheet*, the sheets by paper with their codes as tooltips:
      choosing one is a step of the undo history that sets the paper, orientation, margin,
      bleed, marks and cells, and the box shows the sheet the settings lay out or *None*
      once any of those differ (`ModePanel::adoptInput()` keeps it in step, with or without
      images); the copies, filling, backs, text and fields stay. *Cells* has *Size and place
      (labels)*, which shows the columns, rows, width and height and *First cell* from the
      left and the top. The four label presets keep their names and keys and are laid out by
      their templates. The command line takes `grid --labels <code or key>`, which refuses
      `--paper`, `--orientation`, `--cell`, `--columns`, `--rows`, `--gap`, `--row-gap` and
      `--mixed` and takes `--margin`, `--bleed`, `--registration-marks` and `--cut-lines` as
      asked, and `labels` lists the sheets with their keys and codes. With `--data` and
      `--fields` each row of a CSV file of addresses goes on a label of its own: `tst_batch`
      checks the labels' places and each address on its label, and the command line tests
      print 25 addresses from `tests/data/variable` on a sheet and a half.
- [x] **Release `v0.7.0`** (the user's request, 2026-12-13): label sheets, more booklets,
      PDF pages as vectors in CMYK PDFs, total ink coverage, vectors named in the summaries and
      saturation in the image editor. Version 0.7.0 in CMake, its section in `CHANGELOG.md`
      and its release in the AppStream metadata; the website's download links point at it.
- [x] **Mirroring in the image editor** (the user's request, 2026-12-24): `ImageAdjust` gained
      `mirror` (`Mirror`: horizontal, vertical or both), applied after the straightening and
      before the turns, and `mirrored()` mirrors the picture as it shows, turned or not, its
      crop with it. `rotationDegrees()` and `rotatedTo()` count the angle as shown, so that
      clockwise stays clockwise on a mirrored picture. `storedShare()` still gives the share
      of the picture before it is mirrored, so reading pictures in parts, resolution and ink
      need nothing new; `Placement::mirror` carries the rest, and `drawPlacement()` and
      `pictureTransform()` mirror about the middle of the drawn rectangle, vectors included.
      The Image menu and *Edit Image* have *Mirror Horizontally* and *Mirror Vertically*, the
      command line `--mirror`, and job files write `"mirror"` as version 5, only when a
      picture is mirrored, so that older versions refuse a job they would print unmirrored.
- [x] **Release `v0.8.0`** (the user's request, 2026-12-24): mirrored pictures. Version 0.8.0
      in CMake, its section in `CHANGELOG.md` and its release in the AppStream metadata; the
      website's download links point at it.
- [x] **Recently opened files** (the user's request, 2026-12-25): `app/recentfiles` keeps the
      last ten images and the last ten jobs in the settings file (`recent/images` and
      `recent/jobs`), written at once, so that several windows share them. Each kind has a
      list of its own, as a folder of photos would push the jobs out. `openImage()`,
      `addImages()`, `openJob()`, files dropped on the list and jobs saved from the menu are
      remembered; the images of a job are not, and the pages of a PDF count as its file.
      *Open Recent* is filled when the File menu opens and does not look at the files, which
      may be on a slow network drive; one that is gone leaves the list when it is chosen.
