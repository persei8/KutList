# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 KutList contributors

include(ECMAddTests)

ecm_add_tests(
    unitstest.cpp
    cutsizetest.cpp
    projectiotest.cpp
    optimizertest.cpp
    csvimporttest.cpp
    LINK_LIBRARIES kutlistcore Qt6::Test
)

target_compile_definitions(projectiotest PRIVATE KUTLIST_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_compile_definitions(optimizertest PRIVATE KUTLIST_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
