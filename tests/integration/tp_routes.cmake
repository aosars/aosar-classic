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
configure_file("${src}/route_ack.h" "${ecu}/include/route_ack.h" COPYONLY)
foreach(module IN ITEMS CanIf LSduR PduR Com CanTp)
    configure_file("${src}/${module}_Cfg.c"
        "${ecu}/src/${module}_Cfg.c" COPYONLY)
endforeach()

# Insert the transport settings inside the original header guards.
function(header module settings)
    string(TOUPPER "${module}" prefix)
    file(READ "${host}/include/${module}_Cfg.h" content)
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
function(check_objects)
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

function(profile normal_RX normal_TX det)
    message(STATUS "NORMAL Rx/Tx ${normal_RX}/${normal_TX}")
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
    header(Com [=[
#define COM_RX_TP_COUNT 5u
#define COM_TX_TP_COUNT 4u
#define COM_TX_ACK_CALLBACK_COUNT 1u
#define COM_RX_TP_BYTES 96u
#define COM_TX_TP_BYTES 88u
#define COM_RX_TP_MAX_LENGTH 69u
#define COM_TX_TP_MAX_LENGTH 69u]=])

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
        execute_process(COMMAND ${configure} -B cross ${diagnostics}
            -DCMAKE_SYSTEM_NAME=Generic ${target_flags}
            COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND ${cross} COMMAND_ERROR_IS_FATAL ANY)
        check_objects()
    endif()
endfunction()

# Mutate one field at a time in the generated test directory. A compiler
# failure unrelated to the intended diagnostic must not satisfy the case.
function(reject_route file before after reason)
    set(path "${ecu}/${file}")
    file(READ "${path}" original)
    change("${path}" "${before}" "${after}")
    reject_config("${reason}")
    file(WRITE "${path}" "${original}")
endfunction()

profile(0 0 OFF)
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
reject_route(src/LSduR_Cfg.c "5u, 2u, 3u, 4u, 1u, 6u"
    "6u, 2u, 3u, 4u, 1u, 5u" "Invalid transport input")
reject_route(src/LSduR_Cfg.c "4u, 5u, 6u, 7u, 0u" "5u, 4u, 6u, 7u, 0u"
    "Invalid transport output")
reject_route(src/PduR_Cfg.c "{ 1u, FALSE }, { 0u, FALSE }"
    "{ 0u, FALSE }, { 1u, FALSE }" "Invalid CanTp configuration or TP route")
reject_route(src/PduR_Cfg.c "1u, 0u, 2u, 3u" "0u, 1u, 2u, 3u"
    "Invalid CanTp configuration or TP route")

# Both endpoints can agree and still exceed the Com or CanIf table.
# Also cover the case where only the target compiler sees the change.
if(cross)
    foreach(direction IN ITEMS Rx Tx)
        string(TOUPPER "${direction}" key)
        foreach(module IN ITEMS LSduR PduR)
            string(TOUPPER "${module}" prefix)
            set(name "${prefix}_${key}_ROUTE_COUNT")
            set(path "${ecu}/include/${module}_Cfg.h")
            file(READ "${path}" saved_${module})
            set(guard "#ifdef TEST_ROUTE_TARGET\n#define ${name}")
            set(override "${guard} ((~0u == 0xFFFFFFFFu) ? 2u : 0u)")
            change("${path}" "#define ${name} 0u"
                "${override}\n#else\n#define ${name} 0u\n#endif /* target */")
        endforeach()
        reject(cross aosar_host_config "Invalid NORMAL ${direction} count")
        foreach(module IN ITEMS LSduR PduR)
            set(path "${ecu}/include/${module}_Cfg.h")
            change("${path}" "((~0u == 0xFFFFFFFFu) ? 2u : 0u)" "2u")
        endforeach()
        reject(cross aosar_host_config "Incomplete ${direction} routes")
        foreach(module IN ITEMS LSduR PduR)
            file(WRITE "${ecu}/include/${module}_Cfg.h" "${saved_${module}}")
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

# Keep DET fixed so a flag change cannot mask stale objects. Then
# repeat the two profiles without NORMAL inputs with diagnostics on.
profile(0 2 OFF)
profile(2 2 OFF)
profile(2 0 OFF)
profile(0 0 OFF)
profile(0 2 ON)
profile(0 0 ON)
