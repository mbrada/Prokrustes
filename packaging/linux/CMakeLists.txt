# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# Desktop integration on Linux: the menu entry, the icon in the hicolor theme, AppStream
# metadata for software centres and the MIME type of job files. `cmake --install` puts
# them under the prefix, and scripts/appimage.sh takes them into the AppImage from there.
set(app_id ${PK_APP_ID})
install(FILES ${app_id}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${app_id}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES ${app_id}.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)

set(icons ${PROJECT_SOURCE_DIR}/src/app/icons)
foreach(size IN LISTS PK_ICON_SIZES)
    install(FILES ${icons}/prokrustes-${size}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
        RENAME ${app_id}.png)
endforeach()
install(FILES ${icons}/prokrustes.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    RENAME ${app_id}.svg)

# The validators come with desktop-file-utils and appstream; without them, no test.
if(BUILD_TESTING)
    find_program(DESKTOP_FILE_VALIDATE_EXECUTABLE desktop-file-validate)
    if(DESKTOP_FILE_VALIDATE_EXECUTABLE)
        add_test(NAME linux_desktop_file
            COMMAND ${DESKTOP_FILE_VALIDATE_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/${app_id}.desktop)
        # It prints problems but returns 0 for hints.
        set_tests_properties(linux_desktop_file PROPERTIES FAIL_REGULAR_EXPRESSION ".")
    endif()
    find_program(APPSTREAMCLI_EXECUTABLE appstreamcli)
    if(APPSTREAMCLI_EXECUTABLE)
        add_test(NAME linux_metainfo
            COMMAND ${APPSTREAMCLI_EXECUTABLE} validate --no-net
                    ${CMAKE_CURRENT_SOURCE_DIR}/${app_id}.metainfo.xml)
    endif()
endif()
