# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# Presets and job files on disk and batch runs, shared by the window and the command line.
add_library(cropsmith_batch STATIC
    batch.cpp batch.h
    jobfile.cpp jobfile.h
    presetstore.cpp presetstore.h
)
add_library(Cropsmith::Batch ALIAS cropsmith_batch)

target_link_libraries(cropsmith_batch
    PUBLIC Cropsmith::Core Cropsmith::Render
    PRIVATE cs_project_options)
