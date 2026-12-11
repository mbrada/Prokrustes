# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# QPainter code shared by the screen preview, PDF export and printing.
add_library(bleedbuddy_render STATIC
    imageio.cpp imageio.h
    poster_renderer.cpp poster_renderer.h
)
add_library(BleedBuddy::Render ALIAS bleedbuddy_render)

target_link_libraries(bleedbuddy_render
    PUBLIC BleedBuddy::Core Qt6::Gui
    PRIVATE bb_project_options)
