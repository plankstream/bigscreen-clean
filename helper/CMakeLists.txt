add_executable(bigscreen-clean-helper main.cpp)
target_compile_definitions(bigscreen-clean-helper PRIVATE PROFILE_DIR="${PROFILE_DIR}")
target_link_libraries(bigscreen-clean-helper PRIVATE Qt::Core)
install(TARGETS bigscreen-clean-helper DESTINATION ${KDE_INSTALL_LIBEXECDIR})
