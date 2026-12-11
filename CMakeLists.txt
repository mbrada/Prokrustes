# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

project(BleedBuddy
    VERSION 0.1.0
    DESCRIPTION "Print layout studio for posters, bleeds and contact sheets"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 6.8 brings PDF/X-4, PDF output intents and CMYK images in QtGui.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets PrintSupport Concurrent)
qt_standard_project_setup(REQUIRES 6.8)

include(CTest)

# QPdfWriter rounds the page size and writes no trim or bleed box; qpdf fixes that
# afterwards. See docs/adr/0002-pdf-page-boxes.md.
option(BB_WITH_QPDF "Write exact MediaBox, TrimBox and BleedBox into PDFs (needs qpdf)" ON)

# Settings shared by every BleedBuddy target.
add_library(bb_project_options INTERFACE)
target_compile_definitions(bb_project_options INTERFACE
    BLEEDBUDDY_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(bb_project_options INTERFACE /W4 /utf-8)
else()
    target_compile_options(bb_project_options INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_subdirectory(src/core)
add_subdirectory(src/render)
add_subdirectory(src/batch)
add_subdirectory(src/app)
add_subdirectory(src/cli)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
