# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

function(comm_binding)
    add_executable(comm_binding
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/test_binding.c"
    )
    target_link_libraries(comm_binding PRIVATE AOSAR::Host)
    set_target_properties(comm_binding PROPERTIES
        C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
    )
endfunction()

cmake_language(DEFER CALL comm_binding)
