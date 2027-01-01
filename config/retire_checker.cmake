# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

# Windows permits renaming a mapped image before it can be overwritten.
# A failure to move it must stop the build, as must a failed new check.
if(EXISTS "${checker}")
    # A reader without delete sharing can briefly block even a rename.
    file(RENAME "${checker}" "${checker}.previous" RESULT result)
    if(NOT result STREQUAL "0")
        message(STATUS "Retrying executable rename: ${checker}")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1
            COMMAND_ERROR_IS_FATAL ANY)
        file(RENAME "${checker}" "${checker}.previous")
    endif()
    file(REMOVE "${checker}.previous")
endif()
