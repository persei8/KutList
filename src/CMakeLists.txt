# SPDX-License-Identifier: BSD-3-Clause
# SPDX-FileCopyrightText: 2026 KutList contributors

add_subdirectory(core)

if(BUILD_APP)
    add_subdirectory(app)
endif()
