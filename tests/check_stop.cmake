# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# A crash or timeout must never satisfy a development stop expectation.
function(check_exit program mode code expected)
    execute_process(
        COMMAND "${program}" "${mode}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE report
        ERROR_VARIABLE errors
        TIMEOUT 5
    )
    # Nonempty reports are one line. Before Det_Init both streams stay empty.
    if(NOT expected STREQUAL "")
        string(APPEND expected "\n")
    endif()
    if(NOT status STREQUAL code OR NOT report STREQUAL expected
       OR NOT errors STREQUAL "")
        message(FATAL_ERROR
            "${SUITE}/${mode}: expected ${code} '${expected}', "
            "got ${status} '${report}', stderr '${errors}'"
        )
    endif()
endfunction()

# Reports contain decimal module, instance, service and error identifiers.
function(check_stop mode expected)
    check_exit("${PROGRAM}" "${mode}" 70 "${expected}")
    if(DEFINED DETECT_OFF)
        check_exit("${DETECT_OFF}" "${mode}" 0 "rejected")
    endif()
endfunction()

if(SUITE STREQUAL "det")
    check_stop(before-init "")
    check_stop(after-init "development 132 60 66 2")
elseif(SUITE STREQUAL "com")
    check_stop(uninit  "50 0 66 2")
    check_stop(pdu     "50 0 66 1")
    check_stop(payload "50 0 66 3")
    check_stop(signal  "50 0 11 1")
    check_stop(output  "50 0 11 3")
    check_stop(deinit  "50 0 11 2")
elseif(SUITE STREQUAL "pdur")
    check_stop(uninit "51 132 66 1")
    check_stop(repeat "51 0 240 1")
    check_stop(id     "51 132 66 2")
    check_stop(pdu    "51 132 66 9")
    check_stop(data   "51 132 66 9")
elseif(SUITE STREQUAL "lsdur")
    check_stop(uninit "132 60 66 1")
    check_stop(repeat "132 0 1 1")
    check_stop(id     "132 60 66 2")
    check_stop(pdu    "132 60 66 3")
    check_stop(data   "132 60 66 3")
    check_stop(tx-uninit      "132 51 73 1")
    check_stop(tx-id          "132 51 73 2")
    check_stop(tx-pdu         "132 51 73 3")
    check_stop(tx-data        "132 51 73 3")
    check_stop(confirm-uninit "132 60 64 1")
    check_stop(confirm-id     "132 60 64 2")
elseif(SUITE STREQUAL "canif")
    check_stop(uninit     "60 0 20 30")
    check_stop(mailbox    "60 0 20 20")
    check_stop(pdu        "60 0 20 20")
    check_stop(data       "60 0 20 20")
    check_stop(controller "60 0 20 15")
    check_stop(hrh        "60 0 20 12")
    check_stop(id         "60 0 20 10")
    check_stop(mode       "60 0 9 22")
    check_stop(tx-uninit      "60 0 73 30")
    check_stop(tx-id          "60 0 73 50")
    check_stop(tx-pdu         "60 0 73 20")
    check_stop(tx-data        "60 0 73 20")
    check_stop(confirm-uninit "60 0 19 30")
    check_stop(confirm-id     "60 0 19 13")
elseif(SUITE STREQUAL "invalid_config")
    check_stop(canif "60 0 1 80")
    check_stop(lsdur "132 0 1 0")
    check_stop(pdur  "51 0 240 0")
    check_stop(com   "50 0 1 4")
elseif(SUITE STREQUAL "host_rx")
    check_stop(RX-05-hrh   "60 0 20 12")
    check_stop(RX-08-lsdur "132 60 66 2")
    check_stop(RX-08-pdur  "51 132 66 2")
else()
    message(FATAL_ERROR "Unknown stop suite '${SUITE}'")
endif()
