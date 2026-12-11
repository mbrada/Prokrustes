# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# QPainter code shared by the screen preview, PDF export and printing.
add_library(bleedbuddy_render STATIC
    imageio.cpp imageio.h
    pdf_boxes.cpp pdf_boxes.h
    sheet_renderer.cpp sheet_renderer.h
)
add_library(BleedBuddy::Render ALIAS bleedbuddy_render)

target_link_libraries(bleedbuddy_render
    PUBLIC BleedBuddy::Core Qt6::Gui
    PRIVATE bb_project_options)

if(BB_WITH_QPDF)
    find_package(qpdf CONFIG QUIET)
    if(NOT qpdf_FOUND)
        message(FATAL_ERROR "qpdf was not found. Install it (Debian, Ubuntu: libqpdf-dev; "
                            "Windows: vcpkg with this project's vcpkg.json) or configure "
                            "with -DBB_WITH_QPDF=OFF to write PDFs without bleed boxes.")
    endif()
    # A shared qpdf provides qpdf::libqpdf; a static one, as vcpkg builds it for
    # Windows, only qpdf::libqpdf_static.
    if(TARGET qpdf::libqpdf)
        target_link_libraries(bleedbuddy_render PRIVATE qpdf::libqpdf)
    else()
        # vcpkg's static qpdf names zlib and libjpeg without a path ("libzsd", "jpeg"),
        # which the linker cannot find; link their real targets instead.
        find_package(ZLIB REQUIRED)
        find_package(JPEG REQUIRED)
        set_property(TARGET qpdf::libqpdf_static
                     PROPERTY INTERFACE_LINK_LIBRARIES ZLIB::ZLIB JPEG::JPEG)
        target_link_libraries(bleedbuddy_render PRIVATE qpdf::libqpdf_static)
    endif()
    target_compile_definitions(bleedbuddy_render PRIVATE BB_WITH_QPDF)
endif()
