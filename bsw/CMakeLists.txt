# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Keep implementation settings private to Classic targets.
function(aosar_configure_c11 target)
    if(CMAKE_CROSSCOMPILING OR NOT PROJECT_IS_TOP_LEVEL)
        set_property(TARGET ${target} PROPERTY EXCLUDE_FROM_ALL ON)
    endif()
    set_target_properties(${target} PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX)
    elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Werror
        )
    endif()
endfunction()

add_library(aosar_types INTERFACE)
add_library(AOSAR::Types ALIAS aosar_types)
target_compile_features(aosar_types INTERFACE c_std_99)
target_sources(aosar_types INTERFACE
    FILE_SET HEADERS
    BASE_DIRS include
    FILES
        include/Platform_Types.h
        include/Std_Types.h
        include/Can_GeneralTypes.h
)

add_subdirectory(system/Det)
add_subdirectory(system/SchM)
