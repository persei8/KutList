# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 KutList contributors

# The core library depends on Qt Core only, so that it can be used by the
# app, a command line tool and the tests.
add_library(kutlistcore STATIC
    units.cpp units.h
    project.cpp project.h
    projectio.cpp projectio.h
    solution.h
    optimizer.cpp optimizer.h
    linearoptimizer.cpp linearoptimizer.h
    stock.cpp stock.h
    unplaced.cpp unplaced.h
    csvimport.cpp csvimport.h
)

generate_export_header(kutlistcore BASE_NAME kutlistcore)

target_include_directories(kutlistcore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
)

set_target_properties(kutlistcore PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_definitions(kutlistcore PUBLIC KUTLISTCORE_STATIC_DEFINE)

find_package(Threads REQUIRED)
target_link_libraries(kutlistcore PUBLIC Qt6::Core Threads::Threads)
