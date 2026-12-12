# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_executable(prokrustes-cli main.cpp)
target_link_libraries(prokrustes-cli PRIVATE Prokrustes::Batch pk_project_options)
pk_windows_resources(prokrustes-cli "Prokrustes command line")

install(TARGETS prokrustes-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
