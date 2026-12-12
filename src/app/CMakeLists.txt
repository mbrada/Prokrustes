# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# The UI lives in a library so tests can drive it; main.cpp stays thin.
add_library(cropsmith_ui STATIC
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
add_library(Cropsmith::Ui ALIAS cropsmith_ui)

# The window icon; scripts/make-icons.sh renders the PNGs from icons/cropsmith.svg.
set(cs_icons ${CS_ICON_SIZES})
list(TRANSFORM cs_icons PREPEND icons/cropsmith-)
list(TRANSFORM cs_icons APPEND .png)
qt_add_resources(cropsmith_ui "icons"
    PREFIX "/cropsmith/icons"
    BASE icons
    FILES ${cs_icons})

# The icons of the actions, SVG drawn in the colours of the palette (actionicon.cpp).
set(cs_action_icons
    add-images batch calibration crop delete-preset edit-image export-pdf gamut-warning next-sheet
    open-images open-job previous-sheet print quit redo remove-images reset-adjust rotate-left
    rotate-right save-job save-preset soft-proof undo)
list(TRANSFORM cs_action_icons PREPEND icons/actions/)
list(TRANSFORM cs_action_icons APPEND .svg)
qt_add_resources(cropsmith_ui "action_icons"
    PREFIX "/cropsmith/icons"
    BASE icons
    FILES ${cs_action_icons})

target_link_libraries(cropsmith_ui
    PUBLIC Cropsmith::Batch Qt6::Widgets Qt6::PrintSupport Qt6::Concurrent
    PRIVATE Qt6::Svg cs_project_options)

qt_add_executable(cropsmith WIN32 main.cpp)
target_link_libraries(cropsmith PRIVATE Cropsmith::Ui cs_project_options)
cs_windows_resources(cropsmith "Cropsmith print layout studio")

install(TARGETS cropsmith RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
