# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# Layout math only. Links Qt6::Core and nothing that paints: keep it that way.
add_library(prokrustes_core STATIC
    adjust.cpp adjust.h
    booklet.cpp booklet.h
    contact.cpp contact.h
    datatable.cpp datatable.h
    duplex.cpp duplex.h
    fields.cpp fields.h
    fit.cpp fit.h
    grid.cpp grid.h
    ink.cpp ink.h
    labels.cpp labels.h
    layout.h
    marks.cpp marks.h
    paper.cpp paper.h
    photo.cpp photo.h
    poster.cpp poster.h
    preset.cpp preset.h
    printing.cpp printing.h
    resolution.cpp resolution.h
    sheet.cpp sheet.h
    sheetrange.cpp sheetrange.h
    text.cpp text.h
    units.cpp units.h
)
add_library(Prokrustes::Core ALIAS prokrustes_core)

target_include_directories(prokrustes_core PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(prokrustes_core
    PUBLIC Qt6::Core
    PRIVATE pk_project_options)
