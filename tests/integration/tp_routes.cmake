# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)
include("${CMAKE_CURRENT_LIST_DIR}/ecu_checks.cmake")

# Reuse the reference host switches, controller and ABI. Only the test
# tables below are trusted, never an ECU supplied by the invoking build.
set(host "${root}/config/host")
set(ecu "${CMAKE_CURRENT_BINARY_DIR}/ecu")
set(src "${CMAKE_CURRENT_LIST_DIR}/routes")
foreach(file IN ITEMS include/ComStack_Types.h include/CanSM_Cfg.h
                      src/CanSM_Cfg.c)
    configure_file("${host}/${file}" "${ecu}/${file}" COPYONLY)
endforeach()
configure_file("${root}/tests/support/dem/Dem.h" "${ecu}/include/Dem.h"
    COPYONLY)
configure_file("${src}/route_ack.h" "${ecu}/include/route_ack.h" COPYONLY)
foreach(module IN ITEMS CanIf LSduR PduR Com CanTp)
    configure_file("${src}/${module}_Cfg.c"
        "${ecu}/src/${module}_Cfg.c" COPYONLY)
endforeach()

# Insert the transport settings inside the original header guards.
function(header module settings)
    string(TOUPPER "${module}" prefix)
    file(READ "${host}/include/${module}_Cfg.h" content)
    # Fixed routes need no slots, even with the metadata API enabled.
    if(metadata STREQUAL "ON" AND NOT module STREQUAL "CanTp")
        string(REPLACE "${prefix}_META_DATA_SUPPORT STD_OFF"
            "${prefix}_META_DATA_SUPPORT STD_ON" content "${content}")
    endif()
    if(module STREQUAL "Com")
        if(metadata STREQUAL "DEFAULT")
            string(REPLACE "#define COM_META_DATA_SUPPORT STD_OFF" ""
                content "${content}")
        else()
            string(PREPEND settings "#define COM_RX_METADATA_COUNT 0u\n"
                "#define COM_TX_METADATA_COUNT 0u\n")
        endif()
    endif()
    string(REPLACE "#define ${prefix}_CFG_H"
        "#define ${prefix}_CFG_H\n${settings}" content "${content}")
    foreach(direction IN ITEMS RX TX)
        set(count "${normal_${direction}}")
        if(module STREQUAL "CanIf")
            math(EXPR count "${count} + 8")
        elseif(module STREQUAL "Com")
            math(EXPR count "${count} + ${tp_${direction}}")
        endif()
        set(pattern "${prefix}_${direction}_(ROUTE|PDU|IPDU|SIGNAL)_COUNT")
        string(REGEX REPLACE "(#define ${pattern}) +[0-9]+u"
            "\\1 ${count}u" content "${content}")
    endforeach()
    if(module STREQUAL "Com")
        # A TP-only receiver can still enable Com signal filters.
        if(normal_RX EQUAL 0)
            string(REGEX REPLACE "COM_RX_FILTER +STD_OFF"
                "COM_RX_FILTER STD_ON" content "${content}")
        endif()
        string(REGEX REPLACE "COM_RX_ARRAY_STORAGE +STD_OFF"
            "COM_RX_ARRAY_STORAGE STD_ON" content "${content}")
        string(REGEX REPLACE "COM_RX_ARRAY_BYTES +0u"
            "COM_RX_ARRAY_BYTES 95u" content "${content}")
    endif()
    file(CONFIGURE OUTPUT "${ecu}/include/${module}_Cfg.h"
        CONTENT "@content@" @ONLY)
endfunction()

set(configure "${CMAKE_COMMAND}" -G Ninja -S "${root}"
    "-DCMAKE_C_COMPILER=${compiler}" "-DAOSAR_CONFIG_DIR=${ecu}"
    "-DAOSAR_TRUSTED_CONFIG_DIR=${ecu}")
set(build "${CMAKE_COMMAND}" --build native)
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    # Compare objects built with the same flags, even in a reused tree.
    set(native_flags "-DCMAKE_C_FLAGS=$ENV{CFLAGS}")
    set(target_flags "-DCMAKE_C_FLAGS=$ENV{CFLAGS} -DTEST_ROUTE_TARGET")
    set(cross "${CMAKE_COMMAND}" --build cross --target aosar_host_config)
endif()

# The Linux Generic toolchain uses the host compiler and ABI. Compare
# the tables, including relocations, without running any target code.
function(build_and_compare)
    execute_process(COMMAND ${cross} COMMAND_ERROR_IS_FATAL ANY)
    foreach(module IN ITEMS CanIf LSduR PduR Com CanTp CanSM)
        set(dir "config/CMakeFiles/aosar_host_config.dir")
        file(GLOB_RECURSE host_obj "native/${dir}/${module}_Cfg.c.o")
        file(GLOB_RECURSE target_obj "cross/${dir}/${module}_Cfg.c.obj")
        foreach(side IN ITEMS host target)
            execute_process(COMMAND objcopy --strip-debug
                --remove-section=.comment "${${side}_obj}" "${side}.o"
                COMMAND_ERROR_IS_FATAL ANY)
            file(SHA256 "${side}.o" ${side}_hash)
        endforeach()
        if(NOT host_hash STREQUAL target_hash)
            message(FATAL_ERROR "${module} differs between host and Generic")
        endif()
    endforeach()
endfunction()

# META-28. Array APIs are off. Check all seven other metadata services
# in the native archive, with the plain trigger as a positive control.
function(check_services)
    execute_process(COMMAND nm -g --defined-only -P
        native/bsw/communication/Com/libaosar_com.a OUTPUT_VARIABLE symbols
        COMMAND_ERROR_IS_FATAL ANY)
    if(NOT symbols MATCHES "(^|\n)Com_TriggerIPDUSend T ")
        message(FATAL_ERROR "Missing plain Com trigger")
    endif()
    # The dependency follows the Com switch, even with TP always enabled.
    execute_process(COMMAND nm -u -P native/bsw/communication/Com/libaosar_com.a
        OUTPUT_VARIABLE calls COMMAND_ERROR_IS_FATAL ANY)
    set(cancel_api "PduR_ComCancelTransmit U")
    if(NOT calls MATCHES "PduR_ComTransmit U" OR
       (cancellation AND NOT calls MATCHES "${cancel_api}") OR
       (NOT cancellation AND calls MATCHES "${cancel_api}"))
        message(FATAL_ERROR "Unexpected Com Tx dependencies")
    endif()
    foreach(api IN ITEMS TriggerIPDUSend ReceiveSignal ReceiveDynSignal
            ReceiveSignalGroup SendSignal SendDynSignal SendSignalGroup)
        set(service "(^|\n)Com_${api}WithMetaData ")
        if((metadata STREQUAL "ON" AND NOT symbols MATCHES "${service}T ")
           OR (NOT metadata STREQUAL "ON" AND symbols MATCHES "${service}"))
            message(FATAL_ERROR "Unexpected Com ${api} for ${metadata}")
        endif()
    endforeach()
endfunction()

function(profile normal_RX normal_TX det metadata)
    set(cancellation OFF)
    if("CANCEL" IN_LIST ARGN)
        set(cancellation ON)
    endif()
    message(STATUS "NORMAL ${normal_RX}/${normal_TX}, metadata ${metadata}, "
        "cancellation ${cancellation}")
    set(tp_RX 5)
    set(tp_TX 4)
    header(CanIf "")
    header(LSduR [=[
#define LSDUR_TP_RX_ROUTE_COUNT 8u
#define LSDUR_TP_TX_ROUTE_COUNT 8u]=])
    header(PduR [=[
#define PDUR_TP_RX_ROUTE_COUNT 5u
#define PDUR_TP_TX_ROUTE_COUNT 4u]=])
    header(CanTp [=[
#define CANTP_RX_NSDU_COUNT 5u
#define CANTP_TX_NSDU_COUNT 4u
#define CANTP_MAIN_FUNCTION_PERIOD_US 1000u]=])
    header(Com "
#define COM_RX_TP_COUNT 5u
#define COM_TX_TP_COUNT 4u
#define COM_TX_ACK_CALLBACK_COUNT 1u
#define COM_CANCELLATION_SUPPORT STD_${cancellation}
#define COM_TX_TIMEOUT_DEM STD_ON
#define COM_TIMEOUT_EVENT_COUNT 3u
#define COM_RX_TP_BYTES 96u
#define COM_TX_TP_BYTES 88u
#define COM_RX_TP_MAX_LENGTH 69u
#define COM_TX_TP_MAX_LENGTH 69u")
    if(normal_RX EQUAL 0)
        # Exercise a Tx-only Dem table with the optional Rx switch omitted.
        change("${ecu}/include/Com_Cfg.h"
            "#define COM_RX_TIMEOUT_DEM            STD_OFF" "")
    endif()

    if(cross)
        # Simulate an exporter preserving timestamps across all profiles.
        file(GLOB headers "${ecu}/include/*_Cfg.h")
        execute_process(COMMAND touch -t 200001010000 ${headers}
            COMMAND_ERROR_IS_FATAL ANY)
    endif()
    set(diagnostics "-DAOSAR_LSDUR_DEV_ERROR_DETECT=${det}"
        "-DAOSAR_PDUR_DEV_ERROR_DETECT=${det}"
        "-DAOSAR_COM_DEV_ERROR_DETECT=${det}")
    execute_process(COMMAND ${configure} -B native -DBUILD_TESTING=ON
        ${diagnostics} ${native_flags}
        "-DAOSAR_TEST_NORMAL_RX=${normal_RX}"
        "-DAOSAR_TEST_NORMAL_TX=${normal_TX}"
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND ${build} --target check_interfaces
        check_public_headers test_config_rx test_tp_routes
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir native
        -R "^(configured_routes|tp_routes|pdur_no_normal_rx_development_stop)$"
        --no-tests=error
        --output-on-failure COMMAND_ERROR_IS_FATAL ANY)
    if(cross)
        check_services()
        execute_process(COMMAND ${configure} -B cross ${diagnostics}
            -DCMAKE_SYSTEM_NAME=Generic ${target_flags}
            COMMAND_ERROR_IS_FATAL ANY)
        build_and_compare()
    endif()

    # PduR is checked first. Confirm LSduR recovery before a
    # PduR error could mask a stale LSduR confirmation table.
    reject_route(src/LSduR_Cfg.c "3u, 4u, 5u, 6u, 7u, 0u"
        "3u, 5u, 4u, 6u, 7u, 0u" "Invalid transport output")
    check_map_recovery()
    reject_route(src/PduR_Cfg.c "1u, 0u, 2u, 3u" "0u, 1u, 2u, 3u"
        "Invalid CanTp configuration or TP route")
    check_map_recovery()
endfunction()

# Resolve the fixture-relative path before applying a backdated change.
function(reject_route file before after reason)
    reject_change("${ecu}/${file}" "${before}" "${after}" "${reason}")
endfunction()

function(check_map_recovery)
    execute_process(COMMAND ${build} --target aosar_check_config
        COMMAND_ERROR_IS_FATAL ANY)
    if(cross)
        build_and_compare()
    endif()
endfunction()

# Only the Generic compiler sees these count changes. Restore the
# original headers with the same old timestamp after each rejection.
function(target_count module key before after)
    set(path "${ecu}/include/${module}_Cfg.h")
    set(old "#define ${key} ${before}u")
    set(new "#ifdef TEST_ROUTE_TARGET\n#define ${key} ${after}")
    change("${path}" "${old}"
        "${new}\n#else\n${old}\n#endif /* TEST_ROUTE_TARGET */")
endfunction()

function(reject_target_twice reason)
    foreach(attempt RANGE 1 2)
        reject(cross aosar_host_config "${reason}")
    endforeach()
endfunction()

function(check_target_counts direction)
    string(TOUPPER "${direction}" key)
    if(direction STREQUAL "Rx")
        set(tp 5)
    else()
        set(tp 4)
    endif()
    math(EXPR total "${tp} + 2")
    foreach(module IN ITEMS LSduR PduR CanIf Com)
        file(READ "${ecu}/include/${module}_Cfg.h" saved_${module})
    endforeach()
    foreach(stale IN ITEMS both Com CanIf)
        foreach(module IN ITEMS LSduR PduR)
            string(TOUPPER "${module}" prefix)
            target_count(${module} ${prefix}_${key}_ROUTE_COUNT 2 0u)
        endforeach()
        if(stale STREQUAL "Com")
            target_count(CanIf CANIF_${key}_PDU_COUNT 10 8u)
        elseif(stale STREQUAL "CanIf")
            foreach(kind IN ITEMS IPDU SIGNAL)
                target_count(Com COM_${key}_${kind}_COUNT ${total} ${tp}u)
            endforeach()
        endif()
        reject_target_twice("Incomplete ${direction} routes")
        foreach(module IN ITEMS LSduR PduR CanIf Com)
            write_input("${ecu}/include/${module}_Cfg.h" "${saved_${module}}")
        endforeach()
        build_and_compare()
    endforeach()
endfunction()

profile(0 0 OFF DEFAULT)
# ECUC_Com_00709. Isolate the global switch, then remove each peer
# capability separately while the two confirmation IDs are reversed.
set(com_header "${ecu}/include/Com_Cfg.h")
set(cancel "COM_CANCELLATION_SUPPORT STD_")
set(fd ".PduRId = (PDUR_TX_ROUTE_COUNT) + 1u,")
set(request "${fd} .CancelOnTimeout = TRUE,")
reject_route(src/Com_Cfg.c "${fd}" "${request}" "route for I-PDU 1")
change("${com_header}" "${cancel}OFF" "${cancel}ON")
check_map_recovery()
foreach(fc IN ITEMS 6 7)
    set(slot ".FcSlot = ${fc}u },\n      .Tc = ")
    reject_route(src/CanTp_Cfg.c "${slot}TRUE" "${slot}FALSE"
        "Invalid CanTp configuration or TP route")
    check_map_recovery()
endforeach()
change("${com_header}" "${cancel}ON" "${cancel}OFF")
check_map_recovery()
# Off accepts omitted counts or explicit zeros, never a storage request.
set(counts 1u)
if(cross)
    # Linux preprocesses ~0u at a greater width than the C compiler.
    list(APPEND counts "((~0u == 0xFFFFFFFFu) ? 1u : 0u)"
        "((~0u == 0xFFFFFFFFu) ? 0u : 1u)")
endif()
foreach(side IN ITEMS RX TX)
    set(key "COM_${side}_METADATA_COUNT")
    set(guard "#define COM_CFG_H")
    foreach(count IN LISTS counts)
        reject_route(include/Com_Cfg.h "${guard}"
            "${guard}\n#define ${key} ${count}"
            "Com metadata disabled")
    endforeach()
endforeach()
foreach(module IN ITEMS LSduR PduR)
    string(TOUPPER "${module}" prefix)
    reject_route("src/${module}_Cfg.c" "Count = ${prefix}_RX_ROUTE_COUNT"
        "Count = 1u" "Receive table counts disagree")
endforeach()
reject_route(include/PduR_Cfg.h "PDUR_RX_ROUTE_COUNT 0u"
    "PDUR_RX_ROUTE_COUNT 2u" "Inconsistent NORMAL route counts")
reject_route(include/LSduR_Cfg.h "LSDUR_TX_ROUTE_COUNT 0u"
    "LSDUR_TX_ROUTE_COUNT 2u" "Inconsistent NORMAL route counts")

# Keep both endpoint counts valid. Break only the reverse FC routing.
reject_route(src/LSduR_Cfg.c "7u, 0u, 1u, 2u, 3u, 4u, 5u, 6u"
    "7u, 0u, 1u, 2u, 3u, 4u, 6u, 5u" "Invalid transport input")
reject_route(src/PduR_Cfg.c "{ 1u, FALSE }, { 0u, FALSE }"
    "{ 0u, FALSE }, { 1u, FALSE }" "Invalid CanTp configuration or TP route")

# Both endpoints can agree and still exceed the Com or CanIf table.
# Also cover the case where only the target compiler sees the change.
if(cross)
    foreach(direction IN ITEMS Rx Tx)
        string(TOUPPER "${direction}" key)
        foreach(module IN ITEMS LSduR PduR)
            string(TOUPPER "${module}" prefix)
            set(path "${ecu}/include/${module}_Cfg.h")
            file(READ "${path}" saved_${module})
            target_count(${module} ${prefix}_${key}_ROUTE_COUNT 0
                "((~0u == 0xFFFFFFFFu) ? 2u : 0u)")
        endforeach()
        reject(cross aosar_host_config "Invalid NORMAL ${direction} count")
        foreach(module IN ITEMS LSduR PduR)
            set(path "${ecu}/include/${module}_Cfg.h")
            change("${path}" "((~0u == 0xFFFFFFFFu) ? 2u : 0u)" "2u")
        endforeach()
        reject(cross aosar_host_config "Incomplete ${direction} routes")
        foreach(module IN ITEMS LSduR PduR)
            write_input("${ecu}/include/${module}_Cfg.h" "${saved_${module}}")
        endforeach()
    endforeach()
endif()

# The global pull switch needs an LSduR pull callback in this host.
foreach(module IN ITEMS CanIf LSduR PduR Com)
    string(TOUPPER "${module}" prefix)
    set(file "${ecu}/include/${module}_Cfg.h")
    change("${file}" "${prefix}_TRIGGER_TRANSMIT_SUPPORT STD_OFF"
        "${prefix}_TRIGGER_TRANSMIT_SUPPORT STD_ON")
endforeach()
reject_config("TriggerTransmit requires a NORMAL Tx route")

# Keep DET fixed so a flag change cannot mask stale objects. Repeat
# both profiles without NORMAL inputs with diagnostics on.
profile(0 2 OFF OFF)
profile(2 2 OFF OFF)
if(cross)
    check_target_counts(Rx)
    check_target_counts(Tx)
endif()
profile(2 0 OFF OFF)
profile(0 0 OFF OFF)
if(cross)
    # META-28. Keep the nested native checker valid. The target must
    # reject nonzero counts in preprocessing and in C independently.
    set(path "${ecu}/include/Com_Cfg.h")
    file(READ "${path}" original)
    foreach(side IN ITEMS RX TX)
        foreach(count IN LISTS counts)
            target_count(Com COM_${side}_METADATA_COUNT 0 "${count}")
            reject_target_twice("Com metadata disabled")
            write_input("${path}" "${original}")
            build_and_compare()
        endforeach()
    endforeach()
endif()
# Toggle only metadata on pure TP, then keep DET off while exercising
# fixed-ID signal services with each possible NORMAL prefix.
profile(0 0 OFF ON)
profile(2 0 OFF ON CANCEL)
profile(2 2 OFF ON CANCEL)
# TP-30/31. A disabled Tc can hide an unwanted Com cancellation request.
# Keep both peers capable first, then clear only the matching peer's Tc.
function(run_no_cancel disabled)
    execute_process(COMMAND ${build} --target test_tp_routes
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND native/tests/test_tp_routes no-cancel "${disabled}"
        COMMAND_ERROR_IS_FATAL ANY)
endfunction()

function(check_cancellation disabled)
    math(EXPR off_slot "6 + ${disabled}")
    math(EXPR on_slot "7 - ${disabled}")
    set(source "PDUR_TX_ROUTE_COUNT) + ${disabled}u,")
    set(guard "#if (COM_CANCELLATION_SUPPORT) == STD_ON")
    set(binding "${source}\n${guard}\n      .CancelOnTimeout = ")
    set(off ".FcSlot = ${off_slot}u },\n      .Tc = ")
    set(on ".FcSlot = ${on_slot}u },\n      .Tc = ")
    set(reason "Invalid CanTp configuration or TP route")
    change("${ecu}/src/Com_Cfg.c" "${binding}TRUE" "${binding}FALSE")
    run_no_cancel(${disabled})
    change("${ecu}/src/CanTp_Cfg.c" "${off}TRUE" "${off}FALSE")
    check_map_recovery()
    run_no_cancel(${disabled})
    if("CHECK_REJECTIONS" IN_LIST ARGN)
        foreach(attempt RANGE 1 2)
            reject_route(src/CanTp_Cfg.c "${on}TRUE" "${on}FALSE" "${reason}")
            check_map_recovery()
            reject_route(src/Com_Cfg.c "${binding}FALSE" "${binding}TRUE"
                "${reason}")
            check_map_recovery()
        endforeach()
    endif()
    change("${ecu}/src/Com_Cfg.c" "${binding}FALSE" "${binding}TRUE")
    change("${ecu}/src/CanTp_Cfg.c" "${off}FALSE" "${off}TRUE")
    check_map_recovery()
endfunction()
foreach(disabled IN ITEMS 0 1)
    check_cancellation(${disabled} CHECK_REJECTIONS)
endforeach()
# Reuse the first NORMAL or TP source. Both maps have valid counts,
# but confirmations can no longer reach the second I-PDU.
reject_route(src/Com_Cfg.c ".PduRId = 1u" ".PduRId = 0u"
    "route for I-PDU 5")
check_map_recovery()
reject_route(src/Com_Cfg.c "${fd}" ".PduRId = (PDUR_TX_ROUTE_COUNT) + 0u,"
    "Invalid CanTp configuration or TP route")
check_map_recovery()
profile(0 2 OFF ON CANCEL)
profile(0 2 ON ON CANCEL)
reject_route(include/Com_Cfg.h "COM_META_DATA_SUPPORT STD_ON"
    "COM_META_DATA_SUPPORT STD_OFF" "Inconsistent metadata switches")
foreach(direction IN ITEMS Rx Tx)
    string(TOUPPER "${direction}" side)
    set(key "COM_${side}_METADATA_COUNT")
    reject_route(include/Com_Cfg.h "${key} 0u" "${key} 1u"
        "Invalid Com ${direction} metadata slots")
endforeach()
# Cover both DET settings with and without a NORMAL prefix. The 2/2
# DET-off profile above also checks rejected cancellation requests.
foreach(profile_args IN ITEMS "2;2;ON" "0;0;OFF" "0;0;ON")
    profile(${profile_args} ON CANCEL)
    foreach(disabled IN ITEMS 0 1)
        check_cancellation(${disabled})
    endforeach()
endforeach()
profile(0 0 ON OFF CANCEL)
