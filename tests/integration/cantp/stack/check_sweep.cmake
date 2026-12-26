# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# ADR-67. A typo or extra argument must not silently run the default suite.
foreach(args IN ITEMS "sweep-unknown" "sweep-midpoint;extra")
    execute_process(COMMAND "${PROGRAM}" ${args}
        RESULT_VARIABLE status OUTPUT_VARIABLE report TIMEOUT 10)
    if(NOT status STREQUAL "1" OR NOT report MATCHES "Invalid sweep selector")
        message(FATAL_ERROR "Bad selector result (${status}) for ${args}")
    endif()
endforeach()

# Require all three intended failures and successful reuse. A Det stop,
# timeout or a stale timing pair on another test must fail this check.
execute_process(
    COMMAND "${PROGRAM}" sweep-failures
    RESULT_VARIABLE status
    OUTPUT_VARIABLE report
    ERROR_VARIABLE errors
    TIMEOUT 10
)
set(pair "OVFLW bus=FD result=E_NOT_OK N_Ar_us=1001 N_Br_us=3001")
string(APPEND pair " firstTick=0 confirmTick=1")
set(budget "OVFLW bus=Classic result=E_OK N_Ar_us=0 CanTpNbr_us=4000")
string(REGEX MATCHALL "OVFLW bus=" cases "${report}")
list(LENGTH cases count)
if(NOT status STREQUAL "3" OR NOT errors STREQUAL "" OR NOT count EQUAL 2
   OR NOT report MATCHES ":probe_pair:FAIL:[^\n]*${pair}\n"
   OR NOT report MATCHES ":probe_unrelated:FAIL:independent\n"
   OR NOT report MATCHES ":probe_budget:FAIL:[^\n]*${budget}\n"
   OR NOT report MATCHES ":test_classic:PASS\n")
    message(FATAL_ERROR
        "Unexpected sweep output (${status})\n${report}${errors}")
endif()
