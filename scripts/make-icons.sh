#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Renders the PNG icons in src/app/icons from bleedbuddy.svg, for the window, the
# desktop file and the packages, and bleedbuddy.ico for Windows. They are committed,
# so a build needs no SVG renderer; run this again after changing the SVG. Needs
# Inkscape and icotool (icoutils).
#
# From 64 px up the PNGs show the whole drawing. Below that the crop and
# registration marks would blur into grey noise, so the small sizes leave out the
# group "marks" and crop the view to the sheets.
#
# Usage: scripts/make-icons.sh
set -euo pipefail

if [[ ${1-} == -h || ${1-} == --help ]]; then
    sed -n '4,14p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
fi

icons=$(cd "$(dirname "$0")/../src/app/icons" && pwd)
svg=$icons/bleedbuddy.svg
for tool in inkscape icotool; do
    command -v "$tool" >/dev/null || { echo "make-icons.sh: needs $tool" >&2; exit 1; }
done

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
sed -e 's/viewBox="0 0 256 256"/viewBox="16 18 224 224"/' \
    -e '/<g id="marks"/,/<\/g>/d' "$svg" >"$work/small.svg"
grep -q 'id="marks"' "$work/small.svg" && { echo "make-icons.sh: marks left in" >&2; exit 1; }

render() { # source size
    inkscape "$1" --export-width="$2" --export-height="$2" \
        --export-png-color-mode=RGBA_8 --export-filename="$icons/bleedbuddy-$2.png" 2>/dev/null
    echo "bleedbuddy-$2.png"
}
for size in 16 24 32 48; do render "$work/small.svg" "$size"; done
for size in 64 128 256 512; do render "$svg" "$size"; done

# The program icon on Windows; the 256 px image stays a PNG (-r), as Windows allows.
(cd "$icons" && icotool -c -o bleedbuddy.ico bleedbuddy-{16,24,32,48,64,128}.png -r bleedbuddy-256.png)
echo "bleedbuddy.ico"
