# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_executable(bleedbuddy-cli main.cpp)
target_link_libraries(bleedbuddy-cli PRIVATE BleedBuddy::Batch bb_project_options)
bb_windows_resources(bleedbuddy-cli "BleedBuddy command line")

install(TARGETS bleedbuddy-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
