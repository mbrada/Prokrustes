# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# Presets and job files on disk and batch runs, shared by the window and the command line.
add_library(bleedbuddy_batch STATIC
    batch.cpp batch.h
    jobfile.cpp jobfile.h
    presetstore.cpp presetstore.h
)
add_library(BleedBuddy::Batch ALIAS bleedbuddy_batch)

target_link_libraries(bleedbuddy_batch
    PUBLIC BleedBuddy::Core BleedBuddy::Render
    PRIVATE bb_project_options)
