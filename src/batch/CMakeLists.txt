# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# Presets and job files on disk and batch runs, shared by the window and the command line.
add_library(prokrustes_batch STATIC
    batch.cpp batch.h
    data.cpp data.h
    jobfile.cpp jobfile.h
    presetstore.cpp presetstore.h
)
add_library(Prokrustes::Batch ALIAS prokrustes_batch)

target_link_libraries(prokrustes_batch
    PUBLIC Prokrustes::Core Prokrustes::Render
    PRIVATE pk_project_options)
