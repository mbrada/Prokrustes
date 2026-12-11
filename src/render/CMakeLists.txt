# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# QPainter code shared by the screen preview, PDF export and printing.
add_library(bleedbuddy_render STATIC
    imageio.cpp imageio.h
    pdf_boxes.cpp pdf_boxes.h
    printimages.cpp printimages.h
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
    # Debian's qpdf provides a shared qpdf::libqpdf; vcpkg's static build may name its
    # target either way.
    if(TARGET qpdf::libqpdf)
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
    target_link_libraries(bleedbuddy_render PRIVATE ${qpdf_target})
    target_compile_definitions(bleedbuddy_render PRIVATE BB_WITH_QPDF)
endif()
