# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# Keep each variant local to this CTest. No other target reads these headers.
set(work "${CMAKE_CURRENT_BINARY_DIR}/probes")
file(MAKE_DIRECTORY "${work}")
string(REPLACE "|" ";" includes "${includes}")
list(TRANSFORM includes PREPEND "-I")
set(flags -fsyntax-only -Wall -Wextra -Wpedantic -Werror -Wundef -Wshadow
    -Wconversion "-I${work}" ${includes})
if(detect)
    list(APPEND flags -DCOM_DEV_ERROR_DETECT=STD_ON)
else()
    list(APPEND flags -DCOM_DEV_ERROR_DETECT=STD_OFF)
endif()
set(runtime "${com}/src/Com.c" "${com}/src/Com_Rx.c"
    "${com}/src/Com_Tx.c" "${com}/src/Com_TxMode.c")

# Copy the guarded fixture, replacing only the settings under test.
# A bare name removes the binding entirely.
function(write_config module)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/${module}_Cfg.h" header)
    string(TOUPPER "${module}_CFG_H" guard)
    set(end "#endif /* ${guard} */")
    string(FIND "${header}" "${end}" marker)
    if(marker EQUAL -1)
        message(FATAL_ERROR "Missing fixture guard ${guard}")
    endif()
    foreach(setting IN LISTS ARGN)
        string(REGEX REPLACE "=.*" "" name "${setting}")
        string(REGEX REPLACE "#define ${name} +[^\n]+\n" "" header "${header}")
        if(setting MATCHES "=")
            string(REPLACE "=" " " entry "${setting}")
            string(REPLACE "${end}" "#define ${entry}\n${end}"
                header "${header}")
        endif()
    endforeach()
    file(WRITE "${work}/${module}_Cfg.h" "${header}")
endfunction()

function(check_config expected)
    write_config(Com ${ARGN})
    execute_process(COMMAND "${compiler}" ${flags} -std=c11 ${runtime}
        RESULT_VARIABLE status ERROR_VARIABLE errors)
    if(expected STREQUAL "")
        if(NOT status STREQUAL "0")
            message(FATAL_ERROR "Rejected ${ARGN}\n${errors}")
        endif()
    elseif(status STREQUAL "0" OR NOT errors MATCHES "${expected}")
        message(FATAL_ERROR "Expected ${expected} for ${ARGN}\n${errors}")
    endif()
endfunction()

# Compile all four units across retention, groups and callback options.
set(no_events COM_RX_TIMEOUT_CALLBACK_COUNT=0u COM_RX_TIMEOUT_DEM=STD_OFF
    COM_TIMEOUT_EVENT_COUNT=0u)
set(ungrouped COM_IPDU_GROUP_COUNT=0u COM_IPDU_GROUP_REF_COUNT=0u
    COM_RX_DM=STD_OFF ${no_events})
set(quiet COM_RX_CALLOUT_COUNT=0u COM_RX_ACK_CALLBACK_COUNT=0u
    COM_TX_ACK_CALLBACK_COUNT=0u)
file(WRITE "${work}/caller.c" "#include <Com.h>\n")
file(WRITE "${work}/router.c" "#include <PduR_Com.h>\n")
write_config(PduR)
foreach(rx IN ITEMS 0 4)
    foreach(tx IN ITEMS 0 2)
        set(slots COM_RX_RETAINED_COUNT=${rx}u COM_TX_RETAINED_COUNT=${tx}u)
        check_config("" ${slots} ${ungrouped} ${quiet})
        check_config("" ${slots} ${ungrouped})
        check_config("" ${slots} ${quiet} ${no_events})
        check_config("" ${slots})
        execute_process(COMMAND "${compiler}" ${flags} -std=c99
            "${work}/caller.c" "${work}/router.c"
            COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
endforeach()

# Each TP session consumes one I-PDU which cannot retain an IF buffer.
set(tp COM_RX_TP_COUNT=1u COM_TX_TP_COUNT=1u
    COM_RX_TP_MAX_LENGTH=72u COM_TX_TP_MAX_LENGTH=72u
    COM_RX_TP_BYTES=72u COM_TX_TP_BYTES=72u)
write_config(PduR PDUR_TX_ROUTE_COUNT=2u PDUR_TP_TX_ROUTE_COUNT=1u)
check_config("" ${tp} COM_RX_RETAINED_COUNT=3u COM_DMA_THRESHOLD=65535u)
check_config("Invalid COM_RX_RETAINED_COUNT" ${tp})
check_config("Invalid COM_TX_RETAINED_COUNT" ${tp}
    COM_RX_RETAINED_COUNT=3u COM_TX_RETAINED_COUNT=3u)
write_config(PduR)
check_config("Invalid COM_RX_RETAINED_COUNT" COM_RX_RETAINED_COUNT=5u)
check_config("Invalid COM_TX_RETAINED_COUNT" COM_TX_RETAINED_COUNT=4u)
check_config("Invalid COM_DMA_THRESHOLD" COM_DMA_THRESHOLD=0u)
check_config("Invalid COM_DMA_THRESHOLD" COM_DMA_THRESHOLD=65536u)
check_config("" COM_DMA_THRESHOLD=1u)

# Tx-only retention needs no release API. Rx requires an enabled binding.
write_config(PduR PDUR_COM_RELEASE_RX_BUFFER)
check_config("" COM_RX_RETAINED_COUNT=0u)
check_config("requires PduR_ComReleaseRxBuffer")
write_config(PduR PDUR_COM_RELEASE_RX_BUFFER=STD_OFF)
check_config("requires PduR_ComReleaseRxBuffer")

# These hosts evaluate ~0u at 32 bits in C and at a wider width in #if.
foreach(value IN ITEMS "(~0u>4294967295u)" "(~0u<4294967296ULL)")
    write_config(PduR "PDUR_COM_RELEASE_RX_BUFFER=${value}")
    check_config("requires PduR_ComReleaseRxBuffer")
endforeach()
