# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 KutList contributors

cmake_minimum_required(VERSION 3.22)

project(kutlist VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(QT_MIN_VERSION "6.7.0")
set(KF_MIN_VERSION "6.16.0")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BUILD_APP "Build the Kirigami application (needs KDE Frameworks)" ON)

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMSetupVersion)
include(ECMGenerateHeaders)
include(ECMQmlModule)
include(FeatureSummary)
include(GenerateExportHeader)

ecm_setup_version(${PROJECT_VERSION}
    VARIABLE_PREFIX KUTLIST
    VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/src/kutlist-version.h"
)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core)

if(BUILD_TESTING)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
endif()

if(BUILD_APP)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui Qml Quick QuickControls2 Widgets Concurrent Svg)
    find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Kirigami CoreAddons I18n Config)
    find_package(KF6 ${KF_MIN_VERSION} COMPONENTS Crash IconThemes)
    if(UNIX AND NOT APPLE AND NOT ANDROID)
        # Real paths of files opened through the Flatpak document portal.
        find_package(Qt6 ${QT_MIN_VERSION} COMPONENTS DBus)
    endif()
    find_package(KF6Prison ${KF_MIN_VERSION})
    set_package_properties(KF6Prison PROPERTIES TYPE OPTIONAL PURPOSE "QR codes on part labels")
    find_package(KF6KirigamiAddons 1.3.0 REQUIRED)
    set_package_properties(KF6KirigamiAddons PROPERTIES TYPE REQUIRED PURPOSE "Form cards, settings window and about page")
endif()

add_subdirectory(src)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

if(BUILD_APP)
    ki18n_install(po)
endif()

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
