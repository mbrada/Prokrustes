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

# 6.8 brings PDF/X-4, PDF output intents and CMYK images in QtGui. Svg draws the icons
# of the actions.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets PrintSupport Concurrent Svg)
qt_standard_project_setup(REQUIRES 6.8)

include(CTest)

# QPdfWriter rounds the page size and writes no trim or bleed box; qpdf fixes that
# afterwards. See docs/adr/0002-pdf-page-boxes.md.
option(BB_WITH_QPDF "Write exact MediaBox, TrimBox and BleedBox into PDFs (needs qpdf)" ON)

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
