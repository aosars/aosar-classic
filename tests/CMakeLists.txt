# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Visit both directories to refresh CTest indexes after a preset change.
if(NOT BUILD_TESTING)
    add_subdirectory(acceptance)
    return()
endif()

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    add_custom_target(host-coverage
        COMMAND bash tests/coverage.sh "${PROJECT_BINARY_DIR}"
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        USES_TERMINAL VERBATIM
    )
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(unity_src "${CMAKE_CURRENT_SOURCE_DIR}/vendor/cmock/vendor/unity/src")
if(NOT EXISTS "${unity_src}/unity.c")
    message(FATAL_ERROR
        "Initialize test dependencies with "
        "git submodule update --init --recursive"
    )
endif()

add_library(unity STATIC "${unity_src}/unity.c")
target_include_directories(unity SYSTEM PUBLIC "${unity_src}")

# Keep project warnings local to the handwritten targets.
if(MSVC)
    add_compile_options(/W4 /WX)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

add_library(check_interfaces OBJECT
    foundation_types.c communication_interfaces.c
)
target_link_libraries(check_interfaces PRIVATE
    ${comm_targets} AOSAR::Det AOSAR::SchM
    aosar_host_can aosar_comm_layouts
)

# Include each public header first so missing dependencies remain visible.
# Keep the declaration in clangd's preamble even for macro-only headers.
set(header_dir "${CMAKE_CURRENT_BINARY_DIR}/headers")
file(GENERATE OUTPUT "${header_dir}/header_check.h"
    CONTENT "typedef int header_check;\n"
)
add_library(check_public_headers OBJECT public_macros.c)
if(TARGET AOSAR::CanTp)
    target_compile_definitions(check_interfaces PRIVATE TEST_CANTP)
    target_compile_definitions(check_public_headers PRIVATE TEST_CANTP)
endif()
foreach(module IN ITEMS AOSAR::Types AOSAR::ConfigHeaders
                        AOSAR::Det AOSAR::SchM aosar_host_can
                        AOSAR::Host
                        ${comm_targets})
    target_link_libraries(check_public_headers PRIVATE ${module})
    get_target_property(headers ${module} HEADER_SET)
    foreach(header IN LISTS headers)
        get_filename_component(name "${header}" NAME)
        set(source "${header_dir}/${name}.c")
        file(GENERATE OUTPUT "${source}" CONTENT
            "#include <${name}>\n#include \"header_check.h\"\n"
        )
        target_sources(check_public_headers PRIVATE "${source}")
    endforeach()
endforeach()

add_library(aosar_host_det STATIC support/host_det.c)
target_include_directories(aosar_host_det PUBLIC support)
target_link_libraries(aosar_host_det PUBLIC AOSAR::Det)

add_library(test_schm_binding STATIC support/host_schm.c)
target_include_directories(test_schm_binding PUBLIC support)
target_link_libraries(test_schm_binding PUBLIC AOSAR::SchM)

# Strict C99 callers exercise the C11 libraries. MSVC has no C99 mode.
if(NOT MSVC)
    set_property(TARGET check_public_headers PROPERTY C_STANDARD 99)
endif()

function(add_host_test target name source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE ${ARGN})
    if(NOT MSVC)
        set_property(TARGET ${target} PROPERTY C_STANDARD 99)
    endif()
    add_test(NAME ${name} COMMAND ${target})
endfunction()

function(add_stop_test module target)
    if(NOT module STREQUAL "det")
        string(TOUPPER "${module}" prefix)
        if(NOT AOSAR_${prefix}_DEV_ERROR_DETECT)
            return()
        endif()
        target_compile_definitions(${target} PRIVATE TEST_DEV_ERROR_DETECT)
    endif()
    set(suite ${module})
    if(ARGC GREATER 2)
        set(suite ${ARGV2})
    endif()
    add_test(NAME ${suite}_development_stop
        COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:${target}>"
                "-DSUITE=${suite}"
                -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_stop.cmake"
    )
endfunction()

add_host_test(test_det det_runtime unit/Det/test_det.c aosar_host_det unity)
add_host_test(test_schm schm_com_areas unit/SchM/test_schm.c
    test_schm_binding unity
)
add_stop_test(det test_det)

function(add_controller_test target name source)
    add_host_test(${target} ${name} ${source}
        AOSAR::Host aosar_comm_layouts unity
    )
    target_sources(${target} PRIVATE support/host_comm.c support/host_can.c)
    target_include_directories(${target} PRIVATE support)
endfunction()

add_controller_test(test_config_rx configured_routes
    integration/test_config_rx.c
)

target_link_libraries(test_config_rx PRIVATE aosar_host_det)
add_stop_test(can test_config_rx can_state)

# Expected counts come from the outer test, independent of the ECU headers.
if(DEFINED AOSAR_TEST_NORMAL_RX AND DEFINED AOSAR_TEST_NORMAL_TX)
    add_controller_test(test_tp_routes tp_routes
        integration/routes/test_routes.c
    )
    target_compile_definitions(test_tp_routes PRIVATE
        TEST_NORMAL_RX=${AOSAR_TEST_NORMAL_RX}u
        TEST_NORMAL_TX=${AOSAR_TEST_NORMAL_TX}u
    )
    if(AOSAR_TEST_NORMAL_RX EQUAL 0)
        target_link_libraries(test_tp_routes PRIVATE aosar_host_det)
        add_stop_test(pdur test_tp_routes pdur_no_normal_rx)
    endif()
endif()

# A profile can remove a table without changing the compiler flags.
# Use the same header stamps as the libraries even when the compiler
# reports no dependencies or a generated header keeps its timestamp.
if(CMAKE_GENERATOR MATCHES "Ninja")
    foreach(target IN ITEMS check_interfaces check_public_headers
                            test_config_rx test_tp_routes)
        if(TARGET ${target})
            aosar_track_ecu_inputs(${target})
        endif()
    endforeach()
endif()

# External ECUs can explicitly implement the fixed RX-01..08 contract.
option(AOSAR_TEST_REFERENCE_RX "Run the reference receive contract" OFF)
set(rx_support aosar_host_config aosar_host_det unity)
file(REAL_PATH "${PROJECT_SOURCE_DIR}/config" config_root)
if(WIN32)
    # REAL_PATH preserves the caller's spelling on Windows.
    string(TOLOWER "${config_root}" config_root)
    string(TOLOWER "${ecu_dir}" ecu_dir)
endif()

# Both bundled ECUs reserve the two channels used by the TP fixtures.
if(ecu_dir STREQUAL "${config_root}/host" OR
   ecu_dir STREQUAL "${config_root}/host-three")
    add_library(test_cantp_check STATIC ../config/check_cantp.c)
    aosar_configure_c11(test_cantp_check)
    target_include_directories(test_cantp_check PUBLIC ../config)
    target_link_libraries(test_cantp_check PRIVATE
        AOSAR::ConfigHeaders aosar_comm_layouts
    )
    add_host_test(test_cantp_config cantp_config unit/CanTp/test_config.c
        test_cantp_check aosar_comm_layouts unity
    )

    add_host_test(test_cantp cantp_lifecycle unit/CanTp/test_lifecycle.c
        AOSAR::CanTp aosar_comm_layouts test_cantp_check aosar_host_det unity
    )
    target_include_directories(test_cantp PRIVATE
        ../bsw/communication/CanTp/src
    )
    add_stop_test(cantp test_cantp)

    # Compile the checker and module with the same Classic-only ECU switch.
    add_executable(test_cantp_classic unit/CanTp/test_classic.c
        ../config/check_cantp.c ../bsw/communication/CanTp/src/CanTp.c
        ../bsw/communication/CanTp/src/CanTp_Main.c
    )
    aosar_configure_c11(test_cantp_classic)
    target_include_directories(test_cantp_classic PRIVATE ../config)
    target_compile_options(test_cantp_classic PRIVATE
        -DCANTP_MAIN_FUNCTION_PERIOD_US=500u
        -UCANTP_FLEXIBLE_DATA_RATE_SUPPORT
        -DCANTP_FLEXIBLE_DATA_RATE_SUPPORT=STD_OFF
        -UCANTP_CHANGE_PARAMETER_API -DCANTP_CHANGE_PARAMETER_API=STD_ON
        -UCANTP_READ_PARAMETER_API -DCANTP_READ_PARAMETER_API=STD_ON
    )
    target_link_libraries(test_cantp_classic PRIVATE
        AOSAR::ConfigHeaders aosar_comm_layouts AOSAR::SchM aosar_memmap
        aosar_host_det unity
    )
    add_test(NAME cantp_classic COMMAND test_cantp_classic)

    # TP-41. Simulate tables on each host's public include path. The
    # positive control checks the ECU declaration and header isolation.
    if(MSVC)
        set(public_syntax /Zs /std:c11)
        set(syntax /Zs /std:c11)
    else()
        set(public_syntax -fsyntax-only -std=c99 -pedantic-errors)
        set(syntax -fsyntax-only -std=c11)
    endif()
    set(paths "$<TARGET_PROPERTY:check_public_headers,INCLUDE_DIRECTORIES>")
    set(defs "$<TARGET_PROPERTY:check_public_headers,COMPILE_DEFINITIONS>")
    foreach(probe IN ITEMS init layout channel runtime)
        string(TOUPPER "${probe}" key)
        add_test(NAME cantp_public_${probe}
            COMMAND "${CMAKE_C_COMPILER}" ${public_syntax}
                "-I$<JOIN:${paths},;-I>" "-D$<JOIN:${defs},;-D>"
                -DAOSAR_CANTP_TABLES
                -DTEST_CANTP_${key}
                "${CMAKE_CURRENT_SOURCE_DIR}/unit/CanTp/public.c"
            COMMAND_EXPAND_LISTS
        )
        if(NOT probe STREQUAL "init")
            set_tests_properties(cantp_public_${probe} PROPERTIES
                WILL_FAIL TRUE
            )
        endif()
    endforeach()

    # ADR-30. Reserve IF and NM before assigning the TP suffix.
    # The alternate ECU has 10 Rx IF, 4 Tx IF and 2 NM routes.
    if(ecu_dir STREQUAL "${config_root}/host")
        set(rx_slots 65534)
        set(tx_slots 65534)
    else()
        set(rx_slots 65524)
        set(tx_slots 65530)
    endif()
    set(paths "$<TARGET_PROPERTY:aosar_host_config,INCLUDE_DIRECTORIES>")
    set(defs "$<TARGET_PROPERTY:aosar_host_config,COMPILE_DEFINITIONS>")
    foreach(direction IN ITEMS rx tx)
        string(TOUPPER "${direction}" key)
        set(limit ${${direction}_slots})
        math(EXPR excess "${limit} + 1")
        foreach(count IN ITEMS ${limit} ${excess})
            set(probe cantp_check_${direction}_suffix_${count})
            # Match the artificial suffix so only the handle limit is tested.
            math(EXPR total "65536 - ${limit} + ${count}")
            file(READ "${ecu_dir}/include/CanIf_Cfg.h" config)
            string(REGEX REPLACE "(#define CANIF_${key}_PDU_COUNT) +[0-9]+u"
                "\\1 ${total}u" config "${config}")
            set(probe_dir "${header_dir}/${probe}")
            file(CONFIGURE OUTPUT "${probe_dir}/CanIf_Cfg.h"
                CONTENT "@config@" @ONLY)
            add_test(NAME ${probe}
                COMMAND "${CMAKE_C_COMPILER}" ${syntax}
                    "-I${probe_dir}" "-I$<JOIN:${paths},;-I>"
                    "-D$<JOIN:${defs},;-D>" -DAOSAR_CANTP_TABLES
                    "-DLSDUR_TP_${key}_ROUTE_COUNT=${count}u"
                    "${PROJECT_SOURCE_DIR}/config/check_metadata.c"
                COMMAND_EXPAND_LISTS
            )
            if(count GREATER limit)
                set_tests_properties(${probe} PROPERTIES WILL_FAIL TRUE)
            endif()
        endforeach()
    endforeach()
endif()

if(ecu_dir STREQUAL "${config_root}/host")
    set(reference_ecu TRUE)
    if(CMAKE_GENERATOR MATCHES "Ninja" AND NOT AOSAR_COM_DEV_ERROR_DETECT)
        foreach(script IN ITEMS ecu tp_routes com_callbacks com_dem comm dem
                dem_status dem_policy dem_memory dem_entries dem_occurrence
                dem_freeze dem_external)
            set(work "${CMAKE_BINARY_DIR}/ext-${script}")
            file(MAKE_DIRECTORY "${work}")
            add_test(NAME external_${script}
                COMMAND "${CMAKE_COMMAND}" "-Droot=${PROJECT_SOURCE_DIR}"
                    "-Dcompiler=${CMAKE_C_COMPILER}"
                    "-Dmsvc=${MSVC}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/integration/${script}.cmake"
                WORKING_DIRECTORY "${work}"
            )
            if(MSVC)
                # Run the ECUs in parallel, with one writer per compiler PDB.
                set_tests_properties(external_${script} PROPERTIES
                    ENVIRONMENT "CMAKE_BUILD_PARALLEL_LEVEL=1")
            endif()
        endforeach()
        if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
            # Make a missing CFLAGS baseline visible in the object comparison.
            set_tests_properties(external_tp_routes PROPERTIES
                ENVIRONMENT_MODIFICATION
                    "CFLAGS=string_append: -fdata-sections")
        endif()
    endif()
    add_subdirectory(integration/cantp)
    add_subdirectory(integration/networks)
    add_subdirectory(integration/comm)
    # Retained IF buffers belong to an independent peer, never to the
    # Classical CAN or CAN FD routes (SWS_CANIF_CONSTR_00017).
    foreach(name IN ITEMS retained retained_retry mixed)
        aosar_add_config_headers(${name}_headers)
        target_include_directories(${name}_headers INTERFACE
            unit/Com/retained support/dem
        )
        if(name STREQUAL "mixed")
            target_compile_definitions(mixed_headers INTERFACE TEST_MIXED)
            aosar_add_comm(mixed_com Com mixed_headers)
            continue()
        endif()
        if(name STREQUAL "retained_retry")
            target_compile_definitions(${name}_headers INTERFACE
                COM_RETRY_FAILED_TRANSMIT_REQUESTS=STD_ON
            )
        endif()
        aosar_add_comm(${name}_com Com ${name}_headers)
        add_host_test(test_com_${name} com_${name} unit/Com/retained/test_copy.c
            ${name}_com test_schm_binding aosar_host_det unity
            aosar_comm_headers aosar_comm_layouts
        )
        set_property(TARGET test_com_${name} PROPERTY C_STANDARD 11)
    endforeach()

    add_subdirectory(unit/Com/retained)

    # Exercise TP without adding a transport route to the CAN hosts.
    aosar_add_config_headers(tp_headers)
    target_include_directories(tp_headers INTERFACE unit/Com/tp)
    aosar_add_comm(tp_com Com tp_headers)
    aosar_add_comm(tp_pdur PduR tp_headers)
    add_host_test(test_com_tp com_tp_rx unit/Com/test_com_tp.c
        tp_com tp_pdur test_schm_binding aosar_host_det unity
        aosar_comm_headers
        aosar_comm_layouts
    )
    target_link_libraries(test_com_tp PRIVATE test_cantp_check)
    add_stop_test(com test_com_tp com_tp)
    add_stop_test(pdur test_com_tp pdur_tp_rx)
    foreach(name IN ITEMS tp_tx tp_tx_no_retry)
        aosar_add_config_headers(${name}_headers)
        target_include_directories(${name}_headers INTERFACE
            unit/Com/tptx support/dem
        )
        if(name STREQUAL "tp_tx_no_retry")
            target_compile_definitions(${name}_headers INTERFACE
                COM_RETRY_FAILED_TRANSMIT_REQUESTS=STD_OFF
                AOSAR_TEST_FULL_TIMEOUT_TABLE
            )
        endif()
        aosar_add_comm(${name}_com Com ${name}_headers)
        aosar_add_comm(${name}_pdur PduR ${name}_headers)
        add_host_test(test_com_${name} com_${name} unit/Com/tptx/test_tp_tx.c
            ${name}_com ${name}_pdur test_schm_binding aosar_host_det unity
            aosar_comm_headers aosar_comm_layouts
        )
        target_link_libraries(test_com_${name} PRIVATE test_cantp_check)
        add_host_test(test_com_${name}_deadline com_${name}_deadline
            unit/Com/tptx/test_tp_deadline.c
            ${name}_headers aosar_comm_layouts unity
        )
        # The missing ACK function must also fail with no timeout table.
        target_compile_definitions(test_com_${name}_deadline PRIVATE
            COM_TX_TIMEOUT_CALLBACK_COUNT=0u
        )
    endforeach()
    add_stop_test(com test_com_tp_tx com_tp_tx)
    add_stop_test(com test_com_tp_tx_no_retry com_tp_tx_no_retry)
    add_stop_test(pdur test_com_tp_tx pdur_tp_tx)

    # Exercise the real constant tables without expanding the shipped ECUs.
    function(add_com_event_test name count tail)
        set(table "${CMAKE_CURRENT_BINARY_DIR}/${name}.c")
        set(script "${CMAKE_CURRENT_SOURCE_DIR}/unit/Com/events.cmake")
        add_custom_command(OUTPUT "${table}"
            COMMAND "${CMAKE_COMMAND}" "-Doutput=${table}" -Dcount=${count}
                -Dtail=${tail} -P "${script}"
            DEPENDS "${script}" com_event_ids.cmake
            VERBATIM
        )
        add_executable(test_${name} unit/Com/test_events.c "${table}")
        target_link_libraries(test_${name} PRIVATE
            tp_tx_headers aosar_comm_layouts unity
        )
        target_compile_definitions(test_${name} PRIVATE
            COM_TIMEOUT_EVENT_COUNT=${count}u
        )
        add_test(NAME ${name} COMMAND test_${name})
    endfunction()
    add_com_event_test(com_events_1 1 32768)
    add_com_event_test(com_events_32768 32768 65535)
    add_com_event_test(com_events_65535 65535 65535)
    add_com_event_test(com_events_invalid_last 65535 65536)
    target_compile_definitions(test_com_events_invalid_last PRIVATE
        TEST_INVALID_LAST_EVENT
    )

    # ADR-28. Reuse the five Tx routes without allocating a full Com peer.
    aosar_add_comm(tp_ids_pdur PduR tp_tx_headers)
    target_compile_definitions(tp_ids_pdur PUBLIC CANTP_TX_NSDU_COUNT=65536u)
    foreach(name IN ITEMS pdur_sparse pdur_duplicate)
        add_executable(test_${name} unit/Com/tptx/test_pdur_ids.c)
        target_link_libraries(test_${name} PRIVATE tp_ids_pdur aosar_host_det
            aosar_comm_headers aosar_comm_layouts
        )
    endforeach()
    target_compile_definitions(test_pdur_duplicate PRIVATE TEST_DUPLICATE_TP)
    add_test(NAME pdur_sparse COMMAND test_pdur_sparse)
    if(AOSAR_PDUR_DEV_ERROR_DETECT)
        add_stop_test(pdur test_pdur_duplicate pdur_duplicate)
    else()
        add_test(NAME pdur_duplicate COMMAND test_pdur_duplicate)
    endif()

    add_host_test(test_com com_services unit/Com/test_com.c
        AOSAR::Com aosar_comm_headers test_schm_binding ${rx_support}
    )
    add_host_test(test_com_layout com_layout unit/Com/test_com_layout.c
        tx_com aosar_comm_layouts aosar_comm_headers
        test_schm_binding AOSAR::Det unity
    )
    target_sources(test_com_layout PRIVATE support/com_tx_layout.c)
    target_include_directories(test_com_layout PRIVATE
        ../bsw/communication/Com/src
    )
    add_host_test(test_com_frame_tx com_frame_tx unit/Com/test_frame_tx.c
        AOSAR::ConfigHeaders aosar_comm_headers aosar_comm_layouts unity
    )
    target_sources(test_com_frame_tx PRIVATE support/com_tx_layout.c)
    target_compile_definitions(test_com_frame_tx PRIVATE
        COM_META_DATA_SUPPORT=STD_ON COM_RX_METADATA_COUNT=1u
        COM_RX_TP_COUNT=1u COM_RX_TP_BYTES=8u COM_RX_TP_MAX_LENGTH=8u
        COM_TX_METADATA_COUNT=1u
    )
    add_host_test(test_lsdur lsdur_forward unit/LSduR/test_lsdur.c
        AOSAR::LSduR aosar_comm_headers ${rx_support}
    )
    add_host_test(test_canif canif_services unit/CanIf/test_canif.c
        AOSAR::CanIf aosar_comm_headers ${rx_support}
    )
    add_stop_test(com test_com)
    add_stop_test(lsdur test_lsdur)
    add_stop_test(canif test_canif)

    set(com_support AOSAR::Com test_schm_binding ${rx_support})
    add_host_test(test_pdur_com pdur_com_services integration/test_pdur_com.c
        AOSAR::PduR aosar_comm_headers ${com_support}
    )
    add_stop_test(pdur test_pdur_com)
    add_host_test(test_lsdur_pdur_com lsdur_pdur_com_receive
        integration/test_lsdur_pdur_com.c
        AOSAR::LSduR AOSAR::PduR ${com_support}
    )
    add_host_test(test_canif_com canif_com_receive integration/test_canif_com.c
        ${comm_targets} aosar_host_can test_schm_binding ${rx_support}
    )
    add_stop_test(cansm test_canif_com)

    # Two controllers with independent indications on a single network.
    aosar_add_comm(test_cansm_stack CanSM AOSAR::ConfigHeaders)
    target_include_directories(test_cansm_stack BEFORE PUBLIC
        unit/CanSM support/dem
    )
    add_host_test(test_cansm_wait can_mode_retries unit/CanSM/test_wait.c
        test_cansm_stack aosar_comm_headers aosar_host_det unity
        aosar_comm_layouts
    )
elseif(ecu_dir STREQUAL "${config_root}/host-three")
    target_compile_definitions(test_config_rx PRIVATE TEST_HOST_THREE)
    add_controller_test(test_nm network_management integration/test_nm.c)
    target_link_libraries(test_nm PRIVATE aosar_host_det)
    set(receiver_sources consumer/receiver.c consumer/bindings.c
        support/host_pn.c)
    add_host_test(test_three_routes three_routes consumer/main.c AOSAR::Host)
    target_sources(test_three_routes PRIVATE ${receiver_sources})

    # Each binding must work alone without either optional ECU header.
    function(add_single_binding name switch)
        set(v single_${name})
        add_library(${v}_headers INTERFACE)
        target_link_libraries(${v}_headers INTERFACE AOSAR::ConfigHeaders)
        target_compile_definitions(${v}_headers INTERFACE
            AOSAR_${switch}=STD_ON)
        aosar_add_config_tables(${v}_tables ${v}_headers ${v}_check_config)
        aosar_add_comm(${v}_com Com ${v}_headers)
        add_host_test(test_${v} three_routes_${name} consumer/main.c
            ${v}_tables)
        target_sources(test_${v} PRIVATE ${receiver_sources})
        aosar_link_host_modules(test_${v} PRIVATE ${v}_com)
        target_link_libraries(test_${v} PRIVATE AOSAR::Det aosar_host_schm)
        add_dependencies(test_${v} ${v}_check_config)
    endfunction()
    add_single_binding(rx_ack HOST_RX_ACK)
    add_single_binding(rx_inv HOST_RX_INV)
    add_single_binding(rx_timeout HOST_RX_NOTIFICATIONS)
    add_single_binding(tx_ack HOST_TX_ACK)
    add_single_binding(tx_timeout HOST_TX_NOTIFICATIONS)
    add_single_binding(rx_callout TEST_RX_CALLOUT)
    add_single_binding(tx_callout TEST_TX_CALLOUT)
endif()

if(reference_ecu OR ecu_dir STREQUAL "${config_root}/host-three")
    add_host_test(test_cansm can_network_modes acceptance/test_cansm.c
        AOSAR::Host unity
    )
    target_sources(test_cansm PRIVATE support/host_pn.c)
    # Enable application callbacks on the selected ECU's actual tables.
    add_library(tx_headers INTERFACE)
    target_link_libraries(tx_headers INTERFACE AOSAR::ConfigHeaders)
    # This is STD_ON, but comparing only the last operand would disable it.
    target_compile_options(tx_headers INTERFACE
        -UAOSAR_HOST_TX_NOTIFICATIONS
        "-DAOSAR_HOST_TX_NOTIFICATIONS=1u && 2u"
    )
    target_link_libraries(check_interfaces PRIVATE tx_headers)
    aosar_add_config_tables(tx_tables tx_headers tx_check_config)
    aosar_add_comm(tx_com Com tx_headers)
    function(add_com_callback_test source name variant)
        set(target ${source})
        if(ARGC GREATER 3)
            set(target ${ARGV3})
        endif()
        add_host_test(${target} ${name} acceptance/${source}.c
            test_schm_binding AOSAR::Det ${variant}_tables
            aosar_comm_layouts unity
        )
        aosar_link_host_modules(${target} PRIVATE ${variant}_com)
        add_dependencies(${target} ${variant}_check_config)
        target_sources(${target} PRIVATE support/host_comm.c support/host_can.c)
    endfunction()
    add_com_callback_test(test_com_timeout TX-08 tx)
    if(NOT reference_ecu)
        target_compile_definitions(check_interfaces PRIVATE
            AOSAR_HOST_TX_ACK=STD_ON
        )
        # Bind success and stop callbacks in group and N-Times tests.
        add_library(group_headers INTERFACE)
        target_link_libraries(group_headers INTERFACE tx_headers)
        target_compile_definitions(group_headers INTERFACE
            "AOSAR_TEST_TX_STOP=1u && 2u"
            AOSAR_HOST_TX_ACK=STD_ON
        )
        aosar_add_config_tables(group_tables group_headers group_check_config)
        target_sources(group_check_config PRIVATE support/check_tx_stop.c)
        aosar_add_comm(group_com Com group_headers)
        add_com_callback_test(test_com_groups com_groups group)
        target_sources(test_com_groups PRIVATE support/tx_ack.c)
        target_link_libraries(test_com_groups PRIVATE aosar_host_det)

        add_library(mode_headers INTERFACE)
        target_link_libraries(mode_headers INTERFACE tx_headers)
        target_compile_definitions(mode_headers INTERFACE
            "AOSAR_HOST_TX_MODES=1u && 2u"
        )
        aosar_add_config_tables(mode_tables mode_headers mode_check_config)
        aosar_add_comm(mode_com Com mode_headers)
        add_com_callback_test(test_com_tx_modes com_tx_modes mode)

        function(add_com_timing_test profile cyclic retry)
            string(TOUPPER "${profile}" option)
            set(enabled "1u && 2u")
            if(profile MATCHES "^(trigger|mdt)$")
                # The C assertion needs an unsigned switch. Missing outer
                # parentheses still break comparisons with STD_OFF.
                set(enabled "(1u == 1u) ? 1u : 0u")
            endif()
            set(v ${profile}_cyclic_${cyclic})
            add_library(${v}_headers INTERFACE)
            target_link_libraries(${v}_headers INTERFACE tx_headers)
            target_compile_options(${v}_headers INTERFACE
                "-DAOSAR_HOST_TX_${option}=${enabled}"
                -UCOM_RETRY_FAILED_TRANSMIT_REQUESTS
                -DCOM_RETRY_FAILED_TRANSMIT_REQUESTS=STD_${retry}
                -UCOM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION
                -DCOM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION=STD_${cyclic}
            )
            aosar_add_config_tables(
                ${v}_tables ${v}_headers ${v}_check_config
            )
            aosar_add_comm(${v}_com Com ${v}_headers)
            if(profile STREQUAL "n_times")
                target_compile_definitions(${v}_headers INTERFACE
                    AOSAR_TEST_TX_STOP=STD_ON
                )
                target_sources(${v}_check_config PRIVATE
                    support/check_tx_stop.c
                )
            elseif(profile MATCHES "^(trigger|mdt|retry)$")
                target_compile_definitions(${v}_headers INTERFACE
                    AOSAR_TEST_TX_CALLOUT=STD_ON
                )
            endif()
            if(profile STREQUAL "retry")
                target_compile_definitions(${v}_headers INTERFACE
                    COM_TX_TIMEOUT_DEM=STD_ON
                    AOSAR_TEST_DEM_CFG
                )
                target_include_directories(${v}_headers INTERFACE support/dem)
            endif()
            if(profile STREQUAL "trigger")
                target_compile_definitions(${v}_headers INTERFACE
                    AOSAR_TEST_RX_CALLOUT=STD_${cyclic}
                )
                # Exercise both DET outcomes for pull and metadata services.
                target_compile_options(${v}_headers INTERFACE
                    -UCOM_DEV_ERROR_DETECT
                    -DCOM_DEV_ERROR_DETECT=STD_${cyclic}
                )
                target_compile_definitions(${v}_com PRIVATE
                    PduR_ComTransmit=trace_trigger_transmit
                    Com_TxConfirmation=confirm_trigger_transmit
                )
            elseif(retry)
                target_compile_definitions(${v}_com PRIVATE
                    PduR_ComTransmit=trace_retry_transmit
                )
            endif()
            add_com_callback_test(
                test_com_${profile} com_${v} ${v} test_com_${v}
            )
            if(profile MATCHES "^(n_times|retry|trigger)$")
                target_compile_definitions(${v}_headers INTERFACE
                    AOSAR_HOST_TX_ACK=STD_ON
                )
                target_sources(test_com_${v} PRIVATE support/tx_ack.c)
            endif()
        endfunction()
        foreach(cyclic IN ITEMS ON OFF)
            add_com_timing_test(mdt ${cyclic} OFF)
            add_com_timing_test(n_times ${cyclic} OFF)
            add_com_timing_test(retry ${cyclic} ON)
        endforeach()
        # Retry must retain explicit MDT even with cyclic MDT disabled.
        add_com_timing_test(trigger OFF ON)
        add_com_timing_test(trigger ON OFF)
        # Use the trigger schedule with pull provision and an 8-byte Command.
        add_library(pull_headers INTERFACE)
        target_link_libraries(pull_headers INTERFACE trigger_cyclic_OFF_headers)
        target_compile_definitions(pull_headers INTERFACE
            AOSAR_TEST_PULL=STD_ON
        )
        aosar_add_config_tables(pull_tables pull_headers pull_check_config)
        aosar_add_comm(pull_com Com pull_headers)
        target_compile_definitions(pull_com PRIVATE
            Com_TxConfirmation=confirm_pull
            PduR_ComTransmit=trace_pull
        )
        add_com_callback_test(test_com_pull routed_pulls pull)
        target_sources(test_com_pull PRIVATE support/tx_ack.c)
        target_link_libraries(test_com_pull PRIVATE aosar_host_det)
        add_test(NAME pull_diagnostics
            COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:test_com_pull>"
                -DSUITE=route
                "-DCANIF_DET=${AOSAR_CANIF_DEV_ERROR_DETECT}"
                "-DLSDUR_DET=${AOSAR_LSDUR_DEV_ERROR_DETECT}"
                "-DPDUR_DET=${AOSAR_PDUR_DEV_ERROR_DETECT}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/check_stop.cmake"
        )

        set_tests_properties(pull_diagnostics PROPERTIES
            SKIP_REGULAR_EXPRESSION "Routed pulls disabled"
        )

        # Offset the caller's byte array from a known C11 alignment.
        set_property(TARGET test_com_trigger_cyclic_ON
            test_com_trigger_cyclic_OFF PROPERTY C_STANDARD 11
        )
        target_link_libraries(trigger_cyclic_ON_com PRIVATE AOSAR::Det)
        target_compile_definitions(test_com_trigger_cyclic_ON PRIVATE
            TEST_DEV_ERROR_DETECT
        )
        foreach(suite IN ITEMS pull metadata)
            add_test(NAME com_${suite}_development_stop
                COMMAND ${CMAKE_COMMAND}
                    "-DPROGRAM=$<TARGET_FILE:test_com_trigger_cyclic_ON>"
                    -DSUITE=${suite}
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/check_stop.cmake"
            )
        endforeach()

        add_test(NAME com_service_diagnostics
            COMMAND ${CMAKE_COMMAND}
                "-DPROGRAM=$<TARGET_FILE:test_com_trigger_cyclic_ON>"
                "-DDETECT_OFF=$<TARGET_FILE:test_com_trigger_cyclic_OFF>"
                -DSUITE=services
                -P "${CMAKE_CURRENT_SOURCE_DIR}/check_stop.cmake"
        )
        set_tests_properties(com_metadata_development_stop PROPERTIES
            SKIP_REGULAR_EXPRESSION "Metadata service disabled"
        )

        add_library(dm_headers INTERFACE)
        target_link_libraries(dm_headers INTERFACE AOSAR::ConfigHeaders)
        target_compile_definitions(dm_headers INTERFACE
            AOSAR_TEST_RX_METADATA=STD_ON
            AOSAR_TEST_TX_CALLOUT=STD_ON
            AOSAR_TEST_RX_CALLOUT=STD_ON
            COM_RX_FILTER=STD_ON
            "AOSAR_HOST_RX_ACK=1u && 2u"
            "AOSAR_HOST_RX_INV=1u && 2u"
            "AOSAR_HOST_RX_NOTIFICATIONS=1u && 2u"
            COM_RX_TIMEOUT_DEM=STD_ON
            AOSAR_TEST_DEM_CFG
        )
        target_include_directories(dm_headers INTERFACE support/dem)
        aosar_add_config_tables(dm_tables dm_headers dm_check_config)
        aosar_add_comm(dm_com Com dm_headers)
        add_com_callback_test(test_com_rx_timeout com_rx_timeout dm)
        # Both fixtures validate private C11 layouts with static assertions.
        set_property(TARGET test_nm test_com_rx_timeout PROPERTY C_STANDARD 11)
    endif()
    add_controller_test(test_com_can_tx com_can_transmit
        integration/test_com_can_tx.c
    )
    add_controller_test(test_pdur_can_tx pdur_can_transmit
        integration/test_pdur_can_tx.c
    )
    target_link_libraries(test_pdur_can_tx PRIVATE aosar_host_det)
    if(NOT reference_ecu AND AOSAR_CAN_DEV_ERROR_DETECT)
        add_stop_test(can test_pdur_can_tx can_pull)
        set_tests_properties(can_pull_development_stop PROPERTIES
            SKIP_REGULAR_EXPRESSION "Routed pulls disabled"
        )
    endif()
    add_controller_test(test_host_can_tx host_can_write
        integration/test_host_can_tx.c
    )
    if(reference_ecu)
        target_link_libraries(test_host_can_tx PRIVATE aosar_host_det)
        add_stop_test(can test_host_can_tx)
    endif()
    # Observe only driver completions, even when NM pulls in CanIf_Tx.c.
    target_sources(test_host_can_tx PRIVATE
        ../adapters/host/host_can_complete.c
    )
    target_compile_definitions(test_host_can_tx PRIVATE
        CanIf_TxConfirmation=observe_driver_confirmation
    )
endif()

add_subdirectory(acceptance)
