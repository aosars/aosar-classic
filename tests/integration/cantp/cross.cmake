# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# ADR-69. CTest isolates two independent incremental builds. Running
# this script without a group exercises both default sets in order.
# ADR-71. The permutations group is opt-in, outside CTest.
if(DEFINED group AND NOT group MATCHES "^(config|sparse|permutations)$")
    message(FATAL_ERROR "Unknown CanTp cross test group: ${group}")
endif()

# Assemble the five-route loopback ECU from the same tables as cantp_layout.
# Its single source already supplies the IF, Com and router definitions.
set(ecu "${CMAKE_CURRENT_BINARY_DIR}/ecu")
set(host "${root}/config/host")
set(stack "${CMAKE_CURRENT_LIST_DIR}/stack")
file(MAKE_DIRECTORY "${ecu}/src")
file(COPY "${host}/include" DESTINATION "${ecu}")
# Two controllers share a network. The default routes use controller 0.
# The FC checks also place a complete connection on controller 1.
file(READ "${host}/include/CanSM_Cfg.h" sm)
string(REPLACE "CANSM_CONTROLLER_COUNT 1u" "CANSM_CONTROLLER_COUNT 2u"
    sm "${sm}")
string(REPLACE "CANSM_SINGLE_CONTROLLER STD_ON"
    "CANSM_SINGLE_CONTROLLER STD_OFF" sm "${sm}")
file(WRITE "${ecu}/include/CanSM_Cfg.h" "${sm}")
file(READ "${host}/src/CanSM_Cfg.c" networks)
string(REPLACE "{ CANIF_CONTROLLER_ID }" "{ CANIF_CONTROLLER_ID, 1u }"
    networks "${networks}")
string(REPLACE ".ControllerCount = 1u" ".ControllerCount = 2u"
    networks "${networks}")
file(WRITE "${ecu}/src/CanSM_Cfg.c" "${networks}")
file(COPY "${stack}/stack.h" DESTINATION "${ecu}/include")
foreach(module IN ITEMS Com PduR LSduR)
    file(WRITE "${ecu}/src/${module}_Cfg.c" "#include \"Std_Types.h\"\n")
endforeach()
file(WRITE "${ecu}/include/Com_Cfg.h"
    "#define COM_TX_PARTITION 0u\n#include \"${stack}/Com_Cfg.h\"\n")
# A fresh checkout can give the host and fixture headers the same timestamp.
file(READ "${CMAKE_CURRENT_LIST_DIR}/CanIf_Cfg.h" canif)
set(multi "#define CANIF_CONTROLLER_COUNT 2u\n#define CANIF_HTH_COUNT 2u")
string(REPLACE "#define CANIF_CONTROLLER_ID"
    "${multi}\n#define CANIF_CONTROLLER_ID"
    canif "${canif}")
file(WRITE "${ecu}/include/CanIf_Cfg.h" "${canif}")
file(WRITE "${ecu}/src/CanIf_Cfg.c" [=[
#include "CanIf_Config.h"
#include "config_table.h"
AOSAR_TABLE_CONST uint8 AOSAR_TABLE(CanIf_ControllerIds,
    CANIF_CONTROLLER_COUNT) = { 0u, 1u };
AOSAR_TABLE_CONST uint8 AOSAR_TABLE(CanIf_HohControllers,
    CANIF_HRH_COUNT + CANIF_HTH_COUNT) = { 0u, 1u, 0u, 1u };
#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(CanIf_ControllerIds, CANIF_CONTROLLER_COUNT);
AOSAR_CHECK_TABLE(CanIf_HohControllers, CANIF_HRH_COUNT + CANIF_HTH_COUNT);
#endif /* defined(AOSAR_COUNT_ROWS) */
]=])
file(WRITE "${ecu}/include/CanTp_Cfg.h"
    "#define CANTP_RX_NSDU_COUNT 65536u\n#define CANTP_TX_NSDU_COUNT 65536u\n"
    "#define CANTP_MAIN_FUNCTION_PERIOD_US 1000u\n"
    "#include \"${host}/include/CanTp_Cfg.h\"\n")
foreach(module IN ITEMS PduR LSduR)
    string(TOUPPER "${module}" prefix)
    file(WRITE "${ecu}/include/${module}_Cfg.h"
        "#define ${prefix}_META_DATA_SUPPORT STD_ON\n"
        "#define ${prefix}_TP_RX_ROUTE_COUNT 5u\n"
        "#define ${prefix}_TP_TX_ROUTE_COUNT 5u\n"
        "#include \"${host}/include/${module}_Cfg.h\"\n")
endforeach()

set(table "${ecu}/src/CanTp_Cfg.c")
file(READ "${stack}/ecu.c" valid)
file(WRITE "${table}" "${valid}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -G Ninja -S "${root}" -B cross
        -DCMAKE_SYSTEM_NAME=Generic "-DCMAKE_C_COMPILER=${compiler}"
        -DCMAKE_C_FLAGS=-DTEST_CROSS_TARGET
        "-DAOSAR_CONFIG_DIR=${ecu}" "-DAOSAR_TRUSTED_CONFIG_DIR=${ecu}"
    COMMAND_ERROR_IS_FATAL ANY
)
set(build "${CMAKE_COMMAND}" --build cross --target aosar_host_config)
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)

# ADR-45. Model a backward clock step without changing the host clock.
# Only Linux runs this fixture. Leave the original ECU files untouched.
function(backdate)
    execute_process(COMMAND touch -t 200001010000 ${ARGN}
        COMMAND_ERROR_IS_FATAL ANY)
endfunction()

# Generic uses .obj, while the nested Linux checker uses .o.
function(target_digest output)
    file(GLOB_RECURSE object "cross/CanTp_Cfg.c.obj")
    file(SHA256 "${object}" digest)
    set(${output} "${digest}" PARENT_SCOPE)
endfunction()

# An unrelated toolchain or compilation failure cannot satisfy a rejection.
function(expect_failure label diagnostic)
    execute_process(COMMAND ${build} RESULT_VARIABLE status
        OUTPUT_VARIABLE log ERROR_VARIABLE log)
    if(status EQUAL 0 OR NOT log MATCHES "${diagnostic}" OR
       (ARGC GREATER 2 AND NOT log MATCHES "${ARGV2}"))
        message(FATAL_ERROR "Expected rejection of ${label}.\n${log}")
    endif()
endfunction()
function(expect_rejection label)
    expect_failure("${label}" "Invalid CanTp configuration or TP route"
        ${ARGN})
endfunction()
function(reject_table old new)
    string(REPLACE "${old}" "${new}" invalid "${valid}")
    file(WRITE "${table}" "${invalid}")
    expect_rejection("${new}" ${ARGN})
endfunction()

set(native "${CMAKE_CURRENT_BINARY_DIR}/cross/config/native")
set(libs "${native}/bsw/communication")
set(runtime "${CMAKE_COMMAND}" --build "${native}" --target aosar_cantp)
set(header "${ecu}/include/CanTp_Cfg.h")

function(build_header contents)
    file(WRITE "${header}" "${contents}")
    backdate("${header}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
endfunction()

# ADR-45. Model a clock step between independent target builds.
function(backdate_stamps)
    file(GLOB_RECURSE stamps "${native}/config/inputs/*")
    if(NOT stamps)
        message(FATAL_ERROR "Missing native ECU input stamps")
    endif()
    backdate(${stamps})
endfunction()

function(reject_twice label)
    foreach(attempt RANGE 1 2)
        expect_rejection("${label}, attempt ${attempt}"
            "Check AOSAR_CANTP_CHANNEL_COUNT")
    endforeach()
endfunction()

# Building the library must not consume the checker's pending edits.
function(reject_after_library path label)
    backdate("${path}")
    execute_process(COMMAND ${runtime} COMMAND_ERROR_IS_FATAL ANY)
    backdate_stamps()
    reject_twice("${label}")
endfunction()

file(READ "${header}" settings)
if(NOT DEFINED group OR group STREQUAL "config")
    # A header change must regenerate the count and both ECU objects.
    string(REPLACE ".Channel = 1u" ".Channel = SECOND_CHANNEL"
        routes "${valid}")
    file(WRITE "${table}" "${routes}" [=[
#if defined(TEST_CROSS_TARGET)
_Static_assert(AOSAR_CANTP_CHANNEL_COUNT == (SECOND_CHANNEL + 1u),
               "Stale channel count in target tables");
#endif /* TEST_CROSS_TARGET */
]=])
    foreach(channel IN ITEMS 0 1)
        file(WRITE "${header}"
            "${settings}#define SECOND_CHANNEL ${channel}u\n")
        backdate("${header}")
        execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    endforeach()

    file(WRITE "${header}" "${settings}")
    file(WRITE "${table}" "${valid}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    file(WRITE "${header}"
        "${settings}#define CANTP_FLEXIBLE_DATA_RATE_SUPPORT STD_OFF\n")
    reject_after_library("${header}" "FD disabled")
    build_header("${settings}")

    target_digest(original)
    string(REPLACE ".NcsUs = 3000u" ".NcsUs = 5000u" invalid "${valid}")
    file(WRITE "${table}" "${invalid}")
    reject_after_library("${table}" "backdated N_Cs")
    # Recover with a different legal value and the same old timestamp.
    string(REPLACE ".NcsUs = 3000u" ".NcsUs = 2000u" shorter "${valid}")
    file(WRITE "${table}" "${shorter}")
    backdate("${table}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    target_digest(updated)
    if(original STREQUAL updated)
        message(FATAL_ERROR "Target still contains the old N_Cs")
    endif()
    file(WRITE "${table}" "${valid}")
    backdate("${table}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)

    # Inspect definitions in the native archive, including a positive control.
    foreach(setting IN ITEMS STD_ON STD_OFF STD_ON)
        file(WRITE "${header}"
            "${settings}#define CANTP_READ_PARAMETER_API ${setting}\n")
        backdate("${header}")
        execute_process(COMMAND ${runtime} COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND nm -g --defined-only -P
            "${libs}/CanTp/libaosar_cantp.a" OUTPUT_VARIABLE symbols
            COMMAND_ERROR_IS_FATAL ANY)
        set(service "(^|\n)CanTp_ReadParameter ")
        if(NOT symbols MATCHES "(^|\n)CanTp_Init T " OR
           (setting STREQUAL "STD_ON" AND NOT symbols MATCHES "${service}T ") OR
           (setting STREQUAL "STD_OFF" AND symbols MATCHES "${service}"))
            message(FATAL_ERROR "Unexpected CanTp read service for ${setting}")
        endif()
    endforeach()
    build_header("${settings}")
endif()

# ADR-47. Generic and Linux share the host ABI in this fixture.
# Link each real table object to the same native PduR and ID checks.
file(GLOB_RECURSE config
    "${native}/config/CMakeFiles/aosar_host_config.dir/CanTp_Cfg.c.o")
file(GLOB_RECURSE target_config "cross/CanTp_Cfg.c.obj")

function(check_linked_ids object expected_status rx_id tx_id)
    execute_process(COMMAND "${compiler}" "${checker}" "${object}"
        "${libs}/PduR/libaosar_pdur.a" -o check_pdur COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND ./check_pdur RESULT_VARIABLE status)
    if(NOT "${status}" STREQUAL "${expected_status}")
        message(FATAL_ERROR
            "Readback ${object} (fixed IDs ${fixed_ids}, "
            "fifth Rx/Tx ${rx_id}/${tx_id}) returned ${status}, "
            "expected ${expected_status}")
    endif()
endfunction()

set(fixed_ids 0 1 2 3)
# ADR-73. Compile the original expectations once per capacity pair.
# Each repair has its own checker so restoring both headers can reuse
# the original one. Always build PduR and relink both current ECU objects.
set(checker check_pdur.o)
function(compile_id_check rx_id tx_id)
    string(JOIN "u," expected ${fixed_ids})
    execute_process(COMMAND "${compiler}" -std=c11 -Wall -Wextra -Werror
        "-I${root}/bsw/include" "-I${ecu}/include"
        "-I${root}/bsw/communication/CanTp/config"
        "-I${root}/bsw/communication/CanTp/include"
        "-I${root}/bsw/communication/PduR/config"
        "-I${root}/bsw/communication/PduR/include"
        "-I${root}/bsw/communication/Com/include"
        -DAOSAR_CANTP_TABLES
        "-DEXPECTED_FIXED=${expected}u"
        "-DEXPECTED_RX=${rx_id}u" "-DEXPECTED_TX=${tx_id}u"
        -c "${stack}/check_pdur.c" -o "${checker}" COMMAND_ERROR_IS_FATAL ANY)
endfunction()

function(check_id_objects rx_id tx_id)
    backdate_stamps()
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${native}"
        --target aosar_pdur COMMAND_ERROR_IS_FATAL ANY)
    check_linked_ids("${config}" 0 ${rx_id} ${tx_id})
    check_linked_ids("${target_config}" 0 ${rx_id} ${tx_id})
endfunction()

# ADR-48. Keep the shortened count. Move only the affected fifth
# ID to the new last slot. The Tx macro also binds the PduR target.
function(recover_by_id side)
    set(key "STACK_MIXED_${side}_NSDU")
    set(previous "${last_${side}}")
    math(EXPR last_${side} "${previous} - 1")
    # ADR-49/50. Every reduced range still contains the first four IDs.
    foreach(occupied IN LISTS ARGN)
        string(REPLACE "${key} ${previous}u" "${key} ${occupied}u"
            duplicate "${ids}")
        file(WRITE "${ecu}/include/stack.h" "${duplicate}")
        backdate("${ecu}/include/stack.h")
        expect_rejection("occupied ${side} ID ${occupied}"
            "Check AOSAR_CANTP_CHANNEL_COUNT")
    endforeach()
    string(REPLACE "${key} ${previous}u" "${key} ${last_${side}}u"
        corrected "${ids}")
    file(WRITE "${ecu}/include/stack.h" "${corrected}")
    backdate("${ecu}/include/stack.h")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    set(checker repair.o)
    compile_id_check("${last_RX}" "${last_TX}")
    check_id_objects("${last_RX}" "${last_TX}")

    # The previous ID is still out of range until the count is restored.
    file(WRITE "${ecu}/include/stack.h" "${ids}")
    backdate("${ecu}/include/stack.h")
    expect_rejection("old ${side} ID ${previous}"
        "Check AOSAR_CANTP_CHANNEL_COUNT")
endfunction()

# ADR-28/46/47/48. Vary both last IDs while keeping five callbacks.
# Optional IDs after REMAP must be rejected before repairing the table.
file(READ "${stack}/stack.h" handles)
function(check_id_spaces RX TX recovery)
    set(limits "${settings}")
    set(ids "${handles}")
    foreach(side IN ITEMS RX TX)
        math(EXPR last_${side} "${${side}} - 1")
        set(key "CANTP_${side}_NSDU_COUNT")
        string(REPLACE "${key} 65536u" "${key} ${${side}}u" limits "${limits}")
        set(key "STACK_MIXED_${side}_NSDU")
        string(REPLACE "${key} 65535u" "${key} ${last_${side}}u" ids "${ids}")
    endforeach()
    file(WRITE "${ecu}/include/stack.h" "${ids}")
    backdate("${ecu}/include/stack.h")
    build_header("${limits}")
    compile_id_check("${last_RX}" "${last_TX}")
    check_id_objects("${last_RX}" "${last_TX}")

    # Shrink only one space. The previous valid table must be rejected
    # during derivation and accepted again after restoring the header.
    foreach(side IN ITEMS RX TX)
        set(key "CANTP_${side}_NSDU_COUNT")
        string(REPLACE "${key} ${${side}}u" "${key} ${last_${side}}u"
            short "${limits}")
        file(WRITE "${header}" "${short}")
        backdate("${header}")
        reject_twice("${key} (${RX}/${TX})")
        if(recovery STREQUAL "REMAP")
            recover_by_id("${side}" ${ARGN})
        endif()
        build_header("${limits}")
        check_id_objects("${last_RX}" "${last_TX}")
    endforeach()
endfunction()
# ADR-51/52. Spread the first four bindings across bitmap groups.
# Keep callback IDs dense. Only the N-SDU and PduR destination move.
function(check_sparse_bindings third fourth count)
    set(fixed_ids 0 1023 ${third} ${fourth})
    set(sparse "${valid}")
    foreach(row RANGE 1 3)
        list(GET fixed_ids ${row} id)
        string(REPLACE ".Id = ${row}u," ".Id = ${id}u,"
            sparse "${sparse}")
        string(REPLACE "{ ${row}u, TRUE," "{ ${id}u, TRUE,"
            sparse "${sparse}")
    endforeach()
    file(WRITE "${table}" "${sparse}")
    backdate("${table}")
    # ADR-67. Check all duplicates on copies of both linked tables.
    # Keep full-range collisions through the actual incremental build too.
    if(count EQUAL 65536)
        check_id_spaces(65536 65536 REMAP ${fixed_ids})
    else()
        check_id_spaces(${count} 65536 REMAP)
        check_id_spaces(65536 ${count} REMAP)
    endif()
    file(WRITE "${table}" "${valid}")
    backdate("${table}")
endfunction()

if(NOT DEFINED group OR group STREQUAL "config")
    check_id_spaces(5 5 RESTORE)
    check_id_spaces(65536 5 RESTORE)
    check_id_spaces(5 65536 RESTORE)
    check_id_spaces(65535 65536 RESTORE)
    check_id_spaces(65536 65535 RESTORE)
    check_id_spaces(32 33 RESTORE)
    check_id_spaces(33 32 RESTORE)
    check_id_spaces(33 65 REMAP)
    check_id_spaces(65 33 REMAP)
    check_id_spaces(65535 65536 REMAP)
    check_id_spaces(65536 65535 REMAP)
    # ADR-49. Dense IDs, independent bitmap windows and both full ranges.
    check_id_spaces(6 7 REMAP 3)
    check_id_spaces(7 6 REMAP 3)
    check_id_spaces(1025 2049 REMAP)
    check_id_spaces(2049 1025 REMAP)
    check_id_spaces(65536 65536 REMAP)
    # ADR-50. Both dense, then the first and last 1024-ID group changes.
    check_id_spaces(6 6 REMAP 0 1 2 3)
    check_id_spaces(1024 1025 REMAP 0 1 2 3)
    check_id_spaces(1025 1024 REMAP 0 1 2 3)
    check_id_spaces(64513 65536 REMAP 0 1 2 3)
    check_id_spaces(65536 64513 REMAP 0 1 2 3)

    check_sparse_bindings(1024 64511 64514)
    # ADR-52. Occupy the first ID in group 63 and the slot below the repair.
    check_sparse_bindings(64512 65533 65536)
    # ADR-53. Descending IDs in group 63. Repair the fifth row to 65533
    # or 65534 while the other direction keeps its original capacity.
    check_sparse_bindings(65532 64512 65535)
    check_sparse_bindings(65533 64512 65536)
    # ADR-54. Descend across the last word boundary and the last group
    # boundary. Keep both occupied IDs in range through each repair.
    check_sparse_bindings(65504 65503 65507)
    check_sparse_bindings(64512 64511 65536)
    # ADR-55. Repeat at interior boundaries with both capacity orders.
    # The smaller space leaves one free ID below its original last ID.
    check_sparse_bindings(65472 65471 65475)
    check_sparse_bindings(63488 63487 63491)
    # ADR-56. Reverse the ADR-54 word pair and cross groups 60 and 59.
    check_sparse_bindings(65503 65504 65507)
    check_sparse_bindings(61440 61439 61443)
endif()

if(NOT DEFINED group OR group STREQUAL "sparse")
    # ADR-57. Reverse the group pair above and the ADR-55 word pair.
    check_sparse_bindings(61439 61440 61443)
    check_sparse_bindings(65471 65472 65475)
    # ADR-58. Ascend across the preceding group and word boundaries.
    check_sparse_bindings(60415 60416 60419)
    check_sparse_bindings(65439 65440 65443)
    # ADR-59. Reverse the two ADR-58 pairs without moving the repair slot.
    check_sparse_bindings(60416 60415 60419)
    check_sparse_bindings(65440 65439 65443)
    # ADR-60. Descend across the adjacent lower group and word boundaries.
    check_sparse_bindings(59392 59391 59395)
    check_sparse_bindings(65408 65407 65411)
    # ADR-61. Cross the same group and word boundaries in ascending order.
    check_sparse_bindings(59391 59392 59395)
    check_sparse_bindings(65407 65408 65411)
    # ADR-62. Descend across the preceding 1024-ID group and 32-bit word.
    check_sparse_bindings(58368 58367 58371)
    check_sparse_bindings(65376 65375 65379)
    # ADR-63. Reverse both pairs without changing the repair slots.
    check_sparse_bindings(58367 58368 58371)
    check_sparse_bindings(65375 65376 65379)
    # ADR-64. Ascend across the next lower group and word boundaries.
    check_sparse_bindings(57343 57344 57347)
    check_sparse_bindings(65343 65344 65347)
    # ADR-65. Reverse both boundary pairs while keeping the same free slots.
    check_sparse_bindings(57344 57343 57347)
    check_sparse_bindings(65344 65343 65347)
    # ADR-66. Descend across another 1024-ID group and a 32-bit word.
    check_sparse_bindings(56320 56319 56323)
    check_sparse_bindings(65312 65311 65315)
    # ADR-67. Repeat both boundaries in ascending order.
    check_sparse_bindings(56319 56320 56323)
    check_sparse_bindings(65311 65312 65315)
    # ADR-68. Next ascending group and word. Keep both capacity orders.
    check_sparse_bindings(55295 55296 55299)
    check_sparse_bindings(65279 65280 65283)
    # ADR-69. Descend across both boundaries with unchanged repair IDs.
    check_sparse_bindings(55296 55295 55299)
    check_sparse_bindings(65280 65279 65283)
endif()

# Read the dense bindings back in the same build directory.
check_id_spaces(65536 65536 RESTORE)
if(group STREQUAL "sparse")
    return()
endif()

# ADR-67/68. First require native validation to reject the bad map.
# Then keep the error only in the Generic object. The same dense checker
# must accept the native table and identify the target mismatch.
# Several swaps return the same code. Require a distinct target object
# for each edit without adding intermediate builds.
set(route_digests "")
function(check_route_map changed expected_status label)
    file(WRITE "${table}" "${changed}")
    backdate("${table}")
    expect_rejection("PduR ${label}")
    file(WRITE "${table}" "#if defined(TEST_CROSS_TARGET)\n" "${changed}"
        "#else\n" "${valid}" "#endif /* TEST_CROSS_TARGET */\n")
    backdate("${table}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    target_digest(current)
    if(current IN_LIST route_digests)
        message(FATAL_ERROR "Reused Generic PduR object for ${label}")
    endif()
    set(route_digests ${route_digests} "${current}" PARENT_SCOPE)
    check_linked_ids("${config}" 0 65535 65535)
    check_linked_ids("${target_config}" ${expected_status} 65535 65535)
endfunction()

# ADR-69/70. Move only Com IDs in one table at a time. Match full
# tokens (FIXED and NORMAL_FIXED are different) and mark replacements
# until the last move so later substitutions cannot move them again.
string(REGEX MATCH "PduR_TpRxRoutes[^;]+" routes "${valid}")
string(REGEX MATCH "PduR_TpTxConfirmations[^;]+" confirmations "${valid}")
function(check_com_order original reordered label)
    set(rx "${routes}")
    set(tx "${confirmations}")
    foreach(old new IN ZIP_LISTS original reordered)
        if(NOT rx MATCHES "[{] ${old}," OR NOT tx MATCHES " ${old}[, ]")
            message(FATAL_ERROR "Missing Com ID ${old} in PduR fixture")
        endif()
        string(REPLACE "{ ${old}," "{ @${new}," rx "${rx}")
        string(REGEX REPLACE " ${old}([, ])" " @${new}\\1" tx "${tx}")
    endforeach()
    string(REPLACE " @" " " rx "${rx}")
    string(REPLACE " @" " " tx "${tx}")
    string(REPLACE "${routes}" "${rx}" changed "${valid}")
    check_route_map("${changed}" 2 "Rx ${label}")
    string(REPLACE "${confirmations}" "${tx}" changed "${valid}")
    check_route_map("${changed}" 3 "Tx ${label}")
    set(route_digests "${route_digests}" PARENT_SCOPE)
endfunction()

set(destinations CLASSIC FD FIXED NORMAL_FIXED MIXED)
# Keep the other table and all Rx metadata flags fixed. Pass the
# accumulated digests back through each level of the five-row walk.
function(check_permutations prefix remaining)
    if(remaining)
        foreach(id IN LISTS remaining)
            set(next ${prefix} "${id}")
            set(rest ${remaining})
            list(REMOVE_ITEM rest "${id}")
            check_permutations("${next}" "${rest}")
        endforeach()
    elseif(NOT prefix STREQUAL destinations)
        string(JOIN "/" label ${prefix})
        check_com_order("${destinations}" "${prefix}" "${label}")
    endif()
    set(route_digests "${route_digests}" PARENT_SCOPE)
endfunction()

if(group STREQUAL "permutations")
    # Skip the valid order already checked in both objects.
    check_permutations("" "${destinations}")
    set(expected_maps 238) # 2 * (5! - 1)
else()
    set(rotated ${destinations})
    foreach(offset RANGE 1 4)
        list(POP_FRONT rotated front)
        list(APPEND rotated "${front}")
        check_com_order("${destinations}" "${rotated}" "rotation ${offset}")
    endforeach()

    while(destinations)
        list(POP_FRONT destinations left)
        foreach(right IN LISTS destinations)
            check_com_order("${left};${right}" "${right};${left}"
                "swap ${left}/${right}")
        endforeach()
        if(left STREQUAL "NORMAL_FIXED" OR left STREQUAL "MIXED")
            string(REPLACE "{ ${left}, TRUE }" "{ ${left}, FALSE }"
                changed "${valid}")
        else()
            string(REPLACE "{ ${left}, FALSE }" "{ ${left}, TRUE }"
                changed "${valid}")
        endif()
        check_route_map("${changed}" 4 "Rx metadata ${left}")
    endwhile()
    # Two tables, each with ten swaps and four rotations, plus five Rx flags.
    set(expected_maps 33)
endif()
list(LENGTH route_digests checked_maps)
if(NOT checked_maps EQUAL expected_maps)
    message(FATAL_ERROR
        "Expected ${expected_maps} PduR objects, got ${checked_maps}")
endif()
file(WRITE "${table}" "${valid}")
backdate("${table}")
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
check_linked_ids("${config}" 0 65535 65535)
check_linked_ids("${target_config}" 0 65535 65535)

if(group STREQUAL "permutations")
    message(STATUS "Verified ${checked_maps} PduR maps and both restorations")
    return()
endif()

# META-27/29. Corrupt one binding at a time, retaining the address width.
# Require the native checker, channel tool and Generic target to return
# to their own baseline before trying another backdated edit.
file(GLOB_RECURSE objects "cross/CanTp_Cfg.c.obj" "cross/CanTp_Cfg.c.o")
list(LENGTH objects object_count)
if(NOT object_count EQUAL 3)
    message(FATAL_ERROR "Expected three CanTp objects, found ${objects}")
endif()
foreach(object IN LISTS objects)
    file(SHA256 "${object}" "baseline_${object}")
endforeach()
function(reject_binding changed label)
    if(changed STREQUAL valid)
        message(FATAL_ERROR "Unchanged metadata fixture: ${label}")
    endif()
    file(WRITE "${table}" "${changed}")
    backdate("${table}")
    expect_rejection("${label}")
    expect_rejection("repeat ${label}")
    file(WRITE "${table}" "${valid}")
    backdate("${table}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    foreach(object IN LISTS objects)
        file(SHA256 "${object}" digest)
        if(NOT digest STREQUAL "${baseline_${object}}")
            message(FATAL_ERROR "Failed to restore ${label} in ${object}")
        endif()
    endforeach()
endfunction()

set(pair "COM_SOURCE_ADDRESS_16, COM_TARGET_ADDRESS_16")
foreach(value IN ITEMS rx_normal initial tx_pair tx_initial)
    # Drop the unused constant as well to keep compiler diagnostics clean.
    string(REGEX REPLACE "static const Com_MetaDataValueType ${value} = [^;]+;"
        "" missing "${valid}")
    string(REPLACE "&${value}," "NULL_PTR," missing "${missing}")
    reject_binding("${missing}" "missing default ${value}")
    string(REGEX MATCH "&${value},[ \t\n]+[{] ${pair}" prefix "${valid}")
    if(NOT prefix)
        message(FATAL_ERROR "Missing item pair for ${value}")
    endif()
    set(reverse "COM_TARGET_ADDRESS_16, COM_SOURCE_ADDRESS_16")
    string(REPLACE "${prefix}" "&${value}, { ${reverse}" swapped "${valid}")
    reject_binding("${swapped}" "reversed pair ${value}")
    if(value STREQUAL "rx_normal" OR value STREQUAL "tx_pair")
        string(REPLACE "${prefix}, COM_NO_ITEM"
            "&${value}, { COM_CAN_ID_32, COM_NO_ITEM, COM_NO_ITEM"
            wrong "${valid}")
    else()
        string(REPLACE "${prefix}, COM_ADDRESS_EXTENSION_8"
            "${prefix}, COM_NO_ITEM" wrong "${valid}")
    endif()
    reject_binding("${wrong}" "wrong item type ${value}")
endforeach()
# Neither source nor target may lose a high byte on transmission.
foreach(address IN ITEMS SA TA)
    set(high "STACK_TX_${address}_HIGH")
    string(REPLACE "#define ${high} 0u" "#define ${high} 1u" bad "${valid}")
    reject_binding("${bad}" "Normal Fixed ${address}")
endforeach()
foreach(pair IN ITEMS "1u, 1u, 2u, 0u" "1u, 0u, 2u, 1u")
    string(REPLACE "1u, 0u, 2u, 0u, 3u" "${pair}, 3u" bad "${valid}")
    reject_binding("${bad}" "Mixed 29 ${pair}")
endforeach()

# TP-42. Both periods fit the budgets. Only the task binding disagrees.
reject_table(".PeriodUs = 1000u" ".PeriodUs = 500u"
    "Check AOSAR_CANTP_CHANNEL_COUNT")
# TP-44. Reject equality on Rx and an N_Cs that rounds past UINT32_MAX.
reject_table(".NbrUs = 4000u" ".NbrUs = 9000u"
    "Check AOSAR_CANTP_CHANNEL_COUNT")
reject_table(".NcsUs = 3000u" ".NcsUs = 4294967295u"
    "Check AOSAR_CANTP_CHANNEL_COUNT")
reject_table(".Channel = 0u" ".Channel = 1u")
reject_table(".Channel = 1u" ".Channel = 2u")
reject_table("AOSAR_CANTP_CHANNEL_COUNT" "2u")
reject_table("AOSAR_CANTP_CHANNEL_COUNT" "0u")
reject_table("CANTP_TABLE(tx)" "{ .Items = tx, .Count = 6u }")
reject_table(".NcsUs = 3000u" ".NcsUs = 0u")
reject_table(".FlexibleDataRate = TRUE" ".FlexibleDataRate = FALSE")
reject_table("{ STACK_MIXED_TX_NSDU," "{ 65534u,")
# ADR-29/32. Change one direction at a time, even when the two frame
# tables contain the same endpoints in a different order.
function(change_rows result type name old new)
    string(REGEX MATCH "static const CanTp_${type} ${name}[^;]+;" rows
        "${valid}")
    if(NOT rows)
        message(FATAL_ERROR "Missing ${name} fixture")
    endif()
    string(REPLACE "${old}" "${new}" bad "${rows}")
    if(rows STREQUAL bad)
        message(FATAL_ERROR "Missing ${old} in ${name}")
    endif()
    string(REPLACE "${rows}" "${bad}" changed "${valid}")
    set(${result} "${changed}" PARENT_SCOPE)
endfunction()
function(reject_rows type name old new)
    change_rows(invalid "${type}" "${name}" "${old}" "${new}")
    file(WRITE "${table}" "${invalid}")
    expect_rejection("${name} ${new}" ${ARGN})
endfunction()
# Two Standard connections claim the same incoming data or FC handle.
reject_rows(RxNSduType rx ".DataFrame = 1u" ".DataFrame = 2u")
reject_rows(TxNSduType tx ".FcSlot = 2u" ".FcSlot = 3u")
# Using the data index for reverse FC selects the other bus in each case.
set(derive "Check AOSAR_CANTP_CHANNEL_COUNT")
# ADR-43/44. Shift microseconds from N_As to N_Cs without changing the
# raw sum. Round each timer to 100 us and count jitter twice.
function(check_fine_budget shift jitter fits short)
    string(REPLACE ".PeriodUs = 1000u,"
        ".PeriodUs = 100u, .JitterUs = ${jitter}u," valid "${valid}")
    math(EXPR nas "2000 - ${shift}")
    if(NOT shift EQUAL 0)
        math(EXPR ncs "130000 + ${shift}")
        change_rows(valid TxNSduType tx ".NcsUs = 130000u" ".NcsUs = ${ncs}u")
        change_rows(valid TxNSduType tx ".NasUs = 2000u" ".NasUs = ${nas}u")
    endif()
    change_rows(valid TxNSduType tx
        ".PeerNcrUs = 146667u" ".PeerNcrUs = ${fits}u")
    file(WRITE "${table}" "${valid}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    check_budget_rows("Tx NasUs ${nas} us, jitter ${jitter} us"
        ".PeerNcrUs = ${fits}u" ".PeerNcrUs = ${short}u" "")
endfunction()
# ADR-41. A 900 us gap fits 1001 us but reaches 90% at 1000 us.
# Keep the original table outside this incremental build sequence.
function(check_stmin)
    change_rows(valid RxNSduType rx ".STmin = 1u" ".STmin = 0xF9u")
    change_rows(valid RxNSduType rx ".NcrUs = 7000u" ".NcrUs = 1001u")
    file(WRITE "${table}" "${valid}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    reject_rows(RxNSduType rx ".NcrUs = 1001u" ".NcrUs = 1000u" "${derive}")
    change_rows(valid RxNSduType rx ".NcrUs = 1001u" ".NcrUs = 150000u")
    file(WRITE "${table}" "${valid}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    reject_rows(RxNSduType rx ".STmin = 0xF9u" ".STmin = 0xFAu" "${derive}")

    # ADR-42. Keep local N_Cr at 150 ms. The independent Tx budget
    # of 130 ms plus 2 ms just fits a peer N_Cr of 146667 us.
    change_rows(valid RxNSduType rx ".STmin = 0xF9u" ".STmin = 0x7Fu")
    change_rows(valid TxNSduType tx ".NcsUs = 3000u" ".NcsUs = 130000u")
    change_rows(valid TxNSduType tx
        ".PeerNcrUs = 7000u" ".PeerNcrUs = 146667u")
    file(WRITE "${table}" "${valid}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    check_budget_rows("Tx NasUs 2000 us"
        ".PeerNcrUs = 146667u" ".PeerNcrUs = 146666u" "")
    check_budget_rows("Tx NasUs 2000 us"
        ".NcsUs = 130000u" ".NcsUs = 130001u" "")

    string(REPLACE "CANTP_MAIN_FUNCTION_PERIOD_US 1000u"
        "CANTP_MAIN_FUNCTION_PERIOD_US 100u" fine "${settings}")
    file(WRITE "${ecu}/include/CanTp_Cfg.h" "${fine}")
    check_fine_budget(1 0 146778 146777)
    check_fine_budget(-1 0 146778 146777)
    check_fine_budget(0 6 146681 146680)
    file(WRITE "${ecu}/include/CanTp_Cfg.h" "${settings}")
    file(WRITE "${table}" "${valid}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
endfunction()

reject_rows(RxNSduType rx ".FcSlot = 2u" ".FcSlot = 1u" "${derive}")
reject_rows(TxNSduType tx ".FcSlot = 3u" ".FcSlot = 1u" "${derive}")
foreach(side IN ITEMS Rx Tx)
    string(TOLOWER "${side}" name)
    string(TOUPPER "${side}" prefix)
    reject_rows(${side}NSduType ${name} ".Id = STACK_MIXED_${prefix}_NSDU"
        ".Id = 0u" "${derive}")
    reject_rows(${side}NSduType ${name} ".CallbackId = 4u" ".CallbackId = 0u"
        "${derive}")
    reject_rows(FrameType ${name}_frames "0u, MIXED_ID" "1u, MIXED_ID"
        "${derive}")
    reject_rows(FrameType ${name}_frames "FD_ID, 64u" "FD_ID, 9u" "${derive}")
endforeach()
# ADR-36..40. Each of the two local timers incurs jitter. Compare their
# combined budget with 90% of the unrounded peer timeout. Start with all
# five routes just inside the limit, then shorten one peer at a time.
# An optional fifth argument selects N_Ar or N_As on the five-tick route.
function(check_peer_budget side jitter fits short)
    string(REPLACE ".PeriodUs = 1000u,"
        ".PeriodUs = 1000u, .JitterUs = ${jitter}u," valid "${valid}")
    if(side STREQUAL "Tx")
        set(peer PeerNcrUs)
        set(original 7000)
        set(timer NasUs)
        set(local NcsUs)
        set(base 3000)
        set(other 2000)
    else()
        set(peer PeerNbsUs)
        set(original 10000)
        set(timer NarUs)
        set(local NbrUs)
        set(base 4000)
        set(other 3999)
    endif()
    string(TOLOWER "${side}" name)
    if(ARGC GREATER 4)
        # Four ticks plus 4 us jitter fit 4449 us on the other rows.
        change_rows(valid ${side}NSduType ${name}
            ".${local} = ${base}u" ".${local} = ${other}u")
        set(field ".${peer} = 4449u")
        set(ack "${ARGV4}")
        set(accepted ".${peer} = ${fits}u")
        # NbrUs includes N_Ar. NcsUs excludes N_As.
        set(selected_us 4000)
        if(side STREQUAL "Tx")
            math(EXPR selected_us "4000 - ${ack}")
        endif()
    else()
        set(ack 2000)
        set(field ".${peer} = ${fits}u")
        set(accepted "")
    endif()
    change_rows(valid ${side}NSduType ${name}
        ".${peer} = ${original}u" "${field}")
    file(WRITE "${table}" "${valid}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    check_budget_rows("${side} ${timer} ${ack} us"
        "${field}" ".${peer} = ${short}u" "${accepted}")
endfunction()
# Change exactly one of five timer fields. For the optional accepted
# value, use the timer pair prepared by check_peer_budget on that row.
function(check_budget_rows label field rejected accepted)
    # Advance past each original field without carrying the failure forward.
    string(LENGTH "${field}" width)
    set(prefix "")
    set(rest "${valid}")
    foreach(row RANGE 0 4)
        string(FIND "${rest}" "${field}" pos)
        if(pos LESS 0)
            message(FATAL_ERROR "Missing timer field in ${label} row ${row}")
        endif()
        string(SUBSTRING "${rest}" 0 ${pos} before)
        math(EXPR next "${pos} + ${width}")
        string(SUBSTRING "${rest}" ${next} -1 rest)
        set(selected "${before}")
        if(accepted)
            if(NOT before MATCHES "[.]${timer} = 2000u," OR
               NOT before MATCHES "[.]${local} = ${other}u,")
                message(FATAL_ERROR "Missing timer pair in ${label} row ${row}")
            endif()
            string(REPLACE ".${timer} = 2000u" ".${timer} = ${ack}u"
                selected "${before}")
            string(REPLACE ".${local} = ${other}u" ".${local} = ${selected_us}u"
                selected "${selected}")
            file(WRITE "${table}" "${prefix}${selected}${accepted}${rest}")
            execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
        endif()
        file(WRITE "${table}" "${prefix}${selected}${rejected}${rest}")
        expect_rejection("${label} row ${row}, ${rejected}" "${derive}")
        string(APPEND prefix "${before}${field}")
    endforeach()
    string(FIND "${rest}" "${field}" extra)
    if(NOT extra EQUAL -1)
        message(FATAL_ERROR "Unexpected extra ${label} timer field")
    endif()
endfunction()

check_stmin()
check_peer_budget(Rx 0 4445 4444)
check_peer_budget(Rx 1 4447 4446)
# ADR-38. 4000 + 2 * 7 equals 90% of 4460. Equality must fail on every row.
check_peer_budget(Rx 7 4461 4460)
check_peer_budget(Tx 0 5556 5555)
# 5000 + 2 * 2 equals 90% of 5560. Exercise both splits on every row.
# With N_Ar at 1999 us, borrowing 3999 us would drop N_Br by a tick.
foreach(side IN ITEMS Rx Tx)
    check_peer_budget(${side} 2 5561 5560 1999)
    check_peer_budget(${side} 2 5561 5560 2001)
endforeach()

reject_table(".CallbackId = 1u" ".CallbackId = 5u"
    "Check AOSAR_CANTP_CHANNEL_COUNT")
reject_table("1u, CLASSIC_ID, 8u" "5u, CLASSIC_ID, 8u"
    "Check AOSAR_CANTP_CHANNEL_COUNT")
reject_table("NORMAL_ID, NORMAL_DL, TRUE"
    "(NORMAL_ID & AOSAR_CAN_FD_FLAG) | 0x123u, NORMAL_DL, TRUE"
    "Check AOSAR_CANTP_CHANNEL_COUNT")
reject_table("NORMAL_ID, NORMAL_DL, TRUE"
    "(NORMAL_ID | 0x20000000u), NORMAL_DL, TRUE"
    "Check AOSAR_CANTP_CHANNEL_COUNT")
file(WRITE "${table}" "${valid}")
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)

# ADR-31. Leave CanTp intact. Require the native frame check to fail
# even when the router still has unique, in-range destinations.
function(reject_frame direction old new)
    string(REPLACE "${old}" "${new}" invalid "${valid}")
    file(WRITE "${table}" "${invalid}")
    backdate("${table}")
    expect_failure("${new}" "Invalid transport ${direction}")
endfunction()
reject_frame(input "CLASSIC_ID, .MinLength = 1u" "CLASSIC_ID, .MinLength = 2u")
reject_frame(input "FD_ID, .MinLength" "0x40000324u, .MinLength")
reject_frame(input "4u, 2u, 0u, 1u, 3u" "2u, 4u, 0u, 1u, 3u")
reject_frame(input "4u, 2u, 0u, 1u, 3u" "5u, 2u, 0u, 1u, 3u")
reject_frame(output "3u, 4u, 5u, 6u, 2u" "7u, 4u, 5u, 6u, 2u")
# Swap two eight-byte outputs with distinct IDs and confirmations.
reject_frame(output "3u, 4u, 5u, 6u, 2u" "3u, 6u, 5u, 4u, 2u")
reject_frame(output ".Length = 64u," ".Length = 48u,")
# Move both frames of 0x323 to controller 1. Change just the FC output
# for incoming data, then just the data output for incoming FC. Each
# wrong output is still a legal eight-byte Classical CAN frame.
function(check_tp_owners)
    string(REPLACE ".CanId = 0x323u, .MinLength"
        ".Hrh = 1u, .CanId = 0x323u, .MinLength" valid "${valid}")
    string(REPLACE "0x323u,\n      .Hth = CANIF_HTH"
        "0x323u,\n      .Hth = 3u" valid "${valid}")
    file(WRITE "${table}" "${valid}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    foreach(side IN ITEMS rx tx)
        if(side STREQUAL "rx")
            change_rows(split RxNSduType rx ".FcSlot = 3u" ".FcSlot = 1u")
        else()
            change_rows(split TxNSduType tx ".DataFrame = 2u" ".DataFrame = 0u")
        endif()
        file(WRITE "${table}" "${split}")
        backdate("${table}")
        expect_failure("${side} controller mismatch" "Invalid transport input")
        file(WRITE "${table}" "${valid}")
        backdate("${table}")
        execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
endfunction()
check_tp_owners()

# ADR-34. Shortening Rx alone must leave the 64-byte output valid.
# Matching CanIf to Rx instead of Tx must fail in the same build.
change_rows(short_rx FrameType rx_frames "FD_ID, 64u" "FD_ID, 12u")
file(WRITE "${table}" "${short_rx}")
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE ".Length = 64u," ".Length = 12u," wrong_side "${short_rx}")
file(WRITE "${table}" "${wrong_side}")
expect_failure("CanIf matches Rx instead of Tx" "Invalid transport output")

# ADR-35..39. Change both tables locally. CanIf must match Tx, even
# when the Rx capacity is larger.
function(check_fd_pair rx_bytes tx_bytes)
    change_rows(valid FrameType rx_frames "FD_ID, 64u" "FD_ID, ${rx_bytes}u")
    change_rows(pair FrameType tx_frames "FD_ID, 64u" "FD_ID, ${tx_bytes}u")
    string(REPLACE ".Length = 64u," ".Length = ${tx_bytes}u," matched "${pair}")
    file(WRITE "${table}" "${matched}")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    # Extra lengths are legal DLCs matching neither direction.
    foreach(wrong IN ITEMS ${rx_bytes} ${ARGN})
        string(REPLACE ".Length = 64u," ".Length = ${wrong}u," bad "${pair}")
        file(WRITE "${table}" "${bad}")
        expect_failure("CanIf ${wrong}, Rx ${rx_bytes}, Tx ${tx_bytes}"
            "Invalid transport output")
    endforeach()
endfunction()
check_fd_pair(16 48)
check_fd_pair(48 16)
check_fd_pair(12 32)
check_fd_pair(32 12)
check_fd_pair(20 24 16)
check_fd_pair(24 20 16)

# ADR-33. A shorter legal TX_DL must agree with CanIf. Keep the Rx
# ceiling at 64 throughout both builds of the same ECU.
change_rows(short_tx FrameType tx_frames "FD_ID, 64u" "FD_ID, 12u")
file(WRITE "${table}" "${short_tx}")
expect_failure("stale CanIf FD length" "Invalid transport output")
string(REPLACE ".Length = 64u," ".Length = 12u," matched "${short_tx}")
file(WRITE "${table}" "${matched}")
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)

reject_frame(output ".Length = MIXED_DL,"
    ".Length = MIXED_DL, .TriggerTransmit = TRUE,")
reject_frame(output ".CanIdMask = 0xFFFF0000u" ".CanIdMask = 0xFFFF0001u")
reject_frame(output "2u, 3u, 4u, 0u, 1u" "2u, 3u, 4u, 1u, 0u")
# Last IF handle, first past the TP suffix and the largest 16-bit ID.
foreach(id IN ITEMS 1u 7u 65535u)
    reject_frame(output ".ConfirmationId = LSDUR_TX_ROUTE_COUNT }"
        ".ConfirmationId = ${id} }")
endforeach()
file(WRITE "${table}" "${valid}")
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)

# Remove all Com senders but keep the five CanIf confirmations for FC.
file(READ "${stack}/Com_Cfg.h" com)
string(REGEX REPLACE "(COM_TX_[A-Z_]+) +[^\n]+" "\\1 0u" com "${com}")
string(REGEX REPLACE "COM_IPDU_GROUP_COUNT +2u" "COM_IPDU_GROUP_COUNT 1u"
    com "${com}")
string(REGEX REPLACE "COM_IPDU_GROUP_REF_COUNT +10u"
    "COM_IPDU_GROUP_REF_COUNT 5u" com "${com}")
file(WRITE "${ecu}/include/Com_Cfg.h" "#define COM_TX_PARTITION 0u\n${com}")
foreach(module IN ITEMS PduR LSduR)
    string(TOUPPER "${module}" prefix)
    file(READ "${host}/include/${module}_Cfg.h" header)
    string(REGEX REPLACE "${prefix}_TX_ROUTE_COUNT +2u"
        "${prefix}_TX_ROUTE_COUNT 0u" header "${header}")
    if(module STREQUAL "LSduR")
        string(PREPEND header "#define LSDUR_TP_TX_ROUTE_COUNT 5u\n")
    endif()
    file(WRITE "${ecu}/include/${module}_Cfg.h"
        "#define ${prefix}_META_DATA_SUPPORT STD_ON\n"
        "#define ${prefix}_TP_RX_ROUTE_COUNT 5u\n${header}")
endforeach()
file(WRITE "${ecu}/include/CanTp_Cfg.h"
    "#define CANTP_RX_NSDU_COUNT 65536u\n#define CANTP_TX_NSDU_COUNT 0u\n"
    "#include \"${host}/include/CanTp_Cfg.h\"\n")
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)

# ADR-31. With only reverse FC left, slot zero must still return to
# its original frame. Swap the first two confirmation targets.
reject_frame(output "2u, 3u, 4u, 0u, 1u" "3u, 2u, 4u, 0u, 1u")

# With no IF Tx prefix the first invalid confirmation moves to five.
reject_frame(output ".ConfirmationId = LSDUR_TX_ROUTE_COUNT }"
    ".ConfirmationId = 5u }")

# ADR-26. Two independent data handles share one outgoing FC. With no
# upper Tx rows, only the reply prefix can cause this collision.
string(REPLACE ".DataFrame = 2u,"
    ".DataFrame = 2u, .Format = CANTP_EXTENDED,
     .NSa = { 0u, TRUE }, .NTa = { 1u, TRUE }," replies "${valid}")
string(REPLACE ".FcSlot = 3u"
    ".FcSlot = 1u, .Format = CANTP_MIXED, .NAe = { 1u, TRUE }"
    replies "${replies}")
file(WRITE "${table}" "${replies}")
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE ".NAe = { 1u, TRUE }" ".NAe = { 0u, TRUE }"
    collision "${replies}")
file(WRITE "${table}" "${collision}")
expect_rejection("duplicate outgoing FC prefix")

# ADR-27. Share a Standard data handle with a Mixed 11 receiver.
# Changing just N_AE to a CF byte must invalidate the same build.
string(REPLACE ".DataFrame = 1u,"
    ".DataFrame = 2u, .Format = CANTP_MIXED, .NAe = { 0x40u, TRUE },"
    offsets "${valid}")
file(WRITE "${table}" "${offsets}")
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE ".NAe = { 0x40u, TRUE }" ".NAe = { 0x2Fu, TRUE }"
    collision "${offsets}")
file(WRITE "${table}" "${collision}")
expect_rejection("address overlaps Standard data PCI")

# Split the one-way ECU across two configuration objects. Changing only
# PduR's array must also rebuild the count in the CanTp object.
string(REGEX MATCH "static const CanTp_RxNSduType rx[^;]+;" rows "${valid}")
if(NOT rows)
    message(FATAL_ERROR "Missing Rx fixture")
endif()
file(WRITE "${ecu}/include/receivers.h" [=[
/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file receivers.h
 * @brief Share the complete Rx array across two ECU objects.
 */
#ifndef TEST_RECEIVERS_H
#define TEST_RECEIVERS_H
#include "CanTp_Config.h"
extern const CanTp_RxNSduType rx[5];
#endif /* TEST_RECEIVERS_H */
]=])
string(REPLACE "${rows}" "" split "${valid}")
file(WRITE "${table}" "#include \"receivers.h\"\n${split}")
string(REPLACE "static const" "const" rows "${rows}")
foreach(channel IN ITEMS 1 0)
    string(REPLACE ".Channel = 1u" ".Channel = ${channel}u" rx "${rows}")
    file(WRITE "${ecu}/src/PduR_Cfg.c" [=[
/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Cfg.c
 * @brief Supply Rx bindings to the CanTp configuration object.
 */
#include "receivers.h"
#include "stack.h"
]=] "${rx}\n")
    backdate("${ecu}/src/PduR_Cfg.c")
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    target_digest(current)
    if(current STREQUAL previous)
        message(FATAL_ERROR "Target still contains the previous channel count")
    endif()
    set(previous "${current}")
endforeach()
