# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

project(BleedBuddy
    VERSION 0.2.0
    DESCRIPTION "Print layout studio for posters, bleeds and contact sheets"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 6.8 brings PDF/X-4, PDF output intents and CMYK images in QtGui. Svg draws the icons
# of the actions and SVG drawings used as pictures.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets PrintSupport Concurrent Svg)
# English in the sources; translations/ has the other languages of the user interface.
qt_standard_project_setup(REQUIRES 6.8
    I18N_SOURCE_LANGUAGE en
    I18N_TRANSLATED_LANGUAGES cs pl sk)

include(CTest)

# QPdfWriter rounds the page size and writes no trim or bleed box; qpdf fixes that
# afterwards. See docs/adr/0002-pdf-page-boxes.md.
option(BB_WITH_QPDF "Write exact MediaBox, TrimBox and BleedBox into PDFs (needs qpdf)" ON)

# PDF pages as pictures, rendered by Qt PDF (PDFium inside, part of Qt WebEngine's
# sources). Without it, SVG drawings still work and PDFs are not offered.
option(BB_WITH_QTPDF "Read pages of PDF files as images (needs Qt PDF)" ON)
if(BB_WITH_QTPDF)
    find_package(Qt6 QUIET COMPONENTS Pdf)
    if(NOT Qt6Pdf_FOUND)
        message(FATAL_ERROR "Qt PDF was not found. Install it (Debian, Ubuntu: qt6-pdf-dev; "
                            "Qt's installer or aqtinstall: the qtpdf module) or configure "
                            "with -DBB_WITH_QTPDF=OFF to build without PDF sources.")
    endif()
endif()

# Names the desktop file, the icon and the AppStream metadata on Linux (packaging/linux).
set(BB_APP_ID cz.miloslavbrada.BleedBuddy)
# The PNG icons in src/app/icons, rendered by scripts/make-icons.sh.
set(BB_ICON_SIZES 16 24 32 48 64 128 256 512)

# Settings shared by every BleedBuddy target.
add_library(bb_project_options INTERFACE)
target_compile_definitions(bb_project_options INTERFACE
    BLEEDBUDDY_VERSION="${PROJECT_VERSION}"
    BLEEDBUDDY_APP_ID="${BB_APP_ID}")
if(MSVC)
    target_compile_options(bb_project_options INTERFACE /W4 /utf-8)
else()
    target_compile_options(bb_project_options INTERFACE -Wall -Wextra -Wpedantic)
endif()

# The icon and the version details of a Windows program (packaging/windows/resources.rc.in).
function(bb_windows_resources target description)
    if(NOT WIN32)
        return()
    endif()
    set(BB_RC_NAME ${target})
    set(BB_RC_DESCRIPTION "${description}")
    set(BB_RC_ICON ${PROJECT_SOURCE_DIR}/src/app/icons/bleedbuddy.ico)
    configure_file(${PROJECT_SOURCE_DIR}/packaging/windows/resources.rc.in
        ${CMAKE_CURRENT_BINARY_DIR}/${target}.rc @ONLY)
    target_sources(${target} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${target}.rc)
endfunction()

add_subdirectory(src/core)
add_subdirectory(src/render)
add_subdirectory(src/batch)
add_subdirectory(src/app)
add_subdirectory(src/cli)

# Translations of the user interface, when Qt Linguist is there: the update_translations
# target runs lupdate over the sources into translations/*.ts, the build runs lrelease into
# resources of the UI library. Without Linguist the program speaks English only. The
# command line stays English, so that scripts can read what it prints.
find_package(Qt6 QUIET COMPONENTS LinguistTools)
if(Qt6LinguistTools_FOUND)
    qt_add_translations(TARGETS bleedbuddy_ui
        SOURCE_TARGETS bleedbuddy bleedbuddy_ui bleedbuddy_batch bleedbuddy_render bleedbuddy_core
        TS_FILE_DIR ${PROJECT_SOURCE_DIR}/translations
        TS_FILE_BASE bleedbuddy
        RESOURCE_PREFIX /bleedbuddy/i18n
        NO_GENERATE_PLURALS_TS_FILE
        LUPDATE_OPTIONS -no-obsolete -locations none)
else()
    message(WARNING "Qt Linguist was not found, so BleedBuddy is built in English only. "
                    "Install it for the translations (Debian, Ubuntu: qt6-l10n-tools and "
                    "qt6-tools-dev; aqtinstall: the qttools archive).")
endif()
if(UNIX AND NOT APPLE)
    add_subdirectory(packaging/linux)
endif()
if(MSVC)
    # The C++ runtime goes next to the programs, which then run without the Visual C++
    # Redistributable installed; scripts/windows-installer.ps1 packs them with Qt.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
