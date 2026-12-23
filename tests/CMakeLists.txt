# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 KutList contributors

include(ECMAddTests)

ecm_add_tests(
    unitstest.cpp
    cutsizetest.cpp
    projectiotest.cpp
    optimizertest.cpp
    csvimporttest.cpp
    lineartest.cpp
    unplacedtest.cpp
    LINK_LIBRARIES kutlistcore Qt6::Test
)

target_compile_definitions(projectiotest PRIVATE KUTLIST_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_compile_definitions(optimizertest PRIVATE KUTLIST_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")

if(BUILD_APP)
    # Tests for the table models and controller, built from the app sources.
    add_executable(modelstest
        modelstest.cpp
        ${CMAKE_SOURCE_DIR}/src/app/projectcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/app/tablemodels.cpp
    )
    target_include_directories(modelstest PRIVATE ${CMAKE_SOURCE_DIR}/src/app)
    target_link_libraries(modelstest PRIVATE kutlistcore kutlistrender Qt6::Test Qt6::Gui Qt6::Qml Qt6::Concurrent KF6::I18n KF6::ConfigCore)
    add_test(NAME modelstest COMMAND modelstest)
    set_tests_properties(modelstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(exporttest exporttest.cpp)
    target_link_libraries(exporttest PRIVATE kutlistcore kutlistrender Qt6::Test Qt6::Gui)
    target_compile_definitions(exporttest PRIVATE KUTLIST_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
    add_test(NAME exporttest COMMAND exporttest)
    set_tests_properties(exporttest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LANGUAGE=en")
endif()
