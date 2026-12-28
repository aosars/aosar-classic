# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

if(NOT BUILD_TESTING OR (NOT reference_ecu AND NOT AOSAR_TEST_REFERENCE_RX))
    return()
endif()

# Only the driver side calls the observer instead of CanIf directly.
set_property(SOURCE ../support/host_comm.c ../support/host_can.c
    PROPERTY COMPILE_DEFINITIONS CanIf_RxIndication=trace_canif
)

set(tx_faults fill timeout period transfer source)
function(add_rx_suite mode suffix)
    # Select one diagnostic mode independently of the production targets.
    foreach(module IN LISTS aosar_comm_modules)
        string(TOUPPER "${module}" prefix)
        set(AOSAR_${prefix}_DEV_ERROR_DETECT ${mode})
    endforeach()
    set(config rx_config_${mode})
    aosar_add_config_headers(${config})
    aosar_add_comm(rx_com_${mode} Com ${config})
    aosar_add_comm(rx_pdur_${mode} PduR ${config})
    aosar_add_comm(rx_lsdur_${mode} LSduR ${config})
    aosar_add_comm(rx_canif_${mode} CanIf ${config})

    # Redirect only the calling module so each fixture can observe dispatch.
    target_compile_definitions(rx_canif_${mode} PRIVATE
        LSduR_CanIfRxIndication=trace_lsdur
        Det_ReportRuntimeError=trace_runtime_error
    )
    target_compile_definitions(rx_lsdur_${mode} PRIVATE
        PduR_LSduRRxIndication=trace_pdur
    )
    target_compile_definitions(rx_pdur_${mode} PRIVATE
        Com_RxIndication=trace_com
    )

    set(modules
        rx_canif_${mode} rx_lsdur_${mode} rx_pdur_${mode} rx_com_${mode}
        test_schm_binding
    )
    if(reference_ecu)
        # Apply the same 1 ms tick to Com and the malformed Tx tables.
        target_compile_definitions(${config} INTERFACE
            COM_MAIN_TX_TIME_BASE_US=1000u
        )
        # Link malformed tables separately from the normal two-route fixture.
        set(targets test_invalid_config_${mode})
        foreach(fault IN LISTS tx_faults)
            list(APPEND targets test_invalid_tx_${fault}_${mode})
        endforeach()
        foreach(target IN LISTS targets)
            add_executable(${target}
                test_invalid_config.c ../support/com_tx_layout.c
            )
            target_link_libraries(${target} PRIVATE
                ${modules} AOSAR::Det aosar_comm_headers aosar_comm_layouts
                aosar_host_can
            )
        endforeach()
        target_compile_definitions(test_invalid_config_${mode} PRIVATE
            TEST_INVALID_RX_REFS=STD_ON
        )
        foreach(fault IN LISTS tx_faults)
            string(TOUPPER "${fault}" option)
            target_compile_definitions(test_invalid_tx_${fault}_${mode}
                PRIVATE TEST_INVALID_RX_REFS=STD_OFF
                    TEST_INVALID_TX_${option}=STD_ON
            )
        endforeach()
    endif()

    aosar_add_comm(rx_cansm_${mode} CanSM ${config})
    set(target test_host_rx_${mode})
    add_executable(${target}
        test_host_rx.c
        ../support/host_can.c
        ../support/host_comm.c
    )
    target_link_libraries(${target} PRIVATE
        ${modules} rx_cansm_${mode} ${rx_support}
        aosar_comm_layouts aosar_host_can
    )
    add_dependencies(${target} aosar_check_config)

    foreach(id IN ITEMS 01 02 03 04 05 06 07 07-prepare 08)
        set(name RX-${id}${suffix})
        add_test(NAME ${name} COMMAND ${target} RX-${id})
        set_tests_properties(${name} PROPERTIES LABELS "host_rx;det_${mode}")
    endforeach()
endfunction()

add_rx_suite(off "")
add_rx_suite(on "-det")
if(reference_ecu)
    add_test(NAME rx_invalid_config
        COMMAND ${CMAKE_COMMAND} -DSUITE=invalid_config
                "-DPROGRAM=$<TARGET_FILE:test_invalid_config_on>"
                "-DDETECT_OFF=$<TARGET_FILE:test_invalid_config_off>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/../check_stop.cmake"
    )
    foreach(fault IN LISTS tx_faults)
        add_test(NAME tx_invalid_${fault}
            COMMAND ${CMAKE_COMMAND} -DSUITE=invalid_tx
                    "-DPROGRAM=$<TARGET_FILE:test_invalid_tx_${fault}_on>"
                    "-DDETECT_OFF=$<TARGET_FILE:test_invalid_tx_${fault}_off>"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/../check_stop.cmake"
        )
    endforeach()
endif()
add_test(NAME RX-05-08-errors
    COMMAND ${CMAKE_COMMAND} -DSUITE=host_rx
            "-DPROGRAM=$<TARGET_FILE:test_host_rx_on>"
            "-DDETECT_OFF=$<TARGET_FILE:test_host_rx_off>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/../check_stop.cmake"
)
set_tests_properties(RX-05-08-errors PROPERTIES LABELS host_rx)
