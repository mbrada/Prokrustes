# 2. Exact PDF page boxes with qpdf

Date: 2026-12-11. Status: accepted.

## Context

Print shops and imposition software read a PDF's `TrimBox` (the finished size) and
`BleedBox` (the picture beyond it). `QPdfWriter` cannot write them. Checked in Qt 6.11:

- The `MediaBox` is the page size rounded to whole points: A4 is 595 × 842 pt instead of
  595.28 × 841.89 pt.
- Content is flipped against that rounded height (`0 842 cm`). A sheet whose height
  rounds down loses its bottom edge: 0.46 pt of a 150 × 100 mm landscape sheet.
- The `TrimBox` equals the `MediaBox`, there is no `BleedBox`, and no API sets either.

## Decision

After `QPdfWriter` has written a PDF, `render/pdf_boxes` rewrites it with the qpdf library
(Apache-2.0):

- Every page gets its sheet's exact size as `MediaBox`, and `TrimBox` and `BleedBox` from
  `core::Sheet`, in the coordinates Qt used. The sheet lies between `top - height` and
  `top`, where `top` is Qt's rounded height; a `MediaBox` need not start at zero, so the
  content stays where it is (A4: `[0 0.110236 595.275591 842]`).
- qpdf reads the file from the disk and writes the finished one beside it; once both are
  closed, the finished file replaces the first, which also works on Windows, where an open
  file cannot be replaced. (Until ADR 0004 the file was read and rewritten in memory.)
- The CMake option `PK_WITH_QPDF` is on by default; without qpdf the PDFs keep Qt's boxes.
  Linux uses the distribution's package (`libqpdf-dev`, qpdf 11 or newer). Windows uses
  vcpkg through `vcpkg.json`, with the static triplet `x64-windows-static-md`, so no DLL
  has to travel with the program.

## Alternatives

- **Patching the PDF ourselves** with an incremental update: that needs a PDF parser for
  cross-reference tables and object streams. qpdf is such a parser, and a well tested one.
- **PoDoFo** (LGPL): would work as well, but its API changed between 0.9 and 0.10, and
  distributions carry different versions.
- **Another PDF backend** (Cairo, PoDoFo's writer): it would end the single `QPainter`
  path for screen, PDF and printer that ADR 0001 is built on.
- **Page sizes in whole points:** they avoid the rounding but not the missing boxes, and
  they change the paper size.

## Consequences

- Exporting reads the finished PDF back once and writes it again, which costs time and disk
  space roughly equal to its size, but little memory.
- qpdf renumbers objects and writes a new `/ID`. Content streams stay as Qt wrote them.
- Page boxes no longer start at zero. `pdfinfo`, `pdftoppm` and qpdf's own check handle
  that, as the PDF specification allows.
- Printing through `QPrinter` needs no boxes and is unchanged.
- PDF/X output (roadmap, Phase 5) builds on these boxes.
