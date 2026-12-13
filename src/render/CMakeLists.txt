# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# QPainter code shared by the screen preview, PDF export and printing.
add_library(prokrustes_render STATIC
    colour.cpp colour.h
    drawing.cpp drawing.h
    exif.cpp exif.h
    imageio.cpp imageio.h
    imageregion.cpp imageregion.h
    ink.cpp ink.h
    pdf_boxes.cpp pdf_boxes.h
    pdf_cmyk.cpp pdf_cmyk.h
    pdf_pages.cpp pdf_pages.h
    printimages.cpp printimages.h
    sheet_renderer.cpp sheet_renderer.h
    tones.cpp tones.h
    vectoroutput.cpp vectoroutput.h
    vectorpicture.cpp vectorpicture.h
)
add_library(Prokrustes::Render ALIAS prokrustes_render)

target_link_libraries(prokrustes_render
    PUBLIC Prokrustes::Core Qt6::Gui
    PRIVATE Qt6::Svg pk_project_options)

# libpng and libtiff read parts of large PNG and TIFF pictures row by row (imageregion.cpp),
# where Qt decodes the whole picture at once.
find_package(PNG QUIET)
find_package(TIFF QUIET)
if(NOT PNG_FOUND OR NOT TIFF_FOUND)
    message(FATAL_ERROR "libpng or libtiff was not found. Install them (Debian, Ubuntu: "
                        "libpng-dev and libtiff-dev; Windows: vcpkg with this project's "
                        "vcpkg.json).")
endif()
target_link_libraries(prokrustes_render PRIVATE PNG::PNG TIFF::TIFF)
# zlib reads compressed SVG drawings (.svgz) to see whether they can print as vectors
# (vectorpicture.cpp); libpng needs it anyway.
find_package(ZLIB REQUIRED)
target_link_libraries(prokrustes_render PRIVATE ZLIB::ZLIB)

if(PK_WITH_QTPDF)
    target_link_libraries(prokrustes_render PRIVATE Qt6::Pdf)
    target_compile_definitions(prokrustes_render PRIVATE PK_WITH_QTPDF)
endif()

# CMYK printer profiles built into the program; see profiles/README.md.
qt_add_resources(prokrustes_render "profiles"
    PREFIX "/prokrustes/profiles"
    BASE profiles
    FILES profiles/ISOcoated_v2_bas.ICC profiles/PSO_Uncoated_ISO12647_bas.ICC)

# lcms2 converts pictures to CMYK; see docs/adr/0003-colour-management.md. vcpkg provides
# a CMake package, Linux distributions a pkg-config file.
find_package(lcms2 CONFIG QUIET)
if(TARGET lcms2::lcms2)
    target_link_libraries(prokrustes_render PRIVATE lcms2::lcms2)
else()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LCMS2 QUIET IMPORTED_TARGET lcms2>=2.8)
    endif()
    if(NOT LCMS2_FOUND)
        message(FATAL_ERROR "lcms2 2.8 or newer was not found. Install it (Debian, Ubuntu: "
                            "liblcms2-dev; Windows: vcpkg with this project's vcpkg.json).")
    endif()
    target_link_libraries(prokrustes_render PRIVATE PkgConfig::LCMS2)
endif()

if(PK_WITH_QPDF)
    find_package(qpdf CONFIG QUIET)
    if(NOT qpdf_FOUND)
        # qpdf before 11 (Ubuntu 22.04, where the AppImage is built) has no CMake
        # package, only a pkg-config file.
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(QPDF QUIET IMPORTED_TARGET libqpdf>=10.6)
        endif()
    endif()
    if(NOT qpdf_FOUND AND NOT QPDF_FOUND)
        message(FATAL_ERROR "qpdf was not found. Install it (Debian, Ubuntu: libqpdf-dev; "
                            "Windows: vcpkg with this project's vcpkg.json) or configure "
                            "with -DPK_WITH_QPDF=OFF to write PDFs without bleed boxes.")
    endif()
    # Debian's qpdf provides a shared qpdf::libqpdf; vcpkg's static build may name its
    # target either way.
    if(NOT qpdf_FOUND)
        set(qpdf_target PkgConfig::QPDF)
    elseif(TARGET qpdf::libqpdf)
        set(qpdf_target qpdf::libqpdf)
    else()
        set(qpdf_target qpdf::libqpdf_static)
    endif()
    get_target_property(qpdf_type ${qpdf_target} TYPE)
    if(qpdf_type STREQUAL "STATIC_LIBRARY")
        # A static qpdf needs zlib and libjpeg as well. vcpkg's lists them by bare
        # names ("libzsd", "jpeg") that do not exist in a Debug build, so link their
        # real targets instead.
        find_package(ZLIB REQUIRED)
        find_package(JPEG REQUIRED)
        set_property(TARGET ${qpdf_target} PROPERTY INTERFACE_LINK_LIBRARIES ZLIB::ZLIB JPEG::JPEG)
    endif()
    target_link_libraries(prokrustes_render PRIVATE ${qpdf_target})
    target_compile_definitions(prokrustes_render PRIVATE PK_WITH_QPDF)
endif()
