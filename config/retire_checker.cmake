# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

# Windows permits renaming a mapped image before it can be overwritten.
# A failure to move it must stop the build, as must a failed new check.
if(EXISTS "${checker}")
    file(RENAME "${checker}" "${checker}.previous")
    file(REMOVE "${checker}.previous")
endif()
