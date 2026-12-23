# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 KutList contributors

add_executable(kutlist
    main.cpp
)

ecm_add_qml_module(kutlist
    URI io.github.persei8.kutlist
    GENERATE_PLUGIN_SOURCE
)

target_sources(kutlist PRIVATE
    projectcontroller.cpp projectcontroller.h
    tablemodels.cpp tablemodels.h
    sheetview.cpp sheetview.h
)

ecm_target_qml_sources(kutlist SOURCES
    qml/Main.qml
    qml/InputPage.qml
    qml/ResultPage.qml
    qml/EditableTable.qml
    qml/OptionsView.qml
    qml/BulkEditDialog.qml
    qml/CsvImportDialog.qml
    qml/StatisticsBar.qml
    qml/WorkshopPage.qml
    qml/GrainIcon.qml
    qml/EdgesIcon.qml
    qml/PartSymbol.qml
    qml/EdgeDialog.qml
)

# Built-in copy of the application icon, used when the icon theme does not
# have it (e.g. when running a self-compiled build that is not installed).
qt_add_resources(kutlist "appicon"
    PREFIX "/icons"
    FILES io.github.persei8.KutList.svg
)

# Example project offered on the first start.
qt_add_resources(kutlist "examples"
    PREFIX "/"
    BASE ${CMAKE_SOURCE_DIR}/docs
    FILES ${CMAKE_SOURCE_DIR}/docs/examples/base-cabinet.kutlist
)

target_include_directories(kutlist PRIVATE ${CMAKE_BINARY_DIR}/src)

target_link_libraries(kutlist PRIVATE
    kutlistcore
    kutlistrender
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Widgets
    Qt6::Concurrent
    KF6::I18n
    KF6::I18nQml
    KF6::CoreAddons
    KF6::ConfigCore
)

if(TARGET KF6::Crash)
    target_link_libraries(kutlist PRIVATE KF6::Crash)
    target_compile_definitions(kutlist PRIVATE HAVE_KCRASH)
endif()
if(TARGET Qt6::DBus)
    target_link_libraries(kutlist PRIVATE Qt6::DBus)
    target_compile_definitions(kutlist PRIVATE HAVE_QTDBUS)
endif()
if(TARGET KF6::IconThemes)
    target_link_libraries(kutlist PRIVATE KF6::IconThemes)
    target_compile_definitions(kutlist PRIVATE HAVE_KICONTHEMES)
endif()

if(APPLE)
    set_target_properties(kutlist PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME KutList
        MACOSX_BUNDLE_BUNDLE_NAME KutList
        MACOSX_BUNDLE_GUI_IDENTIFIER io.github.persei8.KutList
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    )
elseif(WIN32)
    set_target_properties(kutlist PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

install(TARGETS kutlist ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(PROGRAMS io.github.persei8.KutList.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES io.github.persei8.KutList.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES io.github.persei8.KutList.mime.xml DESTINATION ${KDE_INSTALL_MIMEDIR})
install(FILES io.github.persei8.KutList.svg DESTINATION ${KDE_INSTALL_FULL_ICONDIR}/hicolor/scalable/apps)
