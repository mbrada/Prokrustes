# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Test)

function(bb_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "LIBS")
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARG_LIBS} bb_project_options)
    add_test(NAME ${name} COMMAND ${name})
    # Tests that need a QGuiApplication run without a display.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

bb_add_test(tst_units LIBS BleedBuddy::Core)
bb_add_test(tst_poster LIBS BleedBuddy::Core)
bb_add_test(tst_marks LIBS BleedBuddy::Core)
bb_add_test(tst_adjust LIBS BleedBuddy::Core)
bb_add_test(tst_paper LIBS BleedBuddy::Core)
bb_add_test(tst_photo LIBS BleedBuddy::Core)
bb_add_test(tst_render LIBS BleedBuddy::Render Qt6::PrintSupport)
bb_add_test(tst_imageio LIBS BleedBuddy::Render)
bb_add_test(tst_mainwindow LIBS BleedBuddy::Ui)
bb_add_test(tst_imagefiledialog LIBS BleedBuddy::Ui)

# Command-line smoke tests on data/sample.png (300 x 200 px, 3:2), A4 with the
# default 10 mm margins and overlap. EXPECT is a regex on the output; "×" is two
# bytes in UTF-8, so the patterns match it with ".+".
function(bb_add_cli_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "WILL_FAIL" "EXPECT" "")
    add_test(NAME ${name}
        COMMAND bleedbuddy-cli poster ${CMAKE_CURRENT_SOURCE_DIR}/data/sample.png
                -o ${CMAKE_CURRENT_BINARY_DIR}/${name}.pdf ${ARG_UNPARSED_ARGUMENTS})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(ARG_EXPECT)
        set_tests_properties(${name} PROPERTIES PASS_REGULAR_EXPRESSION "${ARG_EXPECT}")
    endif()
    if(ARG_WILL_FAIL)
        set_tests_properties(${name} PROPERTIES WILL_FAIL TRUE)
    endif()
endfunction()

bb_add_cli_test(cli_width --width 500mm
    EXPECT "500 .+ 333 mm on A4 landscape: 2 .+ 2 = 4 sheets")
bb_add_cli_test(cli_fit_columns --columns 3
    EXPECT "811 .+ 541 mm on A4 landscape: 3 .+ 3 = 9 sheets")
bb_add_cli_test(cli_fit_grid --columns 2 --rows 2
    EXPECT "544 .+ 363 mm on A4 landscape: 2 .+ 2 = 4 sheets")
bb_add_cli_test(cli_thin_strip_note --width 560mm
    EXPECT "last column is only 20 mm wide")
bb_add_cli_test(cli_rejects_size_and_sheets --width 500mm --columns 3 WILL_FAIL)
bb_add_cli_test(cli_rejects_zero_columns --columns 0 WILL_FAIL)
bb_add_cli_test(cli_rejects_bad_length --width 10km WILL_FAIL)
bb_add_cli_test(cli_custom_paper --columns 2 --paper 300x200mm --margin 5mm --overlap 0
    EXPECT "580 .+ 387 mm on 300 .+ 200 mm landscape: 2 .+ 3 = 6 sheets")
