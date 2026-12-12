# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_executable(cropsmith-cli main.cpp)
target_link_libraries(cropsmith-cli PRIVATE Cropsmith::Batch cs_project_options)
cs_windows_resources(cropsmith-cli "Cropsmith command line")

install(TARGETS cropsmith-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
