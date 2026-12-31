cmake_minimum_required(VERSION 3.30)

project(BigscreenClean VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(QT_MIN_VERSION "6.11.0")
set(KF6_MIN_VERSION "6.14.0")

find_package(ECM ${KF6_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMQmlModule)
include(ECMFindQmlModule)
include(FeatureSummary)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 DBus)
find_package(KF6 ${KF6_MIN_VERSION} REQUIRED COMPONENTS Config CoreAddons I18n Kirigami Service)

ecm_find_qmlmodule(org.kde.bigscreen.ui 1.0)

set(PROFILE_DIR "${KDE_INSTALL_FULL_DATADIR}/bigscreen-clean/profiles")
set(HELPER_PATH "${KDE_INSTALL_FULL_LIBEXECDIR}/bigscreen-clean-helper")
# Streaming tiles open their website in Aura through this, with Widevine from Chrome
set(AURA_STREAM_PATH "${KDE_INSTALL_FULL_LIBEXECDIR}/bigscreen-clean-aura-stream")

add_subdirectory(app)
add_subdirectory(helper)

install(FILES data/profiles/opensuse.json data/profiles/opensuse-transactional.json data/profiles/fedora.json DESTINATION ${KDE_INSTALL_DATADIR}/bigscreen-clean/profiles)
install(FILES io.github.plankstream.BigscreenClean.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES io.github.plankstream.BigscreenClean.svg DESTINATION ${KDE_INSTALL_FULL_ICONDIR}/hicolor/scalable/apps/)
# The streaming services offered: one file each, and its picture. People add their own beside them
# in ~/.local/share/bigscreen-clean/streaming.
file(GLOB STREAMING_FILES data/streaming/*.yaml data/streaming/*.svg data/streaming/*.png)
install(FILES ${STREAMING_FILES} DESTINATION ${KDE_INSTALL_DATADIR}/bigscreen-clean/streaming)
# The themes offered: one folder each, with the parts it changes. People add their own beside them in
# ~/.local/share/bigscreen-clean/themes.
install(DIRECTORY data/themes/ DESTINATION ${KDE_INSTALL_DATADIR}/bigscreen-clean/themes
        FILES_MATCHING PATTERN "theme.yaml" PATTERN "*.colors" PATTERN "*.svg" PATTERN "*.png" PATTERN "*.jpg" PATTERN "*.jpeg" PATTERN "*.webp" PATTERN "*.wav")
# The moving wallpaper, for themes whose picture comes in layers that move
install(DIRECTORY data/wallpaper/io.github.plankstream.bigscreenclean.moving DESTINATION ${KDE_INSTALL_DATADIR}/plasma/wallpapers
        FILES_MATCHING PATTERN "metadata.json" PATTERN "*.qml" PATTERN "*.xml")
install(PROGRAMS data/io.github.plankstream.BigscreenClean.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES data/io.github.plankstream.BigscreenClean.autostart.desktop DESTINATION ${KDE_INSTALL_AUTOSTARTDIR} RENAME io.github.plankstream.BigscreenClean.desktop)
install(FILES data/io.github.plankstream.BigscreenClean.displays.desktop DESTINATION ${KDE_INSTALL_AUTOSTARTDIR})
install(FILES data/io.github.plankstream.BigscreenClean.media.desktop DESTINATION ${KDE_INSTALL_AUTOSTARTDIR})
configure_file(data/io.github.plankstream.bigscreenclean.policy.in ${CMAKE_CURRENT_BINARY_DIR}/io.github.plankstream.bigscreenclean.policy @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/io.github.plankstream.bigscreenclean.policy DESTINATION ${KDE_INSTALL_DATADIR}/polkit-1/actions)

# The Cockpit page, packaged on its own as cockpit-bigscreen-clean
install(FILES cockpit/manifest.json cockpit/index.html cockpit/app.js cockpit/app.css
        DESTINATION ${KDE_INSTALL_DATADIR}/cockpit/bigscreen-clean)

if(EXISTS ${CMAKE_SOURCE_DIR}/po)
    ki18n_install(po)
endif()

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
