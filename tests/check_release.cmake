# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# Checks that the version of the project is described for its release: CHANGELOG.md has a
# section for it, whose text the Packages workflow makes the text of the GitHub release,
# and the AppStream metadata lists it as its newest release. An "Unreleased" section above
# it collects what the next version brings.
#
#   cmake -DVERSION=<x.y.z> -DCHANGELOG=<file> -DMETAINFO=<file> -P check_release.cmake
cmake_minimum_required(VERSION 3.25)

string(REPLACE "." "\\." version_regex "${VERSION}")

file(STRINGS "${CHANGELOG}" headings ENCODING UTF-8 REGEX "^## ")
list(FILTER headings EXCLUDE REGEX "^## Unreleased$")
list(GET headings 0 newest)
if(NOT newest MATCHES "^## ${version_regex}( |$)")
    message(FATAL_ERROR "The newest section of CHANGELOG.md is \"${newest}\", "
                        "not one for ${VERSION}.")
endif()

file(READ "${METAINFO}" metainfo)
if(NOT metainfo MATCHES "<release version=\"([^\"]*)\"")
    message(FATAL_ERROR "The AppStream metadata lists no release.")
endif()
if(NOT CMAKE_MATCH_1 STREQUAL VERSION)
    message(FATAL_ERROR "The newest release in the AppStream metadata is ${CMAKE_MATCH_1}, "
                        "not ${VERSION}.")
endif()
