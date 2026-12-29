# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

function(dem_binding)
    set(src "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    if(NOT TEST_MONITOR_ONLY)
        set(unity "${PROJECT_SOURCE_DIR}/tests/vendor/cmock/vendor/unity/src")
        set(support "${PROJECT_SOURCE_DIR}/tests/support")
        set(app test_dem)
        if(AOSAR_ENABLE_DEM_STATUS)
            set(app test_status)
        endif()
        add_executable(dem_binding "${src}/${app}.c"
            "${unity}/unity.c" "${support}/host_det.c")
        target_include_directories(dem_binding PRIVATE "${unity}" "${support}")
        if(TEST_SPLIT_EVENTS)
            target_compile_definitions(dem_binding PRIVATE TEST_SPLIT_EVENTS)
        endif()
    else()
        add_executable(dem_binding "${src}/test_monitor.c")
    endif()
    if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
        target_compile_options(aosar_dem PRIVATE -Werror=unreachable-code)
    endif()
    if(CMAKE_GENERATOR MATCHES "Ninja")
        aosar_track_ecu_inputs(dem_binding)
    endif()
    target_link_libraries(dem_binding PRIVATE AOSAR::Host)
    set_target_properties(dem_binding PROPERTIES
        C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
endfunction()

cmake_language(DEFER CALL dem_binding)
