# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Use the same library and change only the last slot of one direction.
function(check_binding test stack)
    add_executable(${test} test_copy.c)
    aosar_retire_executable(${test})
    set_property(TARGET ${test} PROPERTY C_STANDARD 11)
    target_link_libraries(${test} PRIVATE
        ${stack} test_schm_binding aosar_host_det unity
        aosar_comm_headers aosar_comm_layouts
    )
    target_compile_definitions(${test} PRIVATE ${ARGN})
    if(test STREQUAL "com_retained_mixed")
        add_test(NAME ${test} COMMAND ${test} mixed)
    elseif(AOSAR_COM_DEV_ERROR_DETECT)
        add_test(NAME ${test}
            COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:${test}>"
                -DSUITE=invalid_retained
                -P "${CMAKE_CURRENT_SOURCE_DIR}/../../../check_stop.cmake"
        )
    else()
        add_test(NAME ${test} COMMAND ${test} com)
    endif()
endfunction()

function(check_slot direction name slot alignment)
    check_binding(com_retained_${direction}_${name} retained_com
        "TEST_${direction}_LAST={${slot}u,${alignment}u}")
endfunction()

# Exercise both TP capacities at equality with real Com initialization.
set(slots TEST_FIRST_SLOT=1u TEST_SECOND_SLOT=2u)
check_binding(com_retained_mixed mixed_com ${slots})
check_binding(com_mixed_rx_slot mixed_com ${slots} TEST_TP_RX_SLOT=2u)
check_binding(com_mixed_source mixed_com ${slots} TEST_TP_SOURCE=1u)
check_binding(com_mixed_rx_hold mixed_com ${slots} TEST_RX_HOLD)
check_binding(com_mixed_tx_hold mixed_com ${slots} TEST_TX_HOLD)
check_binding(com_mixed_tx_order mixed_com
    TEST_FIRST_SLOT=2u TEST_SECOND_SLOT=1u)

foreach(direction IN ITEMS RX TX)
    if(direction STREQUAL "RX")
        set(last 4)
    else()
        set(last 2)
    endif()
    math(EXPR previous "${last} - 1")
    math(EXPR next "${last} + 1")
    check_slot(${direction} missing 0 0)
    check_slot(${direction} duplicate ${previous} 4)
    check_slot(${direction} excess ${next} 4)
    check_slot(${direction} alignment ${last} 3)
    check_slot(${direction} borrowed 0 2)
endforeach()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    set(headers "$<TARGET_PROPERTY:retained_com,INCLUDE_DIRECTORIES>")
    add_test(NAME com_retained_config
        COMMAND "${CMAKE_COMMAND}" "-Dcompiler=${CMAKE_C_COMPILER}"
            "-Dincludes=$<JOIN:${headers},|>"
            "-Ddetect=${AOSAR_COM_DEV_ERROR_DETECT}"
            "-Dcom=${PROJECT_SOURCE_DIR}/bsw/communication/Com"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/check_config.cmake"
    )
endif()
