# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/dem/status.cmake")
list(APPEND configure -DTEST_EXTERNAL=ON)
set_priorities()
enable_fdc()
change("${dtc}" "ON_FDC_THRESHOLD" "ON_TEST_FAILED")
change("${dtc}" "ON_CONFIRMED" "ON_TEST_FAILED")
change("${dtc}" "16u, 0xffu" "1u, 0xffu")
change("${dtc}" "8u, 0x0fu" "1u, 0x0fu")
configure_file("${fixture}/Dem_Externals.h"
    "${ecu}/include/Dem_Externals.h" COPYONLY)
string(CONCAT options "#define AOSAR_DEMDTC_CFG_H\n"
    "#define AOSAR_DEM_EXTENDED_ELEMENT_COUNT 17u\n"
    "#define AOSAR_DEM_EXTERNAL_READER_COUNT 2u\n"
    "#define AOSAR_DEM_EXTERNAL_RECORD_COUNT 13u\n"
    "#define AOSAR_DEM_EXTERNAL_BYTES 15u")
change("${keys}" "#define AOSAR_DEMDTC_CFG_H" "${options}")
change("${block}" "NVM_BYTES 80u" "NVM_BYTES 112u")
string(CONCAT entries "#define AOSAR_DEM_NVM_RECORD 92u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 9u\n"
    "#define AOSAR_DEM_NVM_AGING_COUNT 3u\n"
    "#define AOSAR_DEM_NVM_ENTRY_COUNT 2u")
change("${block}" "${shutdown}" "${entries}")
run_dem(OFF)
configure_cross()
accept_config()
check_data_changes(OFF ON)
set(bad "Invalid native Dem configuration")
foreach(row IN ITEMS "4u, 3u, 1u" "3u, 2u, 1u" "3u, 3u, 2u"
        "3u, 3u, 32u" "3u, 3u, 5u" "3u, 3u, 0u")
    reject_change("${dtc}" "3u, 3u, 1u" "${row}" "${bad}")
endforeach()
reject_change("${dtc}" "0u, 0u, 16u, FALSE" "0u, 0u, 16u, TRUE" "${bad}")
reject_change("${dtc}" "1u, 3u, 7u" "1u, 3u, 8u" "${bad}")
reject_change("${dtc}" "1u, 3u, 7u" "1u, 3u, 5u" "${bad}")
reject_change("${dtc}" "READER_COUNT] = { 1u" "READER_COUNT] = { 0u" "${bad}")
reject_change("${dtc}" "ON_TEST_FAILED" "ON_CONFIRMED" "${bad}")
reject_change("${keys}" "EXTERNAL_BYTES 15u" "EXTERNAL_BYTES 16u" "${bad}")
reject_change("${keys}" "#define AOSAR_DEM_EXTERNAL_BYTES 15u" ""
    "Incomplete Dem external record configuration")
reject_change("${c}" "-1, TRUE, 2" "-1, TRUE, 0" "${bad}")
reject_change("${cycle}" "2u, 0u, 1u" "2u, 1u, 1u" "${bad}")
accept_config()
if(cross)
    reject_target("${keys}" "#define AOSAR_DEM_EXTERNAL_BYTES 15u"
        "#define AOSAR_DEM_EXTERNAL_BYTES 16u"
        "Inconsistent AOSAR_DEM_EXTERNAL_BYTES")
    reject_target("${keys}" "uint16 First;" "uint32 First;"
        "Invalid Dem external record types")
endif()

# Place the two mixed-record readers at the end of each selector range.
function(last_readers count det)
    set(callbacks "${ecu}/include/Dem_Externals.h")
    file(READ "${callbacks}" functions)
    file(READ "${keys}" header)
    file(READ "${dtc}" table)
    math(EXPR pad "${count} - 2")
    math(EXPR first "${count} + 4")
    math(EXPR last "${first} + 1")
    string(REPEAT "1u, " ${pad} widths)
    string(REPEAT "App_DemReadVoltage,\\\n" ${pad} readers)
    change("${keys}" "EXTERNAL_READER_COUNT 2u"
        "EXTERNAL_READER_COUNT ${count}u")
    change("${callbacks}" "{ App_DemReadVoltage, App_DemReadQuality }"
        "{ ${readers}App_DemReadVoltage, App_DemReadQuality }")
    change("${dtc}" "READER_COUNT] = { 1u" "READER_COUNT] = { ${widths}1u")
    change("${dtc}" "{ 1u, 3u, 6u }" "{ 1u, 3u, ${first}u }")
    change("${dtc}" "{ 1u, 3u, 7u }" "{ 1u, 3u, ${last}u }")
    run_dem(${det})
    accept_config()
    write_input("${callbacks}" "${functions}")
    write_input("${keys}" "${header}")
    write_input("${dtc}" "${table}")
endfunction()

# Stack peaks and cycle counts over external data. The two extra user
# slots add a key each and, on v22, an occurrence byte each.
function(saved_cycles version length stride det)
    file(READ "${block}" no_counts)
    change("${dtc}" "1u, 0x0fu" "3u, 0x0fu")
    change("${block}" "NVM_ENTRY_COUNT 2u" "NVM_ENTRY_COUNT 4u")
    math(EXPR extra "2 * (2 + (${version} - 21))")
    math(EXPR size "${length} + ${extra} + 14 + 4 * ${stride}")
    math(EXPR peaks "${version} + 2")
    math(EXPR stored "${peaks} + 2")
    string(CONCAT storage "STATE_VERSION ${stored}u\n"
        "#define AOSAR_DEM_NVM_FDC_BASE ${version}u\n"
        "#define AOSAR_DEM_NVM_CYCLE_BASE ${peaks}u\n"
        "#define AOSAR_DEM_NVM_CYCLE_STRIDE ${stride}u")
    change("${block}" "STATE_VERSION ${version}u" "${storage}")
    change("${block}" "NVM_RECORD ${length}u" "NVM_RECORD ${size}u")
    run_dem(${det})
    accept_config()
    if(stride EQUAL 5)
        ordered_availability(${det})
    endif()
    if(version EQUAL 22 AND stride EQUAL 3)
        reject_change("${block}" "CYCLE_STRIDE 3u" "CYCLE_STRIDE 5u"
            "Invalid Dem cycle counter stride")
        reject_change("${keys}" "${cnt}" ""
            "Nonvolatile Dem cycle counters require cycle elements")
    endif()
    write_input("${block}" "${no_counts}")
    change("${dtc}" "3u, 0x0fu" "1u, 0x0fu")
endfunction()

# Sources in DTC order: timer 11, counter 2 and monitor 65535. The
# other timer shares DTC 0 so an intervening report can change its live word.
function(check_monitor_readers det)
    foreach(input IN ITEMS policy cycle c keys dtc)
        file(READ "${${input}}" saved_${input})
    endforeach()
    set(flag "#define AOSAR_DEM_EXTERNAL_MONITOR_COUNT 2u")
    set(guard "#define AOSAR_DEMDTC_CFG_H")
    set(error "Invalid native Dem configuration")
    if(NOT det)
        reject_change("${keys}" "${guard}" "${guard}\n${flag}"
            "Dem monitor readers require external records and monitor data")
    endif()
    enable_monitor_data(3 "2u, 1u, 4u" STD_ON)
    change("${c}" "11u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING"
        "11u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_WITH_MONITOR_DATA")
    change("${cycle}" "13u, 2u, 3u" "13u, 1u, 3u")
    change("${dtc}" "13u, 3u, 2u" "13u, 3u, 0u")
    change("${keys}" "${guard}" "${guard}\n${flag}")
    change("${dtc}" "3u, 3u, 1u, FALSE" "3u, 3u, 4u, FALSE")
    change("${dtc}" "16u, 14u, 1u" "16u, 14u, 4u")
    change("${dtc}" "{ 1u, 11u, 4u }" "{ 1u, 11u, 244u }")
    file(READ "${dtc}" all_monitor)
    change("${keys}" "EXTERNAL_READER_COUNT 2u" "EXTERNAL_READER_COUNT 4u")
    change("${dtc}" "READER_COUNT] = { 1u" "READER_COUNT] = { 1u, 2u, 1u")
    foreach(key IN ITEMS "0u, 1u" "1u, 1u" "1u, 2u" "1u, 5u" "1u, 6u"
            "3u, 1u" "3u, 2u")
        change("${dtc}" "{ ${key}, 6u }" "{ ${key}, 8u }")
    endforeach()
    change("${dtc}" "{ 1u, 3u, 7u }" "{ 1u, 3u, 9u }")
    run_dem(${det})
    accept_config()
    if(NOT det)
        foreach(trigger IN ITEMS 1 8 64)
            reject_change("${dtc}" "3u, 3u, 4u, FALSE"
                "3u, 3u, ${trigger}u, FALSE" "${error}")
        endforeach()
        reject_change("${keys}" "${flag}"
            "#define AOSAR_DEM_EXTERNAL_MONITOR_COUNT 5u"
            "Invalid Dem monitor reader count")
        reject_change("${cycle}" "2u, 1u, 4u" "3u, 1u, 2u" "${error}")
        if(cross)
            reject_target("${keys}" "${flag}"
                "#define AOSAR_DEM_EXTERNAL_MONITOR_COUNT 1u"
                "Inconsistent AOSAR_DEM_EXTERNAL_MONITOR_COUNT")
        endif()
        # Two readers, both using the additional argument.
        change("${keys}" "EXTERNAL_READER_COUNT 4u" "EXTERNAL_READER_COUNT 2u")
        write_input("${dtc}" "${all_monitor}")
        foreach(pair IN ITEMS "7u, 6u, 1u" "10u, 9u, 8u" "11u, 10u, 8u"
                "12u, 11u, 64u" "13u, 12u, 64u")
            string(REGEX REPLACE "[0-9]+u$" "4u" pending "${pair}")
            change("${dtc}" "${pair}" "${pending}")
        endforeach()
        run_dem(OFF)
        accept_config()
    endif()
    foreach(input IN ITEMS policy cycle c keys dtc)
        write_input("${${input}}" "${saved_${input}}")
    endforeach()
    accept_config()
endfunction()

# Thirteen flag bytes, five cycle gates and fifteen external bytes.
function(saved_external base det immediate)
    file(READ "${keys}" header)
    file(READ "${block}" original)
    string(REGEX MATCH "NVM_RECORD ([0-9]+)u" record "${original}")
    math(EXPR length "${CMAKE_MATCH_1} + 33")
    string(REGEX MATCH "NVM_BYTES [0-9]+u" capacity "${original}")
    change("${block}" "${capacity}" "NVM_BYTES 224u")
    change("${block}" "${record}" "NVM_RECORD ${length}u")
    math(EXPR version "21 + ((${base} - 9) % 2)")
    string(CONCAT layout "NVM_STATE_VERSION ${version}u\n"
        "#define AOSAR_DEM_NVM_EXTERNAL_BASE ${base}u\n"
        "#define AOSAR_DEM_NVM_EXTERNAL_BYTES 33u")
    change("${block}" "NVM_STATE_VERSION ${base}u" "${layout}")
    if(immediate)
        change("${keys}" "#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT"
            "#ifdef AOSAR_DEM_NVM_ENTRY_COUNT")
    endif()
    run_dem(${det})
    accept_config()
    if(immediate AND (base EQUAL 9 OR base EQUAL 10 OR base GREATER_EQUAL 19))
        check_data_changes(${det} OFF)
    endif()
    if(base EQUAL 9)
        last_readers(250 ${det})
        reject_change("${block}" "EXTERNAL_BASE 9u" "EXTERNAL_BASE 10u"
            "Invalid Dem external data version")
        reject_change("${block}" "EXTERNAL_BYTES 33u" "EXTERNAL_BYTES 32u"
            "Invalid Dem external storage size")
        reject_change("${block}" "#define AOSAR_DEM_NVM_EXTERNAL_BASE 9u" ""
            "Incomplete Dem nonvolatile external data")
        accept_config()
        if(cross)
            reject_target("${block}" "#define AOSAR_DEM_NVM_EXTERNAL_BYTES 33u"
                "#define AOSAR_DEM_NVM_EXTERNAL_BYTES 32u"
                "Inconsistent AOSAR_DEM_NVM_EXTERNAL_BYTES")
        endif()
    endif()
    if(base EQUAL 9 OR base EQUAL 10)
        if(immediate)
            check_monitor_readers(${det})
            ordered_availability(${det})
        endif()
        file(READ "${dtc}" before_fdc)
        file(READ "${keys}" before_significance)
        if(immediate)
            foreach(input IN ITEMS policy cycle c)
                file(READ "${${input}}" old_${input})
            endforeach()
            enable_monitor_data(2 "1u, 4u" STD_ON)
            change("${keys}" "EXTENDED_ELEMENT_COUNT 17u"
                "EXTENDED_ELEMENT_COUNT 18u")
            change("${dtc}" "{ 1u, 3u, 4u }" "{ 1u, 3u, 244u }")
            change("${dtc}" "{ 1u, 11u, 4u }" "{ 1u, 11u, 245u }")
            change("${dtc}" "{ 3u, 2u, 6u }"
                "{ 3u, 2u, 6u }, { 3u, 3u, 244u }")
            if(base EQUAL 9)
                reject_change("${keys}" "EXTERNAL_READER_COUNT 2u"
                    "EXTERNAL_READER_COUNT 239u"
                    "Dem monitor data overlap external readers")
                last_readers(238 ${det})
            else()
                run_dem(${det})
                accept_config()
            endif()
            foreach(input IN ITEMS policy cycle c)
                write_input("${${input}}" "${old_${input}}")
            endforeach()
            write_input("${keys}" "${before_significance}")
            write_input("${dtc}" "${before_fdc}")
        endif()
        set(order STD_OFF)
        if(base EQUAL 10)
            set(order STD_ON)
        endif()
        string(CONCAT ids "#define AOSAR_DEMDTC_CFG_H\n"
            "#define AOSAR_DEM_ASSOCIATED_ID_COUNT 1u\n"
            "#define AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN ${order}")
        change("${keys}" "#define AOSAR_DEMDTC_CFG_H" "${ids}")
        string(CONCAT owner "\nconst Aosar_DemAssociatedIdType "
            "Aosar_DemAssociatedIds[1] = { { 1u, 0x5678u } };\n")
        write_input("${dtc}" "${before_fdc}${owner}")
        change("${dtc}" "{ 1u, 3u, 4u }" "{ 1u, 3u, 246u }")
        if(base EQUAL 9)
            reject_change("${keys}" "EXTERNAL_READER_COUNT 2u"
                "EXTERNAL_READER_COUNT 241u"
                "Dem associated IDs overlap external readers")
            last_readers(240 ${det})
        else()
            run_dem(${det})
            accept_config()
        endif()
        write_input("${keys}" "${before_significance}")
        write_input("${dtc}" "${before_fdc}")
        change("${keys}" "#define AOSAR_DEMDTC_CFG_H"
            "#define AOSAR_DEMDTC_CFG_H\n#define AOSAR_DEM_SIGNIFICANCE STD_ON")
        change("${dtc}" "{ 1u, 3u, 4u }" "{ 1u, 3u, 248u }")
        if(base EQUAL 9)
            reject_change("${keys}" "EXTERNAL_READER_COUNT 2u"
                "EXTERNAL_READER_COUNT 243u"
                "Dem significance overlaps external readers")
            last_readers(242 ${det})
        else()
            run_dem(${det})
            accept_config()
        endif()
        # Reader 246, first active aging 247 and significance 248 coexist.
        change("${keys}" "#define AOSAR_DEMDTC_CFG_H"
            "#define AOSAR_DEMDTC_CFG_H\n#define AOSAR_DEM_AGING_FIRST_ACTIVE STD_ON")
        change("${dtc}" "{ 1u, 3u, 248u }" "{ 1u, 3u, 247u }")
        change("${dtc}" "{ 1u, 11u, 4u }" "{ 1u, 11u, 248u }")
        if(base EQUAL 9)
            reject_change("${keys}" "EXTERNAL_READER_COUNT 2u"
                "EXTERNAL_READER_COUNT 242u"
                "Dem first active aging overlaps external readers")
            last_readers(241 ${det})
        else()
            run_dem(${det})
            accept_config()
        endif()
        write_input("${keys}" "${before_significance}")
        write_input("${dtc}" "${before_fdc}")
        change("${keys}" "#define AOSAR_DEMDTC_CFG_H"
            "#define AOSAR_DEMDTC_CFG_H\n#define AOSAR_DEM_CURRENT_FDC STD_ON")
        change("${dtc}" "{ 1u, 3u, 4u }" "{ 1u, 3u, 0u }")
        run_dem(${det})
        accept_config()
        # Replace two internal bytes, retaining all external offsets.
        change("${keys}" "AOSAR_DEM_CURRENT_FDC" "AOSAR_DEM_FDC_MAXIMA")
        change("${dtc}" "{ 1u, 3u, 0u }" "{ 1u, 3u, 254u }")
        foreach(element IN ITEMS 3 5)
            change("${dtc}" "{ 1u, 3u, ${element}u }" "{ 1u, 3u, 255u }")
        endforeach()
        if(base EQUAL 10)
            # The occurrence switch still requires one mapped element.
            change("${dtc}" "{ 1u, 11u, 4u }" "{ 1u, 11u, 5u }")
        endif()
        reject_change("${keys}" "EXTERNAL_READER_COUNT 2u"
            "EXTERNAL_READER_COUNT 249u"
            "Dem FDC maxima overlap external readers")
        if(base EQUAL 9)
            last_readers(248 ${det})
        else()
            run_dem(${det})
            accept_config()
        endif()
        # Internal counters share a record with two sampled readers.
        file(READ "${dtc}" peak_table)
        file(READ "${keys}" peak_header)
        set(cnt "#define AOSAR_DEM_CYCLE_COUNTERS STD_ON")
        change("${keys}" "EXTENDED_ELEMENT_COUNT 17u"
            "EXTENDED_ELEMENT_COUNT 20u\n${cnt}")
        change("${dtc}" "{ 1u, 3u, 254u }" "{ 1u, 3u, 251u }")
        change("${dtc}" "{ 1u, 3u, 255u }" "{ 1u, 3u, 253u }")
        string(CONCAT extra "{ 1u, 12u, 252u }, { 1u, 12u, 254u }, "
            "{ 1u, 12u, 255u }, { 3u, 1u, 6u }")
        change("${dtc}" "{ 3u, 1u, 6u }" "${extra}")
        change("${dtc}" "15u, 13u, 16u" "18u, 13u, 16u")
        change("${dtc}" "16u, 14u, 1u" "19u, 14u, 1u")
        if(base EQUAL 9)
            reject_change("${keys}" "EXTERNAL_READER_COUNT 2u"
                "EXTERNAL_READER_COUNT 246u"
                "Dem cycle counters overlap external readers")
            last_readers(245 ${det})
        else()
            run_dem(${det})
            accept_config()
        endif()
        saved_cycles(${version} ${length} 3 ${det})
        if(immediate)
            set(tested "#define AOSAR_DEM_TESTED_CYCLES STD_ON")
            change("${keys}" "${cnt}" "${cnt}\n${tested}")
            change("${dtc}" "{ 1u, 3u, 251u }" "{ 1u, 3u, 249u }")
            change("${dtc}" "{ 1u, 3u, 253u }" "{ 1u, 3u, 250u }")
            if(base EQUAL 9)
                reject_change("${keys}" "EXTERNAL_READER_COUNT 2u"
                    "EXTERNAL_READER_COUNT 244u"
                    "Dem tested cycles overlap external readers")
                last_readers(243 ${det})
            endif()
            saved_cycles(${version} ${length} 5 ${det})
        endif()
        write_input("${keys}" "${peak_header}")
        write_input("${dtc}" "${peak_table}")
        # Append two peaks per event without moving the stored samples.
        math(EXPR saved "${version} + 2")
        math(EXPR size "${length} + 14")
        set(tail "#define AOSAR_DEM_NVM_FDC_BASE ${version}u")
        change("${block}" "NVM_RECORD ${length}u" "NVM_RECORD ${size}u")
        change("${block}" "STATE_VERSION ${version}u"
            "STATE_VERSION ${saved}u\n${tail}")
        run_dem(${det})
        accept_config()
        if(immediate)
            ordered_availability(${det})
        endif()
        if(base EQUAL 9)
            reject_change("${block}" "FDC_BASE 21u" "FDC_BASE 22u"
                "Invalid Dem FDC storage version")
            reject_change("${block}" "FDC_BASE 21u" "FDC_BASE 23u"
                "Invalid Dem FDC storage version")
            reject_change("${block}" "NVM_RECORD 139u" "NVM_RECORD 138u"
                "Invalid Dem status storage")
            reject_change("${keys}" "#define AOSAR_DEM_FDC_MAXIMA STD_ON" ""
                "Nonvolatile Dem FDC peaks require peak elements")
            accept_config()
            if(cross)
                reject_target("${block}" "${tail}" ""
                    "Inconsistent AOSAR_DEM_NVM_FDC_BASE")
            endif()
        endif()
        write_input("${dtc}" "${before_fdc}")
    endif()
    write_input("${keys}" "${header}")
    write_input("${block}" "${original}")
endfunction()
saved_external(9 OFF ON)

# Reuse the stored threshold frames from dem_freeze on both buses.
function(shared_threshold base version total det)
    file(READ "${keys}" header)
    file(READ "${dtc}" table)
    file(READ "${block}" original)
    string(CONCAT frames "${options}\n"
        "#define AOSAR_DEM_FREEZE_ELEMENT_COUNT 5u\n"
        "#define AOSAR_DEM_FREEZE_BYTES 50u\n"
        "#define AOSAR_DEM_FREEZE_RECORD_COUNT 14u\n"
        "#define TEST_FRAME_POLICIES 1u\n"
        "#define TEST_FRAME_THRESHOLD 1u")
    change("${keys}" "${options}" "${frames}")
    change("${dtc}" "ON_TEST_FAILED"
        "ON_TEST_FAILED, AOSAR_DEM_FF_RECNUM_CONFIGURED")
    change("${block}" "NVM_BYTES 112u" "NVM_BYTES 176u")
    math(EXPR length "${total} - 74")
    change("${block}" "STATE_VERSION ${base}u" "STATE_VERSION ${version}u")
    change("${block}" "NVM_RECORD ${length}u"
        "NVM_RECORD ${total}u\n#define AOSAR_DEM_NVM_FREEZE_BYTES 74u")
    run_dem(${det})
    accept_config()
    saved_external(${version} ${det} OFF)
    math(EXPR prefix "${version} + 2")
    math(EXPR size "${total} + 7")
    string(CONCAT candidates "NVM_STATE_VERSION ${prefix}u\n"
        "#define AOSAR_DEM_NVM_PRESTORE_BASE ${version}u\n"
        "#define AOSAR_DEM_NVM_PRESTORE_BYTES 7u")
    change("${block}" "NVM_STATE_VERSION ${version}u" "${candidates}")
    change("${block}" "NVM_RECORD ${total}u" "NVM_RECORD ${size}u")
    string(CONCAT pool "${frames}\n"
        "#define AOSAR_DEM_PRESTORE_EVENT_COUNT 3u\n"
        "#define AOSAR_DEM_PRESTORE_SLOTS 2u\n"
        "#define AOSAR_DEM_PRESTORE_WIDTH 4u\n"
        "#define AOSAR_DEM_PRESTORE_NVM_COUNT 2u")
    change("${keys}" "${frames}" "${pool}")
    saved_external(${prefix} ${det} ON)
    write_input("${block}" "${original}")
    write_input("${keys}" "${header}")
    write_input("${dtc}" "${table}")
endfunction()
shared_threshold(9 17 166 OFF)

change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
change("${block}" "STATE_VERSION 9u" "STATE_VERSION 10u")
change("${block}" "NVM_RECORD 92u" "NVM_RECORD 94u")
change("${keys}" "${options}"
    "${options}\n#define AOSAR_DEM_OCCURRENCE STD_ON")
change("${dtc}" "ON_TEST_FAILED }"
    "ON_TEST_FAILED, AOSAR_DEM_PROCESS_OCCCTR_TF }")
run_dem(ON)
accept_config()

saved_external(10 ON ON)
shared_threshold(10 18 168 ON)

# Volatile debounce counters allow reports in the early window.
change("${block}" "NVM_COUNT 3u" "NVM_COUNT 0u")
change("${block}" "NVM_RECORD 94u" "NVM_RECORD 82u")
change("${c}" "-1, TRUE, 2" "-1, FALSE, 2")
change("${c}" "TRUE, 0 }\n    };" "FALSE, 0 }\n    };")
run_dem(ON)
accept_config()
saved_external(10 ON OFF)

change("${policy}" "${cycle_guard}" "${visible_switch}")
# Leave just one primary code before the gap. Move the record owners
# with their event links and give only the user memory record 0xFD.
change("${dtc}" "1u, 0u, 1u" "1u, 0u, 65531u")
change("${dtc}" "2u, 1u, 1u" "2u, 1u, 65531u")
change("${dtc}" "13u, 3u, 2u" "13u, 3u, 65532u")
change("${dtc}" "65535u, 6u, 3u" "65535u, 6u, 65533u")
change("${dtc}" "{ 1u, 3u };" "{ 65531u, 65533u };")
change("${dtc}" "{ 1u, 0u, 2u }, { 3u, 2u, 1u }"
    "{ 65531u, 0u, 2u }, { 65533u, 2u, 1u }")
file(READ "${dtc}" table)
string(FIND "${table}" "const Aosar_DemExtendedElementType" start)
string(SUBSTRING "${table}" 0 ${start} prefix_rows)
string(SUBSTRING "${table}" ${start} -1 elements)
string(REPLACE "{ 1u," "{ 65531u," elements "${elements}")
string(REPLACE "{ 3u, 2u, 6u }" "{ 3u, 0xfdu, 6u }" elements "${elements}")
string(REPLACE "{ 3u," "{ 65533u," elements "${elements}")
write_input("${dtc}" "${prefix_rows}${elements}")
expand_dtcs(257 "{ 0x123456u, 0u }" "")
run_dem(ON)
change("${ecu}/src/CanIf_Cfg.c" ".CanId = AOSAR_CAN_FD_FLAG | 0x321u"
    ".CanId = 0x321u")
run_dem(OFF)
accept_config()
