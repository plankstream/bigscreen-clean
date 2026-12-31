add_executable(bigscreen-clean-helper main.cpp)
target_compile_definitions(bigscreen-clean-helper PRIVATE PROFILE_DIR="${PROFILE_DIR}")
target_link_libraries(bigscreen-clean-helper PRIVATE Qt::Core)
install(TARGETS bigscreen-clean-helper DESTINATION ${KDE_INSTALL_LIBEXECDIR})
# Fedora's profile adds the media formats with this script
install(PROGRAMS codecs-fedora.sh DESTINATION ${KDE_INSTALL_LIBEXECDIR} RENAME bigscreen-clean-codecs-fedora)
install(PROGRAMS codecs-transactional.sh DESTINATION ${KDE_INSTALL_LIBEXECDIR} RENAME bigscreen-clean-codecs-transactional)
install(PROGRAMS aura-stream.sh DESTINATION ${KDE_INSTALL_LIBEXECDIR} RENAME bigscreen-clean-aura-stream)
