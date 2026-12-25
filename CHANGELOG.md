# Changelog

What each release of Prokrustes changed. The section of a version is also the text of its
GitHub release, so every `v*` tag needs one here first. Changes not yet released go under
"Unreleased", which becomes the version's section when it is released.

## Unreleased

- **Recently opened files.** *Open Recent* in the File menu lists the last ten images and the
  last ten job files, the latest first, and keeps them between runs: an image opens in place
  of those in the list, a job as it was saved. Files of the same name show their folders, a
  file that is gone leaves the menu once it is chosen, and *Clear List* empties it.
- **No gap under short tabs.** The tabs of the modes are as high as the settings of the
  current one, so the paper settings follow right below, on *Photo* too.

## 0.8.0 — 2026-12-24

Mirrored pictures: any picture can be mirrored left to right, top to bottom or both, for
transfers and prints seen from behind, and PDF pages and SVG drawings stay vectors.

- **Mirroring pictures.** *Mirror Horizontally* (Ctrl+Shift+H) swaps the left and right of
  the current picture, *Mirror Vertically* (Ctrl+Shift+V) its top and bottom, in the Image
  menu and in *Edit Image*, as the picture shows, turned or not; the crop stays on the same
  part of it. Mirrored PDF pages and SVG drawings stay vectors, and texts on pictures are not
  mirrored. The command line takes `--mirror horizontal`, `vertical` or `both`, before
  `--rotate`; job files keep it (format version 5, used only when a picture is mirrored).

## 0.7.0 — 2026-12-13

Label sheets, more booklets and ink for the press: the Grid tab lays out 27 common sheets
of labels exactly, booklets fold twice or three times and bind at the right, CMYK PDFs keep
print-ready PDF pages as vectors with their inks and check and reduce the ink of CMYK
pictures, and the image editor sets saturation.

- **More booklets.** Booklets fold each sheet once, twice or three times: four pages to each
  side of a sheet folded twice (a quarto, such as A6 pages on A4) or eight to a sheet folded
  three times (an octavo), heads to heads with the top row upside down, as printers impose
  them; the summary says how to fold them and that the head is cut open. A booklet can be
  bound at the right, for Hebrew, Arabic or manga, its page order and sides mirrored. Pages
  can have a size of their own, such as A6 pages folded once on A4, against the spine and
  trimmed at the head, the foot and the fore-edge, with a clear message when they do not fit.
  Creep now counts the layers of a sheet folded more than once. The Booklet tab has *Folds*,
  *Bound at* and *Page size*, the command line `--folds`, `--binding-edge` and `--page-size`,
  and the built-in preset "A6 booklet, quarto, on A4"; job files keep them (format version
  4, used only when they are set).
- **Label sheets.** The Grid tab chooses a sheet of labels from a list of 27 common ones,
  20 A4 sheets by Avery, Avery Zweckform and Herma and 7 Letter sheets by Avery, named by
  their paper, number and size of labels and the makers' codes, such as "A4, 21 labels
  63.5 × 38.1 mm (L7160, Herma 4677)". It sets the paper, the margin and cells exactly where
  the labels are, as the makers' templates place them, with no bleed and no marks; the box
  says *None* again once a setting no longer matches a listed sheet. The cells can also be
  placed by hand, *Size and place (labels)*: columns and rows of a size, the first at a
  distance from the sheet's left and top edges, for a sheet that is not listed. With a CSV
  file of addresses and text fields, each address goes on a label of its own. The command
  line takes `grid --labels L7160` (any code listed, or a key) and `labels` lists the
  sheets; presets and job files keep placed cells (job files as format version 4).
- **PDF pages stay vectors in CMYK PDFs.** A print-ready page that paints only in CMYK, grey,
  ICC-based and spot colours goes into a PDF/X-4 for a press as it is: sharp at any size,
  its CMYK values and spot colours unchanged, taken as already in the output profile like
  CMYK photos without one. A page with any RGB in it, a font that is not embedded or
  anything else a PDF/X-4 refuses is rendered and converted with the output profile, as
  before, so the file stays PDF/X-4. The summary, the image list and the command line say
  which.
- **Summaries tell vectors from pixels.** A drawing that stays vectors in the PDF is named
  so, sharp at any size, in the summary, the image list and on the command line, where they
  said "printed at 300 dpi". A drawing that is rendered, in a CMYK PDF, with its tones
  changed or for an SVG drawing with filters, masks or transparency, shows the resolution it
  is rendered at and counts towards the lowest resolution of a grid or a booklet; on a poster
  so large that 256 megapixels hold it below the limit, it is warned about like a soft
  photo, in the window, on the command line and in batch reports.
- **Total ink coverage.** CMYK PDFs check the ink of pictures that go into them as they are,
  CMYK pictures without a profile or with the PDF's own: cyan, magenta, yellow and black
  added up over any square millimetre of the print, so that single pixels and thin lines do
  not count, against an ink limit in *PDF colour*. The limit is the profile's own unless you
  set another: 330 % for ISO Coated v2, 300 % for PSO Uncoated. Pictures over it get a
  warning in the image list ("Ink 400 %, over 330 %"), in the summary, in batch reports and
  on the command line. *Reduce ink over the limit* brings them within it through the
  profile, keeping black text black ink alone, and the summary says which it reduced;
  pictures within the limit keep their inks exactly. The command line takes `--ink-limit`
  and `--reduce-ink`; presets keep both, and job files that reduce the ink are format
  version 4. PDF pages are not checked, as their CMYK ink cannot be measured.
- **Saturation in the image editor.** *Edit Image* sets how colourful a picture is, next to
  its brightness, contrast and gamma: from -100, black and white, to 100, colours twice as
  strong, seen as the slider moves. Greys stay grey; a CMYK picture keeps its black. The
  command line takes `--saturation`, and job files keep it (format version 4, used only
  when an image has it).

## 0.6.0 — 2026-12-13

Booklets, variable data and sharp drawings: a fifth mode imposes pages for folding and
binding, grids and photos print numbers, names and a card or sheet for each row of a CSV
file, and SVG drawings and PDF pages stay vectors in PDFs.

- **Booklets.** A fifth tab, Booklet, makes every image of the list a page of a booklet, in
  order, PDF pages included: two pages to each side of a sheet, each sheet followed by its
  back, for printing on both sides and folding down the middle. The printer is set to turn
  the paper over on the short edge of the landscape sheets, so that both sides come out
  upright. Saddle stitched, every sheet nested in the next, or in signatures of a few sheets
  each for sewing or glueing; blank pages that make up the last sheet go before the last
  page, so that it stays the back cover. A paper thickness moves the pages of the inner
  sheets toward the fold for creep, so that every page keeps its outer margin once the edge
  is trimmed. Pages are as large as half the sheet holds inside the margins, against the
  fold, so A5 pages print on A4 at their size without margins; crop marks go round both
  pages of a side, with room kept for them, and fold marks at the ends of the fold. The
  summary says how many pages, sheets and signatures there are, how the paper turns over,
  where the blanks go and which pages have another shape than the first. The built-in preset
  "A5 booklet on A4", `prokrustes-cli booklet` with `--binding`, `--sheets-per-signature` and
  `--paper-thickness`, and batches, which make one booklet of all their images.
- **Variable data: numbers, names and a card for each row.** Grids and photos can print
  text fields on every card or sheet, in the new *Variable data* group: as many as you
  like, each with its own place and size on the piece, any font of the computer (the PDF
  carries it), size, bold, italic, colour, alignment, and what happens to text too long for
  its box: it shrinks, wraps first, or is cut off. Drag a field in the preview to move it,
  or its edges and corners to resize it; it turns with a photo turned to fit its cell. A
  field may show the piece's number, `{n}`, or `{n:000}` with zeros in front, numbered from
  any start in any step, and the values of a CSV file, `{Name}` for the column Name (`{{`
  and `}}` write braces). With a data file, each of its rows is one card of the grid,
  instead of the copies, or one sheet of the photo, such as name badges, tickets or
  certificates; a column can name each row's picture, such as a guest's photo on a badge.
  The summary says "24 cards from names.csv on 3 sheets", which numbers the pieces get,
  and which columns, pictures or fonts are missing. Presets keep the fields and job files
  the data file; on the command line `--data names.csv` takes a data file for grid, photo
  and batch, and `--fields` the fields of a preset. In a PDF for a press a field's colour
  is converted with the CMYK profile, and black stays black ink alone.
- **Memory of the preview.** The soft proof and the tones of the preview no longer keep a
  copy of every picture they were shown on: switching between photos in the Poster or Photo
  tab with the soft proof on took about 11 MB more each time, up to several gigabytes; the
  copies now share 128 MB and the oldest go first.
- **Batches print as the window does.** A batch sent to a printer now prints at actual size
  on CUPS, where the printer may have scaled it to fit the page; keeps clear of what the
  printer cannot print on the way each sheet lies, where a landscape sheet could lose a strip
  on a printer with a wider margin at one end of the paper; and starts from the printer used
  last and remembers it, as printing from the window does.
- **The same warnings everywhere.** The command line now says, as the window's summary
  does, when the margins leave out crop or registration marks and when `--sheets` parts a
  sheet from its back; batches list photos whose captions leave the date out and marks left
  out under "Worth knowing". The summary no longer says that crop marks are left out when a
  poster has an assembly sheet, which has no piece to cut, and says so for a grid's
  registration marks too.
- **The same file names everywhere.** A PDF is named the same way by the window, the command
  line and batches: after the picture, or for a grid or contact sheet of several pictures
  after their folder, or after the PDF they are pages of. The command line used to name a
  grid of several files after the first one, and batches named a grid of one picture after
  its folder.
- **The same limits and keys everywhere.** The window, the command line and preset files now
  take the same range for every setting (core/preset.h): up to 50 columns or rows in a grid,
  30 on a contact sheet, 50 sheets across or down for a poster, 999 copies, margins up to
  100 mm, bleed up to 20 mm, backs moved up to 20 mm, and so on. A preset or job file beyond
  them is refused with the limit named, where the window used to cut the value down without a
  word and save it so; the command line refuses what it used to take without a limit.
  `--orientation` and the other keys take any case, as preset files do, `--align` takes all
  nine positions a preset file can name, and the Photo tab and the caption list show all
  nine too, so a preset's position is no longer left out. Preset files take "fill" for the
  copies in any case.
- **Drawings stay sharp.** SVG drawings and pages of PDF files now go into PDFs as vectors
  instead of pictures rendered at the print resolution: a poster from a logo, or a sheet of
  business cards from a print-ready PDF, keeps its text and lines sharp at any size, and the
  file is a fraction of the size (a 3 m poster from a business card's PDF: 170 KB instead of
  7 MB). Crop marks, cut lines, captions and the watermark stay on top, and crops, bleeds and
  turns work as before. SVG drawings print as vectors on printers too. Drawings are still
  rendered as before in CMYK PDFs for a press, with brightness, contrast or gamma changed,
  for SVG drawings with filters, masks, patterns or transparency, and for PDF pages sent to a
  printer.

## 0.5.0 — 2026-12-13

Very large pictures: a poster or print from a scan or panorama of hundreds of megapixels now
needs a fraction of the memory, and pictures too large to print before print.

- **Very large pictures.** Scans, panoramas and other pictures of hundreds of megapixels
  print without being held in memory whole. Previews, thumbnails and small prints read a
  large JPEG, PNG or TIFF at the size they need, and posters read a large picture a band at a
  time: a 2 m poster from a 20 000 × 15 000 px picture now takes about 300 MB of memory
  instead of 1.25 GB, and one from a 40 000 × 30 000 px picture, which could not be printed
  before, about 350 MB. Building Prokrustes now needs libpng and libtiff.

## 0.4.0 — 2026-12-12

Both sides of the paper and text on the photos: business cards and postcards with a back that
lands behind its front, captions with the file name, the day a photo was taken or your own
text, and a watermark across proofs.

- **Backs for two-sided printing.** *Backs* on the Grid tab, or `--backs` on the command
  line, prints a back behind every photo of a grid on the other side of the paper: the last
  image behind all the others, such as the back of a business card, or every second image
  behind the one before it, such as the two pages of a card's PDF. Each sheet is followed by
  its back, laid out so that every back lands behind its front whether the printer turns the
  paper over on its long edge or its short one (*Turn over on*, `--flip`), and reads upright
  when the cut card is turned over sideways. *Move backs* (`--back-offset`) makes up for a
  printer that prints the second side off. Printing sets the printer to print both sides,
  PDFs ask viewers to, the image list marks the backs, and the summary warns when the sheets
  chosen to print part a front from its back. Presets and job files keep the setting as
  `backs`.
- **Captions and watermarks.** The new *Text* group puts a caption on every photo of a photo
  or a grid: its file name, the day it was taken as the camera wrote it in the file (JPEG,
  TIFF, PNG, WebP, HEIC, AVIF and JPEG XL), both, or your own text such as a copyright, at the
  top or bottom of the photo, white, black or black on white. It stands upright on the photo
  even where the photo is turned to fit its cell, so it reads right on the cut print. A
  *Watermark* such as PROOF runs across every photo, contact sheets included, corner to
  corner, white or black and as opaque as you like. In a CMYK PDF the text is black ink
  alone. On the command line: `--caption`, `--caption-text`, `--caption-at`,
  `--caption-size`, `--caption-colour`, `--watermark`, `--watermark-colour` and
  `--watermark-opacity`; presets and job files keep them as `caption` and `watermark`.

## 0.3.0 — 2026-12-12

The first release as Prokrustes, the new name of BleedBuddy: photos straight from a phone in
HEIC and AVIF, and grids that lay cells both ways on one sheet when that fits more.

- **BleedBuddy is now Prokrustes.** Another product, a paid web service that adds bleeds to
  PDFs, had the name BleedBuddy first, so the project took a name of its own. The programs
  are `prokrustes` and `prokrustes-cli`, job files end in `.pkjob`, and the application id is
  `cz.miloslavbrada.Prokrustes`. Settings, presets and jobs of BleedBuddy do not carry over.
  The sections below this one describe releases made under the old name.
- **Cells both ways on one sheet.** *Mix portrait and landscape cells* on the Grid tab, or
  `--mixed` on the command line, lays some cells of a print size the other way, in a second
  grid beside the first, when that fits more on a sheet: three 10 × 15 cm photos on A4
  instead of two, six on A3 instead of four. On each sheet, photos take the cells that lie
  their way where they can, so fewer of them print turned. One cut right across the sheet
  parts the two grids, so a guillotine still cuts every photo, and each grid has its own
  crop marks and cut lines. Presets and job files keep the setting as `mixedOrientation`.
- **HEIC and AVIF pictures.** Photos straight from a phone, HEIC from an iPhone or AVIF, open
  like JPEG files, turned the way they were taken and in their own colours. The AppImage and
  the Windows installer bring the HEIF and AVIF plugins of KDE's KImageFormats, with libheif
  and libavif; other builds read them where KImageFormats is installed.
- **Fixed:** an image added and taken back with Undo before it had been read could, now and
  then, stay "Reading…" for good after Redo.

## 0.2.0 — 2026-12-12

Fewer wasted sheets and more to print from: images that would print soft are named before
they do, a single sheet can be printed again, posters get an assembly sheet, a grid repeats
an image for business cards and labels, PDF pages and SVG drawings print sharp at any size, a
simple editor straightens and tones pictures, and every change can be undone. The Windows
installer is signed.

- **Soft images are named.** The image list shows the resolution each image prints at and
  marks those below a limit, by default 150 dpi (*Warn below* in the Paper settings, kept in
  presets and job files as `minDpi`); the summary names them. Batches list them in their
  report, and the command line warns about them, with `--min-dpi` for another limit. A
  lower print resolution is the limit instead. Contact sheets, an overview, are not checked.
- **Only some sheets.** *Print* under the preview takes the sheets to export and print, such
  as `1-3, 5` or the name printed on a poster sheet, `B3`, for the one that came out wrong;
  empty prints them all. The command line has `--sheets` for the same.
- **About BleedBuddy shows the logo**, large and sharp on high-resolution screens.
- **Assembly sheet for posters.** An optional last sheet shows the whole poster small, the
  part each sheet carries outlined and named ("B3"), and where neighbours overlap
  (*Assembly sheet* on the Poster tab, `"assemblySheet"` in presets, `--assembly-sheet`).
- **A simple image editor.** *Edit Image* (formerly *Crop*) turns the picture by any angle in
  degrees, to straighten a horizon, and sets its brightness, contrast and gamma, seen as they
  change; the crop keeps the shape of the print as before. A straightened picture is cut to
  the largest rectangle of its shape, so no corner stays empty. Job files keep the edits
  (format version 2, used only when a job has them); the command line has `--rotate` with
  any angle, `--brightness`, `--contrast` and `--gamma`.
- **Signed Windows installer.** The installer, its uninstaller and both programs are signed
  with the project's own certificate, `BleedBuddy-code-signing.cer`, which comes with the
  release. Added to the computer's trusted root certificates, as the website explains, it
  makes Windows name Miloslav Brada as the verified publisher.
- **Step and repeat.** A grid can print each image several times, or a whole sheet of it,
  for business cards, ID photos and labels (*Copies* on the Grid tab, `"copies"` in presets,
  `--copies`). The gap between rows can differ from the one between columns, as on most
  label sheets (`"rowGap"`, `--row-gap`). New built-in presets: business cards 85 × 55 mm,
  ID photos 35 × 45 mm on 10 × 15 cm, and label sheets Avery L7160, L7163, 3474 and 5160
  with their Herma twins.
- **PDF and SVG as sources.** PDF pages and SVG drawings go into the image list like photos
  and are rendered at the print resolution, so a poster from Canva or Inkscape stays sharp
  at any size and never gets a warning about resolution. Each page of a PDF is an image of
  its own (`"page"` in job files, `file.pdf#page=2` on the command line). A page exported
  with a bleed starts cut at its TrimBox: the cut lands on the trim, and the bleed comes
  from the artwork beyond it, also for business cards side by side with one cut between.
- **Undo and redo.** *Edit › Undo* (Ctrl+Z) and *Redo* (Ctrl+Shift+Z) take back and repeat
  images added, opened, removed and moved, their turns and edits, presets, jobs opened, the
  mode and every setting; the menu names the step, such as *Undo Margin*. A setting changed
  several times in a row is one step. Ctrl+Z works in the spin boxes too, and a text field
  takes back its own typing first. Images removed come back as they were, without being read
  again.

## 0.1.0 — 2026-12-12

The first release: posters, photos, photo grids and contact sheets laid out for print, in a
window and on the command line, for Linux and Windows.

### Layouts

- **Posters** tiled across ordinary sheets, with overlap guides and sheet labels for gluing.
  Give the poster's width or height, or the number of sheets and let it grow as large as fits.
- **Photos** at an exact print size (10 × 15 cm, 5 × 7″ and others, or any size), fitted or
  filling the frame, on photo paper or any custom paper size.
- **Photo grids** by rows and columns or by cell size, with gaps, one or two cuts between
  photos and auto-rotation, over as many sheets as the images need.
- **Contact sheets** with the file name and pixel size under each photo.
- Rotation and a non-destructive crop editor for every image.

### Print-ready output

- Bleed, crop marks, cut lines and registration marks; exact MediaBox, TrimBox and BleedBox in
  the PDF.
- CMYK PDF/X-4 for a print shop, with the built-in FOGRA39 and FOGRA47 profiles or the shop's
  own, a rendering intent and black point compensation; a soft proof with gamut warning.
- A print resolution of your choice (300 dpi by default), so a PDF stays as small as the print
  allows.
- Printing at actual size within the printer's margins on each side, and a calibration page
  with a 100 mm square to catch printers that scale.

### Working faster

- Named presets and built-in ones, shared by the window and the command line.
- Batches in the background: a PDF per image, one PDF, or the printer.
- Job files (`.bbjob`) that keep the images, their crops and the settings.
- `bleedbuddy-cli` for every layout and batch, for scripts.
- English, Czech, Polish and Slovak.

### Downloads

- **Linux:** `BleedBuddy-0.1.0-x86_64.AppImage` runs without installing on x86-64 systems from
  Ubuntu 22.04 and Debian 12 on. Make it executable and start it; with `cli` as its first
  argument it runs the command line program.
- **Windows** 10 or newer, 64-bit: `BleedBuddy-0.1.0-x64-setup.exe` installs both programs.
  It is not signed yet, so SmartScreen may warn first (*More info*, *Run anyway*).
