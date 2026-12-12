# 4. Large pictures read in parts, with libpng and libtiff

Date: 2026-12-12. Status: accepted.

## Context

`QImageReader` decodes a picture into one `QImage` of 4 bytes a pixel: a 20 000 × 15 000 px
scan or stitched panorama takes 1.2 GB, and Prokrustes refuses one above 4 GB (the allocation
limit), so a 40 000 × 30 000 px picture could not be printed at all. Measured with
`prokrustes-cli` on 20 000 × 15 000 px pictures before this change:

| Job | JPEG | PNG | TIFF |
|---|---|---|---|
| Photo on A4 | 128 MB | 1.2 GB | 1.2 GB |
| Poster 2 m wide | 1.25 GB | 1.25 GB | 1.25 GB |
| Same poster in CMYK | 2.3 GB | | |

Qt's JPEG reader can cut a part out (`ClipRect`) and decode at a smaller size (`ScaledSize`)
without holding the whole picture. Its PNG and TIFF readers, and the HEIF, AVIF and JPEG XL
plugins of KImageFormats, support neither and decode the whole picture first.

## Decision

`render/imageregion` reads a part of a picture at a given size:

- JPEG through Qt's reader, cut and scaled as it decodes.
- PNG with libpng, row by row, keeping only the rows of the part, shrunk by a whole factor
  as they come (a box filter) and then scaled smoothly the rest of the way. Interlaced
  files fall back to Qt.
- TIFF with libtiff, strip by strip or tile by tile (`TIFFReadRGBAStrip`, `TIFFReadRGBATile`,
  which turn any photometric libtiff knows into RGB). CMYK files, files turned by their
  orientation tag and files whose single strip would itself be larger than 256 MB fall back
  to Qt.
- Everything else is decoded whole by Qt, as before.

The result has the colour space Qt would have given it (embedded profile, sRGB, gamma and
primaries) and comes in the formats the colour conversion expects, so nothing after it changes.

Previews, thumbnails and the pictures for small prints are read at the size they need.
Printing (`printImages()`) reads a picture whole when it takes less than 256 MB at the size
the layout needs, counting the decoder's own copy. Otherwise it hands the renderer, for each
placement, a band right across the picture holding the placement's rows, which also serves
the other sheets of a poster's row, or only as many columns as fit when even the band would
be too large. The renderer draws such a `PicturePart` by its share of the whole picture, so
preview, PDF and printer still share one drawing path. A straightened placement gets the
whole picture, as it needs the turned corners.

libpng and libtiff come from the Linux distribution (`libpng-dev`, `libtiff-dev`) and from
vcpkg on Windows, linked statically as lcms2 and qpdf are. Qt itself uses the system libpng
on Linux; its TIFF plugin carries its own libtiff with hidden symbols, so the two never meet.

## Alternatives

- **libvips** (LGPL-2.1+), which the roadmap had named: it reads all these formats in tiles
  and would also cover HEIF and AVIF. It brings GLib, GObject and dozens of further libraries
  into the AppImage and the installer, and its pipeline of images would sit beside Qt's
  instead of feeding it. The formats large pictures come in are JPEG, PNG and TIFF.
- **Tiles per placement** in place of bands: every sheet of a poster would decode its own
  rows again; a band serves a whole row of sheets with one decode.
- **A higher allocation limit**: it lets the 40 000 px picture through at 4.8 GB, which a
  laptop does not have.

## Consequences

- The 2 m poster takes about 300 MB from any of the three formats, a photo on A4 from a
  large PNG or TIFF about 115 MB, and the 40 000 × 30 000 px poster prints in about 350 MB.
- A JPEG band is decoded from the top of the file each time, so a very large poster takes
  longer than it would with the whole picture in memory (about 40 s for 153 sheets from the
  40 000 px picture).
- HEIF, AVIF, JPEG XL, WebP and RAW pictures are still decoded whole.
- With this change, writing the page boxes (ADR 0002) also goes through files instead of
  memory, so a large PDF is not held in memory twice.
