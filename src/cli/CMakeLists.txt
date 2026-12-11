qt_add_executable(bleedbuddy-cli main.cpp)
target_link_libraries(bleedbuddy-cli PRIVATE BleedBuddy::Render bb_project_options)

install(TARGETS bleedbuddy-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
