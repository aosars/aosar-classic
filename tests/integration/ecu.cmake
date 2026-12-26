# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# Build a standalone ECU. No CanTp headers, transport tables or generator.
set(host "${root}/config/host")
set(ecu "${CMAKE_CURRENT_BINARY_DIR}/ecu")
set(types "${ecu}/include/ComStack_Types.h")
set(header "${ecu}/include/Com_Cfg.h")
set(table "${ecu}/src/Com_Cfg.c")
set(filters "${ecu}/src/CanIf_Cfg.c")
configure_file("${host}/include/ComStack_Types.h" "${types}" COPYONLY)
foreach(module IN ITEMS CanIf LSduR PduR Com CanSM)
    foreach(path IN ITEMS "include/${module}_Cfg.h" "src/${module}_Cfg.c")
        configure_file("${host}/${path}" "${ecu}/${path}" COPYONLY)
    endforeach()
endforeach()

function(change path before after)
    file(READ "${path}" original)
    string(REPLACE "${before}" "${after}" updated "${original}")
    if(updated STREQUAL original)
        message(FATAL_ERROR "Missing '${before}' in ${path}")
    endif()
    file(WRITE "${path}" "${updated}")
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        execute_process(COMMAND touch -t 200001010000 "${path}"
            COMMAND_ERROR_IS_FATAL ANY)
    endif()
endfunction()

# A compilation or link failure unrelated to the test must not pass it.
function(reject build target reason)
    # Preserve quoted type names in localized UTF-8 Ninja diagnostics.
    execute_process(COMMAND "${CMAKE_COMMAND}" --build ${build}
        --target ${target}
        RESULT_VARIABLE status OUTPUT_VARIABLE log ERROR_VARIABLE log
        ENCODING UTF-8)
    if(status EQUAL 0 OR NOT log MATCHES "${reason}")
        message(FATAL_ERROR "${build}/${target} expected '${reason}'\n${log}")
    endif()
endfunction()

set(configure "${CMAKE_COMMAND}" -G Ninja -S "${root}"
    "-DAOSAR_CONFIG_DIR=${ecu}" "-DCMAKE_C_COMPILER=${compiler}")
set(build "${CMAKE_COMMAND}" --build native)
set(check ${build} --target aosar_check_config)
execute_process(COMMAND ${configure} -B native -DBUILD_TESTING=OFF
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${check} COMMAND_ERROR_IS_FATAL ANY)

# Restore the original definition after each independent negative case.
function(reject_header before after reason)
    change("${types}" "${before}" "${after}")
    reject(native aosar_check_config "${reason}")
    if(cross)
        reject(cross aosar_host_config "${reason}")
    endif()
    configure_file("${host}/include/ComStack_Types.h" "${types}" COPYONLY)
endfunction()

function(reject_type type original invalid)
    reject_header("${original} ${type}" "${invalid} ${type}"
        "${type} must match")
endfunction()

reject_type(CbkHandleIdType uint16 uint32)
reject_type(NetworkHandleType uint8 uint16)
reject_type(PduIdType uint16 uint32)
reject_type(PduLengthType uint32 uint16)
reject_type(CbkHandleIdType uint16 "const uint16")
reject_type(NetworkHandleType uint8 "const uint8")
reject_type(PduLengthType uint32 "volatile uint32")
reject_header("TP_BS = 0x01" "TP_BS = 0x03" "Transport parameter selectors")
reject_header("PduLengthType TxTpDataCnt" "uint16 TxTpDataCnt"
    "Transport retry field types")
reject_header("uint8 *MetaDataPtr" "const uint8 *MetaDataPtr"
    "MetaDataPtr must match")
change("${types}" "*SduDataPtr;" "*Temporary;")
change("${types}" "*MetaDataPtr;" "*SduDataPtr;")
reject_header("*Temporary;" "*MetaDataPtr;" "PDU field layout")

# Compile the real signal bounds without linking fictitious 64K tables.
file(READ "${header}" com)
string(REGEX MATCH "COM_TX_IPDU_COUNT +2u" tx_count "${com}")
change("${header}" "${tx_count}" "COM_TX_IPDU_COUNT 0u")
reject(native aosar_com "Tx signals and timeout callbacks require")
change("${header}" "COM_TX_IPDU_COUNT 0u" "${tx_count}")
string(REGEX MATCH "COM_RX_SIGNAL_COUNT +2u" count "${com}")
change("${header}" "${count}" "COM_RX_SIGNAL_COUNT 1u")
reject(native aosar_com "Each Com Rx I-PDU requires a signal")
change("${header}" "COM_RX_SIGNAL_COUNT 1u" "${count}")
change("${header}" "${count}" "COM_RX_SIGNAL_COUNT 65532u")
execute_process(COMMAND ${build} --target aosar_com COMMAND_ERROR_IS_FATAL ANY)
change("${header}" "65532u" "65533u")
reject(native aosar_com "Com signal handles must fit")
change("${header}" "65533u" "65536u")
foreach(module IN ITEMS CanIf LSduR PduR Com)
    set(path "${ecu}/include/${module}_Cfg.h")
    file(READ "${path}" cfg)
    string(REGEX REPLACE "(_TX_(ROUTE|PDU|IPDU|SIGNAL)_COUNT +)[24]u"
        "\\1 0u" rx "${cfg}")
    if(rx STREQUAL cfg)
        message(FATAL_ERROR "Missing Tx counts in ${path}")
    endif()
    file(WRITE "${path}" "${rx}")
endforeach()
execute_process(COMMAND ${build} --target aosar_com COMMAND_ERROR_IS_FATAL ANY)
change("${header}" "65536u" "65537u")
reject(native aosar_com "Com signal handles must fit")
change("${header}" "65537u" "2u")
execute_process(COMMAND ${check} COMMAND_ERROR_IS_FATAL ANY)

# CFG-01..03. Filter identity, unique ownership and shortest frame.
change("${filters}" "0x456u" "0x123u")
reject(native aosar_check_config "share a filter key")
configure_file("${host}/src/CanIf_Cfg.c" "${filters}" COPYONLY)
set(routes "${ecu}/src/PduR_Cfg.c")
change("${routes}" "ComConf_ComIPdu_StatusIPdu" "COM_RX_IPDU_COUNT")
reject(native aosar_check_config "Invalid PduR route 1")
change("${routes}" "COM_RX_IPDU_COUNT" "ComConf_ComIPdu_WheelIPdu")
reject(native aosar_check_config "invalid I-PDU or signal layout")
configure_file("${host}/src/PduR_Cfg.c" "${routes}" COPYONLY)
change("${table}" "    ComConf_ComSignal_WheelByte," "")
reject(native aosar_check_config "Unexpected ECU table length")
configure_file("${host}/src/Com_Cfg.c" "${table}" COPYONLY)
change("${table}" "    ComConf_ComSignal_WheelByte,"
    "    ComConf_ComSignal_StatusByte,")
reject(native aosar_check_config "invalid I-PDU or signal layout")
configure_file("${host}/src/Com_Cfg.c" "${table}" COPYONLY)

# Generic uses the host ABI. A real target executable must never run.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    execute_process(COMMAND ${configure} -B cross -DCMAKE_SYSTEM_NAME=Generic
        COMMAND_ERROR_IS_FATAL ANY)
    set(cross "${CMAKE_COMMAND}" --build cross --target aosar_host_config)
    execute_process(COMMAND ${cross} COMMAND_ERROR_IS_FATAL ANY)
endif()

# Run these checks with both the native and Generic build paths.
reject_type(PduIdType uint16 "const uint16")
# Even an IF-only ECU must expose the TP types to C99 clients. Inserting
# a field can silently redirect a positional initializer without changing
# the structure size or the relative order of the required members.
reject_header("} BufReq_ReturnType;" "} OtherResult;" "BufReq_ReturnType")
reject_header("} TPParameterType;" "} OtherParameter;" "TPParameterType")
reject_header("PduLengthType SduLength;"
    "PduLengthType Extra;\n    PduLengthType SduLength;"
    "PDU field layout")
reject_header("PduLengthType TxTpDataCnt;"
    "PduLengthType Extra;\n    PduLengthType TxTpDataCnt;"
    "Transport retry field layout")
reject_header("} RetryInfoType;" "    uint32 Extra;\n} RetryInfoType;"
    "Transport retry field layout")
if(cross)
    execute_process(COMMAND ${cross} COMMAND_ERROR_IS_FATAL ANY)
endif()

# Assert the opt-in suite actually ran, including both diagnostic modes.
execute_process(COMMAND ${configure} -B native -DBUILD_TESTING=ON
    -DAOSAR_TEST_REFERENCE_RX=ON COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
set(run "${CMAKE_CTEST_COMMAND}" --test-dir native --no-tests=error
    --output-on-failure)
execute_process(COMMAND ${run} -R "^RX-|^configured_routes$"
    OUTPUT_VARIABLE results RESULT_VARIABLE status)
if(NOT status EQUAL 0 OR NOT results MATCHES "out of 20")
    message(FATAL_ERROR "Expected 19 RX cases and one route test\n${results}")
endif()
set(expected configured_routes RX-05-08-errors)
foreach(id IN ITEMS 01 02 03 04 05 06 07 07-prepare 08)
    list(APPEND expected RX-${id} RX-${id}-det)
endforeach()
foreach(name IN LISTS expected)
    if(NOT results MATCHES "${name} +[.]+ +Passed")
        message(FATAL_ERROR "Missing ${name}\n${results}")
    endif()
endforeach()

change("${table}" ".BitPosition = 8u" ".BitPosition = 9u")
foreach(attempt RANGE 1 2)
    reject(native aosar_check_config "invalid I-PDU or signal layout")
    if(cross)
        reject(cross aosar_host_config "invalid I-PDU or signal layout")
    endif()
endforeach()

# Recover with a different layout. Same numeric ID on Classic and FD.
change("${filters}" "0x456u" "0x40000123u")
change("${filters}" ".MinLength = 2u" ".MinLength = 64u")
change("${table}" ".Length = 2u" ".Length = 64u")
change("${table}" ".BitPosition = 9u" ".BitPosition = 504u")
execute_process(COMMAND ${configure} -B native -DAOSAR_TEST_REFERENCE_RX=OFF
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${run} COMMAND_ERROR_IS_FATAL ANY)
if(cross)
    execute_process(COMMAND ${cross} COMMAND_ERROR_IS_FATAL ANY)
    foreach(ext IN ITEMS obj o)
        file(GLOB_RECURSE object "cross/Com_Cfg.c.${ext}")
        list(FILTER object INCLUDE REGEX "/aosar_host_config[.]dir/")
        execute_process(COMMAND "${compiler}" -std=c11 -Wall -Wextra -Werror
            "-I${root}/bsw/include" "-I${ecu}/include"
            "-I${root}/bsw/communication/Com/include"
            "-I${root}/bsw/communication/Com/config"
            "${CMAKE_CURRENT_LIST_DIR}/check_com.c" "${object}" -o check_com
            COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND ./check_com COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
endif()
