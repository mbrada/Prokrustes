# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# The UI lives in a library so tests can drive it; main.cpp stays thin.
add_library(bleedbuddy_ui STATIC
    actionicon.cpp actionicon.h
    application.cpp application.h
    batchdialog.cpp batchdialog.h
    contactpanel.cpp contactpanel.h
    cropeditor.cpp cropeditor.h
    editimagedialog.cpp editimagedialog.h
    gridpanel.cpp gridpanel.h
    imagefiledialog.cpp imagefiledialog.h
    imagelist.cpp imagelist.h
    jobcommand.cpp jobcommand.h
    lengthspinbox.cpp lengthspinbox.h
    mainwindow.cpp mainwindow.h
    modepanel.cpp modepanel.h
    pagepreview.cpp pagepreview.h
    photopanel.cpp photopanel.h
    posterpanel.cpp posterpanel.h
    printing.cpp printing.h
)
add_library(BleedBuddy::Ui ALIAS bleedbuddy_ui)

# The window icon; scripts/make-icons.sh renders the PNGs from icons/bleedbuddy.svg.
set(bb_icons ${BB_ICON_SIZES})
list(TRANSFORM bb_icons PREPEND icons/bleedbuddy-)
list(TRANSFORM bb_icons APPEND .png)
qt_add_resources(bleedbuddy_ui "icons"
    PREFIX "/bleedbuddy/icons"
    BASE icons
    FILES ${bb_icons})

# The icons of the actions, SVG drawn in the colours of the palette (actionicon.cpp).
set(bb_action_icons
    add-images batch calibration crop delete-preset edit-image export-pdf gamut-warning next-sheet
    open-images open-job previous-sheet print quit redo remove-images reset-adjust rotate-left
    rotate-right save-job save-preset soft-proof undo)
list(TRANSFORM bb_action_icons PREPEND icons/actions/)
list(TRANSFORM bb_action_icons APPEND .svg)
qt_add_resources(bleedbuddy_ui "action_icons"
    PREFIX "/bleedbuddy/icons"
    BASE icons
    FILES ${bb_action_icons})

target_link_libraries(bleedbuddy_ui
    PUBLIC BleedBuddy::Batch Qt6::Widgets Qt6::PrintSupport Qt6::Concurrent
    PRIVATE Qt6::Svg bb_project_options)

qt_add_executable(bleedbuddy WIN32 main.cpp)
target_link_libraries(bleedbuddy PRIVATE BleedBuddy::Ui bb_project_options)
bb_windows_resources(bleedbuddy "BleedBuddy print layout studio")

install(TARGETS bleedbuddy RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
