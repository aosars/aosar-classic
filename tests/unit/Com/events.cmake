# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/../../com_event_ids.cmake")
com_event_prefix(ids ${count} "    " ",")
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
