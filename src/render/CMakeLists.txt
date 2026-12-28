# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 KutList contributors

# Drawing and export (PDF, SVG, PNG, CSV, labels). Shared by the app and the
# command line tool; needs Qt Gui but no QML.
add_library(kutlistrender STATIC
    colorscheme.h
    layoutrenderer.cpp layoutrenderer.h
    exporters.cpp exporters.h
)

target_include_directories(kutlistrender PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(kutlistrender PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(kutlistrender PUBLIC
    kutlistcore
    Qt6::Gui
    Qt6::Svg
    KF6::I18n
)

if(TARGET KF6::Prison)
    target_link_libraries(kutlistrender PRIVATE KF6::Prison)
    target_compile_definitions(kutlistrender PUBLIC HAVE_PRISON)
endif()
