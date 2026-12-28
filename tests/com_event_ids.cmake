# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# The singleton, odd and full sets have 1, 32768 and 65535 IDs.
# Keep the last key separate so a negative case can change only that row.
# Generate short blocks to avoid copying the whole table for each append.
function(com_event_prefix output count prefix suffix)
    set(rows "")
    if(count GREATER 1)
        math(EXPR step "65536 / ${count}")
        foreach(first RANGE 1 65534 512)
            math(EXPR last "${first} + 511")
            if(last GREATER 65534)
                set(last 65534)
            endif()
            set(block "")
            foreach(id RANGE ${first} ${last} ${step})
                string(APPEND block "${prefix}${id}u${suffix}\n")
            endforeach()
            string(APPEND rows "${block}")
        endforeach()
    endif()
    set(${output} "${rows}" PARENT_SCOPE)
endfunction()
