qt_add_executable(bigscreen-clean
    main.cpp
    translations.cpp
    translations.h
    displaywatcher.cpp
    displaywatcher.h
    mediawatcher.cpp
    mediawatcher.h
    system.cpp
    system.h
    themes.cpp
    wallet.cpp
)

ecm_add_qml_module(bigscreen-clean
    URI io.github.plankstream.bigscreenclean
    GENERATE_PLUGIN_SOURCE
    NO_IMPORT_SCAN
    DEPENDENCIES
        QtQuick
        org.kde.bigscreen.ui
        org.kde.kirigami
)

set_source_files_properties(qml/Plan.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

ecm_target_qml_sources(bigscreen-clean SOURCES
    qml/AppsPage.qml
    qml/Cli.qml
    qml/CouchPage.qml
    qml/Main.qml
    qml/Plan.qml
    qml/ReviewPage.qml
    qml/ScreenPage.qml
    qml/ServicesPage.qml
    qml/ThemePage.qml
    qml/TvAppsPage.qml
    qml/WelcomePage.qml
)

ecm_target_qml_sources(bigscreen-clean PATH components SOURCES
    qml/components/StepPage.qml
)

qt_add_resources(bigscreen-clean "icon"
    PREFIX "/"
    BASE ".."
    FILES ../io.github.plankstream.BigscreenClean.svg
)

target_compile_definitions(bigscreen-clean PRIVATE
    PROJECT_VERSION="${PROJECT_VERSION}"
    PROFILE_DIR="${PROFILE_DIR}"
    HELPER_PATH="${HELPER_PATH}"
    AURA_STREAM_PATH="${AURA_STREAM_PATH}"
)

target_link_libraries(bigscreen-clean PRIVATE
    Qt::Core
    Qt::DBus
    Qt::Gui
    Qt::Qml
    Qt::Quick
    Qt::QuickControls2
    KF6::ConfigCore
    KF6::CoreAddons
    KF6::I18n
    KF6::I18nQml
    KF6::Service
)

install(TARGETS bigscreen-clean ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
