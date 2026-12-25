# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# The UI lives in a library so tests can drive it; main.cpp stays thin.
add_library(prokrustes_ui STATIC
    actionicon.cpp actionicon.h
    application.cpp application.h
    batchdialog.cpp batchdialog.h
    bookletpanel.cpp bookletpanel.h
    contactpanel.cpp contactpanel.h
    cropeditor.cpp cropeditor.h
    editimagedialog.cpp editimagedialog.h
    fieldspanel.cpp fieldspanel.h
    gridpanel.cpp gridpanel.h
    imagefiledialog.cpp imagefiledialog.h
    imagelist.cpp imagelist.h
    jobcommand.cpp jobcommand.h
    lengthspinbox.cpp lengthspinbox.h
    mainwindow.cpp mainwindow.h
    modepanel.cpp modepanel.h
    modetabs.cpp modetabs.h
    pagepreview.cpp pagepreview.h
    photopanel.cpp photopanel.h
    posterpanel.cpp posterpanel.h
    printing.cpp printing.h
    recentfiles.cpp recentfiles.h
    textpanel.cpp textpanel.h
)
add_library(Prokrustes::Ui ALIAS prokrustes_ui)

# The window icon; scripts/make-icons.sh renders the PNGs from icons/prokrustes.svg.
set(pk_icons ${PK_ICON_SIZES})
list(TRANSFORM pk_icons PREPEND icons/prokrustes-)
list(TRANSFORM pk_icons APPEND .png)
qt_add_resources(prokrustes_ui "icons"
    PREFIX "/prokrustes/icons"
    BASE icons
    FILES ${pk_icons})

# The icons of the actions, SVG drawn in the colours of the palette (actionicon.cpp).
set(pk_action_icons
    add-images batch calibration crop delete-preset edit-image export-pdf gamut-warning
    mirror-horizontally mirror-vertically next-sheet open-images open-job open-recent
    previous-sheet print quit redo remove-images reset-adjust rotate-left rotate-right save-job
    save-preset soft-proof undo)
list(TRANSFORM pk_action_icons PREPEND icons/actions/)
list(TRANSFORM pk_action_icons APPEND .svg)
qt_add_resources(prokrustes_ui "action_icons"
    PREFIX "/prokrustes/icons"
    BASE icons
    FILES ${pk_action_icons})

target_link_libraries(prokrustes_ui
    PUBLIC Prokrustes::Batch Qt6::Widgets Qt6::PrintSupport Qt6::Concurrent
    PRIVATE Qt6::Svg pk_project_options)

qt_add_executable(prokrustes WIN32 main.cpp)
target_link_libraries(prokrustes PRIVATE Prokrustes::Ui pk_project_options)
pk_windows_resources(prokrustes "Prokrustes print layout studio")

install(TARGETS prokrustes RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
