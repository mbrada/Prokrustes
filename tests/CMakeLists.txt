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
bb_add_test(tst_render LIBS BleedBuddy::Render Qt6::PrintSupport)
bb_add_test(tst_mainwindow LIBS BleedBuddy::Ui)
