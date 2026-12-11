# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# The UI lives in a library so tests can drive it; main.cpp stays thin.
add_library(bleedbuddy_ui STATIC
    batchdialog.cpp batchdialog.h
    contactpanel.cpp contactpanel.h
    cropdialog.cpp cropdialog.h
    cropeditor.cpp cropeditor.h
    gridpanel.cpp gridpanel.h
    imagefiledialog.cpp imagefiledialog.h
    imagelist.cpp imagelist.h
    lengthspinbox.cpp lengthspinbox.h
    mainwindow.cpp mainwindow.h
    modepanel.cpp modepanel.h
    pagepreview.cpp pagepreview.h
    photopanel.cpp photopanel.h
    posterpanel.cpp posterpanel.h
    printing.cpp printing.h
)
add_library(BleedBuddy::Ui ALIAS bleedbuddy_ui)

target_link_libraries(bleedbuddy_ui
    PUBLIC BleedBuddy::Batch Qt6::Widgets Qt6::PrintSupport Qt6::Concurrent
    PRIVATE bb_project_options)

qt_add_executable(bleedbuddy WIN32 main.cpp)
target_link_libraries(bleedbuddy PRIVATE BleedBuddy::Ui bb_project_options)

install(TARGETS bleedbuddy RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
