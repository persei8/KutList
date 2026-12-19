# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 KutList contributors

add_executable(kutlist-cli main.cpp)
target_include_directories(kutlist-cli PRIVATE ${CMAKE_BINARY_DIR}/src)
target_link_libraries(kutlist-cli PRIVATE kutlistcore kutlistrender Qt6::Gui KF6::I18n)
install(TARGETS kutlist-cli ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
