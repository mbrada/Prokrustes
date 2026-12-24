# 5. Drawings stay vectors in PDFs and on printers

Date: 2026-12-13. Status: accepted.

## Context

PDF pages and SVG drawings became sources in Phase 7 (*PDF and SVG as sources*):
`render/drawing` renders them into a `QImage` at the print resolution, behind the same
`PartSource` as photos, so every output got them as pixels. A poster from a logo is soft
beyond 256 megapixels (`kMaxDrawingPixels`, 1.8 m² at 300 dpi), the text and hairlines of a
print-ready PDF lose their edges, and the files are large: a 3 m poster from a business card's
PDF took 7 MB and 2.6 s.

Checked with Qt 6.11.2, Qt SVG 6.11 and qpdf 12.4:

- `QSvgRenderer::render()` draws on any `QPainter`. On `QPdfWriter` it writes paths, text with
  embedded fonts and gradients as shadings, but it paints **filters, masks, patterns and the
  opacity of groups through images** as fine as the painter's device: 1200 dpi on the
  writer, the printer's resolution on a printer. A 15 cm print of such a drawing grew to
  2.8 MB of lossless pixels; on a 60 cm poster the images passed Qt's 256 MB allocation limit
  and Qt SVG left those parts out.
- Qt cannot paint a PDF page: Qt PDF (PDFium) only renders pages into images, and
  `QPdfWriter` has no way to take content from another PDF.
- `QPdfWriter` paints nothing that Prokrustes did not ask for: a page's content starts by
  setting its graphics state and colour space. Content put before it lies under everything
  Qt draws on the sheet.
- qpdf's own `--underlay` makes a form XObject of a page (`getFormXObjectForPage()`), copies it
  into the document being written (`copyForeignObject()`) and puts content that draws it
  before the page's own (`addPageContents(…, true)`). qpdf already rewrites every PDF
  Prokrustes exports (ADR 0002).

## Decision

**A drawing travels as a drawing.** `PicturePart` gained `vector`, a `VectorPicture`: the
file, the page of a PDF, the natural size Qt PDF or Qt SVG gives, and `raster`, which renders
the drawing through `printImages()`'s cache for an output that needs pixels. `printImages()`
hands one out, without pixels, for an SVG drawing or a PDF page when nothing that only pixels
can take applies (see the fallbacks below). The window, batches and the command line print
through `printImages()` and `exportPdf()` or `renderLayout()`, so they changed in nothing but
batches' check for pictures that cannot be read, which now asks `PicturePart::isNull()`.
Since Phase 8, the rules are one function, `keepsVectors()` (`render/vectoroutput`): it takes
what the drawing's file allows (`drawingVectors()`), its tones and the output (an RGB or CMYK
PDF, or a printer). `printImages()` asks it, and so do the summaries of the window, the
command line and batches, which name a drawing kept as vectors so, sharp at any size, and
give one that is rendered the resolution it gets (`core::imageResolutions()` with
`GridImage::keepsVectors`).

**One geometry.** `pictureTransform()` maps the whole drawing, as stored, onto the sheet the
way raster pictures are drawn: the share `Placement::source` of the straightened drawing
fills `Placement::drawn()`, mirrored and turned as the placement says. Crops, bleeds,
straightening, mirroring and turns therefore need nothing of their own.

**SVG drawings** are drawn by `drawSvgPicture()` on whatever painter the sheet is painted
with, within the drawn rectangle and on paper, as a rendered drawing lies on white: in RGB
PDFs, on printers, and on the screen should a preview ever hand one out.

**PDF pages in RGB PDFs** are left out by Qt. `exportPdf()` records each (`PlacedPdfPage`:
the sheet, the file and page, the drawn rectangle and the transform), and `writePageBoxes()`
puts it under the sheet's content with qpdf (`render/pdf_pages`):

- The page becomes a form XObject without the matrix qpdf would derive from its `/Rotate`, and
  with the box it shows, its CropBox within its MediaBox, as its `/BBox`: qpdf would take
  the TrimBox and cut off the bleed beyond it, which the crop of a print-ready card uses
  (ADR 0002's `pdfTrimShare()`).
- Each placement adds `q <drawn rectangle> W n 1 g <drawn rectangle> f <matrix> cm /FxN Do Q`
  before Qt's content, so crop marks, cut lines, guides, labels, captions and the watermark
  lie on top. The matrix takes the page's user space to the drawing as Qt PDF shows it
  (`pdfPageTransform()`: the shown box, turned by `/Rotate` as PDF viewers read it, scaled to
  Qt PDF's size), then onto the sheet (`pictureTransform()`), then into the user space of the
  sheet's page, which `QPdfWriter` flips against its rounded height (ADR 0002).
- A page placed many times, such as a sheet of business cards or a poster's tiles, is one
  form XObject in the document.
- Annotations, such as filled-in form fields, are flattened into their pages first (qpdf's
  `flattenAnnotations()`, after generating the appearances of form fields that ask for it),
  as Qt PDF renders them; hidden ones and those not for viewing stay out.
- The source files stay open until the PDF is written. A page that cannot be read by then
  fails the export with its name, and the unfinished file is removed.

**PDF pages in CMYK PDFs** (Phase 8, the user's decision of 2026-12-13) go in the same way,
unchanged, when nothing in them would break the PDF/X-4 (ISO 15930-7) of the file; any other
page is rendered and converted with the output profile, as before. `checkPdfPageForCmyk()`
(`render/pdf_cmyk`) reads the page as it would be placed, its annotations flattened, with
qpdf's content stream parser (qpdf 10.6 has it), and walks everything it could paint with:
its content streams and every resource of every resource dictionary it reaches, used or not,
as they are copied with the page, recursively: form XObjects, transparency groups and soft
masks, tiling and shading patterns, shadings, images and inline images (`BI … ID`, with
their abbreviations such as `/CS /RGB`), the glyph procedures of Type 3 fonts, fonts and
graphics states; and the operators that choose a colour without a resource (`rg`, `RG`, `cs`
and `CS` with a device's name). A page passes when it paints only in DeviceCMYK, DeviceGray,
ICC-based colour spaces, CalGray, CalRGB and Lab, and Separation and DeviceN spot colours
whose alternate and process colour spaces are among these. The ICC profile has to be of
version 2 to 4.1, which PDF 1.6 reads, and of the colours its `/N` says; an RGB profile may
name DeviceRGB as its alternate, which stands in for it where profiles are not read anyway,
named or not. It does not pass (`PdfCmykObstacle`), and the page is rendered, for:

- **DeviceRGB** anywhere: `rg`, `RG`, the colour space by name or as a resource (unused
  ones too), images and inline images, the base of an Indexed colour space, the alternate of
  a spot colour or of a CMYK or grey profile, DeviceN's process colours, and the blending
  space of a transparency group: the page's own, a form's or a soft mask's.
- **Other colour spaces** PDF/X-4 does not take or this check does not know: profiles newer
  than 4.1, of other colours than `/N` says, device links, abstract and named colour
  profiles, Lab as a blending space, unknown families, and a spot colour of one name defined
  two ways on the page.
- **Fonts** whose programs are not embedded; Type 3 glyphs are content and checked as such.
- **Graphics states** with transfer functions (`/TR`, `/TR2` other than `/Default`), halftones
  and their phase, black generation or undercolour removal, which belong to the press;
  blend modes and rendering intents PDF does not define; a soft mask with a transfer
  function.
- **Optional content** (layers): the file would hold the groups without the document's
  settings for them.
- **What PDF/X-4 refuses otherwise**: PostScript (the `PS` operator and PostScript XObjects),
  reference XObjects (PDF/X-5), OPI, alternate images, interpolated images, external streams,
  filters other than PDF's own (LZW and Crypt included), `BX`/`EX` and unknown operators,
  JPEG 2000 images without a colour space in the PDF or with a soft mask in their data, and
  PDF 1.6's limits of names (127 bytes, in UTF-8), strings, integers and the nesting of `q`
  (28, one of which placing the page takes). Content that draws itself, and objects nested
  deeper than 64, are not followed.
- **What qpdf cannot read, or warns about while reading the page's content or annotations**:
  what it had to guess may read otherwise in Qt PDF. What it repairs in the file's structure,
  such as a cross-reference table or a page without resources, does not count: the output is
  written anew.

Encryption of the source does not reach the output: qpdf decrypts what it copies, and the
file is written without encryption. A PDF/X-4 defines each spot colour one way (PDF/A-2 asks
so, and Acrobat's PDF/X-4 preflight warns of spot colours defined otherwise): `printImages()`
renders a
page that defines a spot colour otherwise than a page it handed out before for the same PDF
(`spotColoursAgree()`). The summaries, which judge each picture alone, still name such a page
as vectors.

The page's colours pass **as they are**: its DeviceCMYK values, spot colours and their
alternates go into the PDF/X-4 unchanged, taken as already in the output profile, whatever
output intent the source had, as CMYK pictures without a profile are (ADR 0003); the press's
RIP converts its ICC-based colours. Ghostscript's `tiffsep` device separates such a page back
into exactly its values, with the spot colour on a plate of its own (`tst_vectors`). The rule
is part of `keepsVectors()`: `drawingVectors()` fills `DrawingVectors::cmyk` and `spots`,
`Output::CmykPdf` keeps a PDF page whose `cmyk` holds, `printImages()` with a conversion
hands it out with `VectorPicture::cmyk`, and `exportPdf()` passes such a part to qpdf as in an
RGB PDF instead of rendering it; the white under it is DeviceGray, which PDF/X-4 takes.

**Rendered as before**, picture by picture:

- **CMYK PDFs** (PDF/X-4), for SVG drawings, whose colours are RGB, and PDF pages that do not
  pass `checkPdfPageForCmyk()` (above): the colour conversion of ADR 0003 works on pixels.
  `exportPdf()` renders a drawing that a source hands out as vectors without
  `VectorPicture::cmyk`.
- **Tones** that are not neutral: brightness, contrast, gamma and saturation change pixels.
- **SVG drawings with filters, masks, patterns or an opacity below 1**, which Qt SVG would
  paint through device-sized images (`svgNeedsPixels()`, from the drawing's text, `.svgz`
  inflated with zlib). Opacity counts on any element; on a single shape it would draw as
  vectors, but telling the two apart would need Qt SVG's private API.
- **PDF pages on printers**, and anywhere Qt paints them itself.
- **PDF pages without qpdf** (`PK_WITH_QPDF` off), and pages qpdf cannot read or sees at
  another size than Qt PDF, so that the two always agree on what the page shows.
- Without Qt PDF (`PK_WITH_QTPDF` off) there are no PDF sources, as before; SVG drawings stay
  vectors.

The preview keeps its rendered thumbnails.

## Alternatives

- **Rendering finer**: the limit and the file size only move, and text and lines stay pixels.
- **Converting PDF pages for Qt** (into SVG or `QPicture`): Qt has no converter, and PDFium's
  own page import is inside Qt PDF without a public API.
- **Writing the whole PDF with qpdf, PoDoFo or Cairo**: it would end the single `QPainter` path
  of ADR 0001 for screen, PDF and printer.
- **Placing pages over Qt's content**, with Qt drawing the marks into a separate layer: the
  marks would need a second drawing path. Under Qt's content they need nothing.
- **qpdf's `placeFormXObject()`**: it fits a page into a rectangle, centred; placements need
  crops, bleeds and turns, so the matrix is Prokrustes's own.
- **Rendering only the parts of an SVG drawing that need pixels** (its filters and masks) at
  the print resolution: Qt SVG chooses their resolution from the painter alone.

## Consequences

- RGB PDFs of drawings are sharp at any size and small: the 3 m poster from the business card
  takes 170 KB and 0.13 s. The 256-megapixel limit applies only to drawings that are rendered.
- A CMYK PDF of a print-ready CMYK page keeps its sharpness, its inks and its spot colours.
  A page with any RGB in it, even an unused resource, is rendered whole; a check that read
  what each colour paints could pass more, but would have to be right about every case.
- The image list reads the content of each PDF page once more, for the check.
- Viewers that smooth the edges of clip paths may show a hairline of the bleed beyond a trim at
  some zooms; a press's RIP, which does not, prints the cut where it is.
- A source page's layers (optional content) keep their content but not the document's settings
  for them, so a layer its PDF hides by default may show.
- Printing a PDF page stays as sharp as the print resolution; printing an SVG drawing is
  vectors as far as the printer driver keeps them.
- Every export with PDF pages opens their files with qpdf once more; the pages qpdf reads were
  checked when `printImages()` first looked at them.
- zlib is linked directly; libpng needed it already.
