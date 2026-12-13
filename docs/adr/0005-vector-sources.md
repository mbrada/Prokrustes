# 5. Drawings stay vectors in RGB PDFs and on printers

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
fills `Placement::drawn()`, turned by the placement's quarter turns. Crops, bleeds,
straightening and turns therefore need nothing of their own.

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

**Rendered as before**, picture by picture:

- **CMYK PDFs** (PDF/X-4): the colour conversion of ADR 0003 works on pixels. `printImages()`
  with a conversion hands out none, and `exportPdf()` renders a drawing that another source
  hands out as vectors.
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
- Viewers that smooth the edges of clip paths may show a hairline of the bleed beyond a trim at
  some zooms; a press's RIP, which does not, prints the cut where it is.
- A source page's layers (optional content) keep their content but not the document's settings
  for them, so a layer its PDF hides by default may show.
- Printing a PDF page stays as sharp as the print resolution; printing an SVG drawing is
  vectors as far as the printer driver keeps them.
- Every export with PDF pages opens their files with qpdf once more; the pages qpdf reads were
  checked when `printImages()` first looked at them.
- zlib is linked directly; libpng needed it already.
