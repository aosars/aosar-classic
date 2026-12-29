# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)
project(aosar_classic VERSION 0.0.0 LANGUAGES C)

set(AOSAR_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/config/host" CACHE PATH
    "ECU configuration directory containing include/ and src/"
)
set(AOSAR_TRUSTED_CONFIG_DIR "" CACHE PATH
    "Reviewed external ECU directory approved for host execution"
)
file(REAL_PATH "${AOSAR_CONFIG_DIR}" ecu_dir
    BASE_DIRECTORY "${PROJECT_SOURCE_DIR}"
)

# Native and cross validation both run a host program linked with ECU
# objects. Pin approval to one resolved path, independent of selection.
file(REAL_PATH "${PROJECT_SOURCE_DIR}" classic_source)
if(NOT ecu_dir STREQUAL "${classic_source}/config/host" AND
   NOT ecu_dir STREQUAL "${classic_source}/config/host-three" AND
   NOT ecu_dir STREQUAL AOSAR_TRUSTED_CONFIG_DIR)
    message(FATAL_ERROR
        "External ECU requires AOSAR_TRUSTED_CONFIG_DIR to match its "
        "resolved path. Review the sources before allowing host execution "
        "for ${ecu_dir}."
    )
endif()

# Match the resolved ECU directory literally in file(GLOB...) patterns.
# Keep the original path for approval, source paths and file reads.
string(REGEX REPLACE "([][?*])" "[\\1]" ecu_glob "${ecu_dir}")

set(aosar_pdu_modules CanIf LSduR PduR Com)
set(aosar_table_modules ${aosar_pdu_modules} CanSM)
option(AOSAR_ENABLE_COMM "Build native ComM with the selected ECU" OFF)
if(AOSAR_ENABLE_COMM)
    foreach(path IN ITEMS include/ComM_Cfg.h src/ComM_Cfg.c)
        if(NOT EXISTS "${ecu_dir}/${path}")
            message(FATAL_ERROR "Native ComM requires ${path}")
        endif()
    endforeach()
    list(APPEND aosar_table_modules ComM)
endif()
set(aosar_comm_modules ${aosar_table_modules})
if(EXISTS "${ecu_dir}/include/CanTp_Cfg.h")
    list(APPEND aosar_comm_modules CanTp)
    if(EXISTS "${ecu_dir}/src/CanTp_Cfg.c")
        list(APPEND aosar_table_modules CanTp)
    endif()
elseif(EXISTS "${ecu_dir}/src/CanTp_Cfg.c")
    message(FATAL_ERROR "CanTp_Cfg.c requires include/CanTp_Cfg.h")
endif()
list(TRANSFORM aosar_comm_modules PREPEND "AOSAR::"
    OUTPUT_VARIABLE comm_targets
)

if(EXISTS "${ecu_dir}/include/Nm_Cfg.h")
    set(aosar_nm_modules Nm CanNm OsekNm)
    set(nm_targets AOSAR::Nm AOSAR::CanNm AOSAR::OsekNm)
    list(APPEND comm_targets ${nm_targets})
endif()

option(AOSAR_ENABLE_DEM "Build native Dem with the selected ECU" OFF)
option(AOSAR_ENABLE_DEM_STATUS "Own Dem cycle, UDS and DTC state" OFF)
if(AOSAR_ENABLE_DEM_STATUS)
    if(NOT AOSAR_ENABLE_DEM)
        message(FATAL_ERROR "Dem status requires native Dem")
    endif()
    foreach(table IN ITEMS DemCycle DemDtc)
        file(GLOB pair CONFIGURE_DEPENDS
            "${ecu_glob}/include/Aosar_${table}_Cfg.h"
            "${ecu_glob}/src/Aosar_${table}_Cfg.c")
        if(pair OR table STREQUAL "DemCycle")
            list(LENGTH pair count)
            if(NOT count EQUAL 2)
                message(FATAL_ERROR "Incomplete ${table} binding")
            endif()
            list(APPEND aosar_status_tables "${table}")
        endif()
    endforeach()
endif()
if(AOSAR_ENABLE_DEM)
    foreach(path IN ITEMS include/Dem_Cfg.h src/Aosar_Dem_Cfg.c)
        if(NOT EXISTS "${ecu_dir}/${path}")
            message(FATAL_ERROR "Native Dem requires ${path}")
        endif()
    endforeach()
    set(aosar_diagnostic_modules Dem)
    file(GLOB storage CONFIGURE_DEPENDS
        "${ecu_glob}/include/Aosar_DemNvM_Cfg.h"
        "${ecu_glob}/src/Aosar_DemNvM_Cfg.c")
    if(storage)
        list(LENGTH storage count)
        if(NOT count EQUAL 2)
            message(FATAL_ERROR "Incomplete Dem NvM binding")
        endif()
        list(APPEND aosar_diagnostic_modules NvM)
    endif()
    foreach(api IN ITEMS Dem.h Rte_Dem_Type.h SchM_Dem.h Dem_Config.h
            NvM.h SchM_NvM.h Aosar_DemNvM.h Aosar_Dem.h)
        file(GLOB shadow CONFIGURE_DEPENDS "${ecu_glob}/include/${api}")
        if(shadow)
            message(FATAL_ERROR "Native Dem conflicts with ECU header ${api}")
        endif()
    endforeach()
endif()

add_subdirectory(bsw)
add_subdirectory(config)

if(NOT CMAKE_CROSSCOMPILING)
    add_subdirectory(adapters/host)
elseif(AOSAR_DET_PLATFORM_DIR)
    target_include_directories(aosar_det PRIVATE "${AOSAR_DET_PLATFORM_DIR}")
endif()

if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_CROSSCOMPILING)
    # VS Code runs the CTest dashboard test step (-T Test).
    include(CTest)
    if(NOT BUILD_TESTING)
        # Clear stale tests when reconfiguring an existing build tree.
        enable_testing()
    endif()
    if(BUILD_TESTING OR EXISTS "${PROJECT_SOURCE_DIR}/tests/CMakeLists.txt")
        add_subdirectory(tests)
    endif()
endif()
