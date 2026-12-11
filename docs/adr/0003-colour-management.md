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
  and they pass unchanged when they have none. The rendering intent is a choice, relative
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
