# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# Keep the last row separate so the negative case changes only that ID.
set(ids "")
if(count GREATER 1)
    # Build short blocks to avoid copying the entire prefix on every append.
    math(EXPR step "65536 / ${count}")
    foreach(first RANGE 1 65534 512)
        math(EXPR last "${first} + 511")
        if(last GREATER 65534)
            set(last 65534)
        endif()
        set(block "")
        foreach(id RANGE ${first} ${last} ${step})
            string(APPEND block "    ${id}u,\n")
        endforeach()
        string(APPEND ids "${block}")
    endforeach()
endif()
string(APPEND ids "    ${tail}u,\n")
get_filename_component(name "${output}" NAME)
file(WRITE "${output}" "/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file ${name}
 * @brief Read-only Dem IDs for the Com lookup test.
 */

#include \"Com_Config.h\"
#include \"Std_Types.h\"

const uint32 Com_TimeoutEventIds[COM_TIMEOUT_EVENT_COUNT] = {
${ids}};
")
