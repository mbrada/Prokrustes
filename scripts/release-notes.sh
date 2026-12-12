#!/bin/sh
# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Prints the notes of a release: the section of CHANGELOG.md for a version, from its
# "## <version> ..." heading up to the next "## " one. GitHub shows every line break of
# a release's text, so the wrapped lines of a paragraph or a list item become one line.
# Fails when CHANGELOG.md has no such section or it is empty.
#
#   scripts/release-notes.sh 0.1.0 [CHANGELOG.md]

set -eu

version=${1:?usage: release-notes.sh <version> [changelog]}
changelog=${2:-$(dirname "$0")/../CHANGELOG.md}

notes=$(awk -v version="$version" '
    function flush() { if (line != "") print line; line = "" }
    /^## / { if (found) exit; found = ($2 == version); next }
    !found { next }
    /^[[:space:]]*$/ { flush(); print ""; next }
    /^#/ { flush(); print; next }
    /^[[:space:]]*([-*]|[0-9]+\.) / { flush(); line = $0; next }
    { sub(/^[[:space:]]+/, ""); line = (line == "" ? $0 : line " " $0) }
    END { flush() }
' "$changelog" | sed '/./,$!d')

if ! printf '%s\n' "$notes" | grep -q '[^[:space:]]'; then
    echo "release-notes.sh: $changelog has no section for $version" >&2
    exit 1
fi
printf '%s\n' "$notes"
