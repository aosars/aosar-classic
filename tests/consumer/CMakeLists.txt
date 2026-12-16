# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)
project(host_consumer LANGUAGES C)

set(BUILD_TESTING OFF)
add_compile_definitions(
    AOSAR_HOST_TX_NOTIFICATIONS=STD_ON
    CANSM_TRCV_SUPPORT=STD_ON
)
set(AOSAR_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../config/host-three")
add_subdirectory(../.. classic)

if(MSVC)
    set(CMAKE_C_STANDARD 11)
else()
    set(CMAKE_C_STANDARD 99)
endif()
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# The executable must receive the ECU objects through a private dependency.
add_library(receiver STATIC receiver.c ../support/host_pn.c)
target_link_libraries(receiver PRIVATE AOSAR::Host)
add_executable(consumer main.c)
target_link_libraries(consumer PRIVATE receiver)
enable_testing()
add_test(NAME private_host_link COMMAND consumer)
