# 1. C++20 and Qt 6 Widgets

Date: 2026-12-11. Status: accepted.

## Context

Prokrustes lays out images on physical paper: poster tiles, bleeds, crop marks, contact
sheets. It must print directly (CUPS on Linux, the Windows print system) and export
print-ready PDF. Linux comes first; a Windows build must stay possible. The UI is mostly
property panels, a job queue and one page canvas.

## Decision

C++20, Qt 6.8+ with Qt Widgets, CMake.

- One QPainter path draws the screen preview, `QPdfWriter` output and `QPrinter` output, so
  what is on screen is what comes out of the printer. On Linux Qt prints by handing a PDF to
  CUPS, so printing and PDF export share one engine.
- `QPageSize`/`QPageLayout` handle physical sizes and printer hardware margins.
- Colour: `QColorSpace` reads ICC profiles; since 6.8 `QPdfWriter` supports PDF/X-4, output
  intents and a CMYK colour model, and `QImage` has `Format_CMYK8888`. lcms2 is available
  for soft proofing and rendering intents.
- Image formats: Qt plus KImageFormats (HEIF, AVIF, JPEG XL, RAW).
- Native look on KDE and Windows; LGPLv3 suits an open-source project.

## Alternatives

- **Python + PySide6:** same Qt APIs and faster to write, but a 100 MB+ Windows bundle,
  antivirus false positives with PyInstaller and slower batch processing.
- **Rust (egui, iced, Slint):** no printing API; CUPS and Win32 printing would be ours to write.
- **GTK4:** native on GNOME and Cairo writes excellent PDF, but the Windows build is second class.
- **Tauri / Electron:** webview printing has no exact physical sizes or printer margins.
- **.NET + Avalonia:** Avalonia has no printing.

## Consequences

- `QPdfWriter` writes `TrimBox` equal to `MediaBox` and no `BleedBox` (checked in Qt 6.11).
  Print-ready PDFs with bleed need these boxes, so add them by post-processing with the qpdf
  library, or swap the PDF backend (PoDoFo, Cairo). Keep PDF output behind the render API.
- Named page sizes are written with whole-point MediaBoxes (A4 is 595 x 842 pt instead of
  595.28 x 841.89 pt). This is harmless for now, but matters once trim boxes must be exact.
- `QImage` holds the full image in memory (20 000 x 15 000 px is about 1.2 GB). If posters
  from huge sources become a problem, load tiles with libvips.
