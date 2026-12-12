# Prokrustes

Called BleedBuddy up to version 0.2 (renamed on 2026-12-12: bleedbuddy.com had the name
first; Cropsmith, tried next, is taken too). No one had it installed, so nothing of BleedBuddy is carried over or read.

Print layout studio in C++20 + Qt 6 Widgets. Linux first; the Windows build must keep working.
Why this stack: `docs/adr/0001-tech-stack.md`.
Plan and decisions: `docs/roadmap.md`; tick a step off there in the commit that completes it.

## Build and test

```sh
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

Tests run with `QT_QPA_PLATFORM=offscreen`. Set `PK_TEST_ARTIFACTS=<dir>` to save a screenshot
of the main window from `tst_mainwindow`. Check PDF output with `pdfinfo`, `qpdf --check` and
`pdftoppm -png` when rendering changes.

Packages: `scripts/appimage.sh` builds the Linux AppImage, `scripts/windows-installer.ps1` the
NSIS installer (`packaging/windows/prokrustes.nsi`, UTF-8 with a BOM for the Czech texts);
`.github/workflows/packages.yml` builds both for every push, tries them, and puts them on the
release of a `v*` tag. The NSIS script compiles on Linux too (`makensis`, with a stand-in
staging folder), and the installer runs under Wine. The Windows programs, uninstaller and
installer are signed in CI with the project's own certificate
(`packaging/windows/Prokrustes-code-signing.cer`, made by `scripts/make-signing-cert.sh`, its
key in `~/.config/prokrustes-signing` and the secrets `WINDOWS_SIGNING_PFX` and
`WINDOWS_SIGNING_PASSWORD`) by `scripts/sign-windows.ps1`. `packaging/linux` holds the desktop entry,
AppStream metadata and job file type, named by the application id `cz.miloslavbrada.Prokrustes`.
After editing `src/app/icons/prokrustes.svg`, run `scripts/make-icons.sh` and commit the PNGs
and the `.ico`. Action icons are SVG files in `src/app/icons/actions`, listed in
`src/app/CMakeLists.txt` and loaded with `app::actionIcon()`; their lines are `currentColor`,
which becomes the palette's text colour.

## Git and CI

`origin` is the public repository github.com/mbrada/Prokrustes. Push `main` after every merge.
Before pushing, run `scripts/check.sh`: it builds and tests with Qt 6.8 (installed into
`~/Qt` on first use) and under ASan/UBSan, both with warnings as errors and the C.UTF-8
locale, which catches most of what breaks CI but not the local build. MSVC-only problems
(a function that ends in `qFatal()` needs a `return`) still show up only in CI.
GitHub Actions (`.github/workflows/ci.yml`) then builds and tests on Linux (Qt 6.8, the oldest
supported, and the latest) and on Windows with MSVC, with warnings as errors; follow the run
with `gh run watch` and fix a red build before moving on.

## Architecture rules

- `src/core` is layout math only and links Qt6::Core alone: no QtGui, no painting.
  Every algorithm there gets unit tests.
- All lengths are `double` PostScript points. Convert from mm, cm and inches only at the
  UI/CLI boundary (`core/units.h`).
- `src/render` holds the only drawing code. Preview, PDF and printer use the same functions.
  Never special-case an output device inside drawing code. Colour conversion (lcms2,
  `render/colour`) happens in the `ImageSource`, before drawing.
- Painter contract for render functions: units are points, the origin is the top-left corner
  of the sheet. Font sizes must go through `fontSizeFor()`, because the painter is scaled.
- `src/batch`: presets and job files on disk and batch runs, on top of core and render;
  the window and the command line share it.
- `src/app`: the UI is the `prokrustes_ui` library, so tests can drive `MainWindow`;
  `main.cpp` stays thin. `src/cli`: `prokrustes-cli` on top of batch, core and render.
- Keep code portable: MSVC builds with `/W4 /utf-8`, no POSIX or Win32 calls outside guarded,
  dedicated files.
- Repository texts (code, comments, docs, UI strings) are in English; UI strings go through `tr()`
  (outside QObject classes through a `Q_DECLARE_TR_FUNCTIONS` struct, so lupdate sees the
  context). After adding or changing UI strings, run the `update_translations` target and
  translate the new entries in `translations/prokrustes_{cs,pl,sk}.ts` in the same commit
  (Czech uses the terms of the website's Czech page). It needs Qt Linguist: the system Qt
  here lacks it, `~/Qt/6.12.1` has it (`-DCMAKE_PREFIX_PATH=$HOME/Qt/6.12.1/gcc_64`).
- License GPL-3.0-or-later, copyright Miloslav Brada. Every new source and CMake file starts
  with the two SPDX lines (`SPDX-FileCopyrightText`, `SPDX-License-Identifier`) as the
  existing files do. Third-party code must be GPL-3.0 compatible (no GPL-2.0-only).
