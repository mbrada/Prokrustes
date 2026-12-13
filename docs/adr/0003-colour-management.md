# 3. Colour management: CMYK PDF/X-4 with lcms2

Date: 2026-12-11. Status: accepted.

## Context

Print shops want a press-ready PDF: CMYK for their press, with an output intent that names the
printing condition, usually PDF/X-4. Home and office printers want RGB and do their own
conversion. RGB stays the default; CMYK is a choice for PDFs.

Qt 6.8 brought `PdfVersion_X4`, `QPdfWriter::setColorModel()`, `setOutputIntent()` and
`QImage::Format_CMYK8888`. We checked how they behave in Qt 6.8.3 and 6.11.2, in output and in
`qpdf.cpp`:

- `PdfVersion_X4` writes PDF 1.6, `pdfxid:GTS_PDFXVersion` in the XMP metadata, `/Trapped
  /False` and an output intent `/S /GTS_PDFX` with the profile given to `setOutputIntent()`.
- `ColorModel::CMYK` writes every `QColor` as DeviceCMYK. RGB colours go through Qt's simple
  formula (`Qt::black` becomes `0 0 0 1`); a colour made with `QColor::fromCmykF()` keeps its
  values, so `1 1 1 1` stays registration colour.
- Images keep their own colour model: `Format_CMYK8888` becomes DeviceCMYK and everything else
  DeviceRGB, in the CMYK colour model as well. RGB pictures therefore have to be converted
  before they are drawn.
- Every colour image is compressed as JPEG at quality 94, unless the painter has
  `QPainter::LosslessImageRendering`. CMYK JPEGs are written without inversion; Ghostscript
  reads their values back unchanged.
- Each page starts with `/CSp cs /CSp CS`, and `/CSp` is DeviceRGB in the CMYK colour model
  too, although nothing is painted in it.
- Qt converts images itself with `QImage::convertedToColorSpace()`, but without a choice of
  rendering intent and without black point compensation.

## Decision

- **lcms2** (MIT) converts colours, in `render`. It is a required dependency: Debian
  `liblcms2-dev`, vcpkg `lcms`.
- **Output**: RGB (PDF 1.4, as before) or CMYK as **PDF/X-4**. CMYK output sets `PdfVersion_X4`,
  `ColorModel::CMYK` and an output intent with the chosen profile embedded.
- **Images are converted in the `ImageSource`**, never in drawing code: `printImages()` converts
  each image once after loading it at print size and keeps the converted copy in its cache.
  The source profile is the image's own (`QImage::colorSpace()`), sRGB when it has none or
  lcms2 cannot read it. Transparent pixels are laid on white, the colour of the paper.
  Grey images convert from their grey profile; CMYK images (CMYK JPEGs) from their profile,
  and they pass unchanged when they have none, taken as already in the output profile. Pages
  of PDF files that paint only in CMYK, grey, ICC-based and spot colours pass the same way,
  as vectors with their colours unchanged (ADR 0005, since Phase 8); other drawings are
  rendered and converted. The rendering intent is a choice, relative
  colorimetric by default, and black point compensation is on by default; both are what
  prepress settings commonly use.
- **Profiles**: two free basICColor profiles (zlib licence, the Debian package
  `icc-profiles-free`) are built into the program as Qt resources: *ISO Coated v2*
  (FOGRA39), the default, and *PSO Uncoated ISO12647* (FOGRA47). Any CMYK output profile from a
  file works as well, such as the one a print shop provides. The output intent names a built-in
  profile by its characterisation (`FOGRA39`, registry `http://www.color.org`) and a profile from
  a file by its description; the profile itself is always embedded.
- **Marks**: crop marks, cut lines and registration marks in registration colour (100 % C, M, Y
  and K), labels and guides in black ink only. The colours come with the render options, the
  same for preview and PDF; RGB output uses plain black.
- **No DeviceRGB in CMYK files**: the qpdf post-processing of ADR 0002 also maps `/CSp` to
  DeviceCMYK, since nothing is painted in it.
- **Soft proof**: the preview can show its images through an lcms2 proofing transform (image
  profile, output profile, sRGB screen), optionally with out-of-gamut pixels marked.
  The screen is assumed to be sRGB.
- **Printing stays RGB**: printer drivers expect RGB and convert to their inks themselves.
- **Image size**: `printImages()` already loads each image only as large as its placements
  need at 300 dpi; the resolution becomes an option, so a poster can go lower.

## Alternatives

- **Qt's own conversion**: no rendering intent and no black point compensation, which matter
  for photos with deep shadows and saturated colours.
- **ICCBased CMYK images** instead of DeviceCMYK: with a CMYK output intent DeviceCMYK already
  means that printing condition, and it is what prepress tools expect.
- **Rasterising whole sheets to CMYK**: marks and text would lose their sharp vector edges.
- **Profiles from the system** (`/usr/share/color/icc`): Windows has none of these, and
  built-in ones give the same output everywhere.
- **Lossless images** (`LosslessImageRendering`): a poster from a 50 Mpx photo would grow
  from tens of megabytes to more than a hundred. JPEG at quality 94 is fine for print.

## Consequences

- The profiles add about 3 MB to each program.
- JPEG sources are compressed a second time, at a quality where the loss is not visible in
  print.
- Converting holds an image twice for a moment, RGB and CMYK; images are read one at a time,
  so that stays small.
- No free validator checks PDF/X (veraPDF covers PDF/A and PDF/UA, PDFBox Preflight only
  PDF/A-1b). Tests check the structure with qpdf instead: version, output intent and its
  profile, the XMP version key, nested page boxes, CMYK images and no DeviceRGB, and with
  Ghostscript's `inkcov` device where it is installed, the inks of marks and labels.

## Ink coverage

Date: 2026-12-13. Status: accepted.

Converted pictures get the output profile's separation, which keeps to the total ink the
profile was made for: cyan, magenta, yellow and black added up, about 330 % on coated paper
and 300 % on uncoated. CMYK pictures without a profile, or with the output profile itself, go
into the PDF unchanged (`render::passesUnchanged()`), so they may carry more: a 400 % black
from a layout program, or a file separated for coated paper printed on uncoated, which then
smears, sets off on the next sheet or dries too slowly. The user chose to warn about them and
to offer to reduce them.

- **The measure** (`core/ink.h`): the ink of a picture is the most that any square of 1 mm
  of it (`kInkSquareSide`) gets on average at print size. Paper fails where an area soaks up
  too much ink; isolated pixels, thin lines and small text do not soak it, so they must not
  warn. render reads each picture once and small (`render::loadInkSample()`: at most 384 px
  on its longer side, read smoothly as the window's thumbnails are, so that each pixel is the
  mean of those it covers) and makes an `InkMap` of it with its tones applied
  (`render::inkMap()`); core finds the most for each placement with a summed-area table over
  the part of the map the placement shows, the square being 1 mm on the sheet, or one cell
  where a cell is larger (`placementCoverage()`, `imageCoverages()`). Coverage and limit are
  compared in whole percent (`isOverInkLimit()`), as the summaries show them.
- **The limit** (`ColourSettings::inkLimit`) is the profile's own unless set
  (`render::inkLimit()`): `OutputProfile::inkLimit`, estimated with lcms2 when a profile is
  read, from Lab colours all over the space through each of its tables (perceptual, relative
  colorimetric and saturation) without black point compensation, the largest sum rounded.
  ISO Coated v2 gives 330 %, PSO Uncoated 300 %, the darkest colours taking the most. The
  user may set any limit from 100 to 400 %; it applies to the pictures that go in unchanged.
  Converted pictures keep to the profile's own, so a lower limit than that needs a profile
  made for it, such as the print shop's.
- **The reduction** (`ColourSettings::reduceInk`, `ColourConverter::reduceInk()`): a
  transform from the output profile to itself, which takes each colour to its Lab value and
  back, with lcms2's black-preserving relative colorimetric intent
  (`INTENT_PRESERVE_K_PLANE_RELATIVE_COLORIMETRIC`): colours keep their place in the gamut,
  the black plate stays where the colour allows, and lcms2 keeps the result within the
  profile's total ink (about 325 % for ISO Coated v2). A pixel still over a lower limit then
  loses cyan, magenta and yellow in proportion. Black point compensation changes nothing
  between a profile and itself, so it is not used. Only the pictures over the limit are
  reduced, in `printImages()` like the conversion, once each, and the cache keeps them: the
  conversion gets the picture's index, and `cmykConversion()` takes those to reduce. Every
  other picture keeps its inks exactly. The window, the command line and batches decide from
  the same maps, so the pictures the summary names are those the PDF reduces.
- **PDF pages are not measured.** Qt PDF renders pages to RGB only, so the ink of a CMYK
  page that goes into a CMYK PDF as vectors is not known here. The window's summary names
  the drawings a CMYK PDF keeps as vectors (`render::keepsVectors()`, the rule
  `printImages()` follows) as not checked. Pages and drawings rendered to pictures are
  converted like any RGB picture.

### Alternatives

- **Plain relative colorimetric**, with black point compensation, the usual choice for
  converting pictures: it separates every pixel again with the profile's black generation,
  so black text (0/0/0/100) becomes a black of all four inks, 287 % that needs perfect
  registration, and middle tones move from one ink to another (50/50/50/50 becomes
  55/53/54/45). The black-preserving intent keeps both as they were.
- **Scaling the inks down** without the profile: it keeps every pixel within the limit as it
  is, but turns dark neutrals warm or cold, since equal cyan, magenta and yellow are not grey
  on a press; the profile knows which mix gives the same colour.
- **lcms2's `cmsDetectTAC()`** for the default: it samples the perceptual table coarsely and
  gives 325 % and 297 %, below what converting a picture to the profile gives (up to 330 %
  and 300 %), so converted black would count as over the limit.
- **The darkest pixel, or a share of the picture**: one stray pixel would warn, and a small
  heavy area of a large poster would not.
- **Measuring at print size**: each picture would be read whole at print resolution after
  every change of the layout; the small copy is read once and serves every size.

### Consequences

- A CMYK picture is read once more, small, to measure it; other pictures only have their
  header read.
- Beyond about 38 cm across, a cell of the map is more than a millimetre of the print, so
  small heavy areas of large posters count a little less; they are seen from afar.
- The JPEG compression of the PDF can lift single pixels at hard edges of a reduced picture
  by a few percent, too few to count.
- The soft proof shows pictures as they are, not reduced.
- A job that reduces the ink is format version 4, which older versions refuse; an ink limit
  alone only names pictures, so it changes nothing older versions print.
