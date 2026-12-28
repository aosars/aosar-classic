# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

set(stack "${PROJECT_SOURCE_DIR}/bsw/communication")
set(host "${PROJECT_SOURCE_DIR}/adapters/host")
set(cantp_sources
    "${stack}/CanTp/src/CanTp.c"
    "${stack}/CanTp/src/CanTp_Main.c"
    "${stack}/CanTp/src/CanTp_Rx.c"
    "${stack}/CanTp/src/CanTp_Tx.c"
)
# Use identical lower layers for the controlled peer and the Com ECU.
function(add_frame_headers headers routes capacity frames)
    aosar_add_config_headers(${headers})
    target_include_directories(${headers} INTERFACE
        ${ARGN} "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_compile_definitions(${headers} INTERFACE
        AOSAR_CANTP_TABLES
        CANTP_RX_NSDU_COUNT=${capacity} CANTP_TX_NSDU_COUNT=${capacity}
        PDUR_TP_RX_ROUTE_COUNT=${routes} PDUR_TP_TX_ROUTE_COUNT=${routes}
        LSDUR_TP_RX_ROUTE_COUNT=${frames} LSDUR_TP_TX_ROUTE_COUNT=${frames}
        LSDUR_META_DATA_SUPPORT=STD_ON PDUR_META_DATA_SUPPORT=STD_ON
    )
endfunction()

function(add_frame_stack target headers routes capacity)
    add_frame_headers(${headers} ${routes} ${capacity} ${routes} ${ARGN})
    add_library(${target} STATIC
        "${host}/host_can_tx.c" "${host}/host_can_complete.c"
    )
    foreach(module IN ITEMS CanIf LSduR PduR)
        target_sources(${target} PRIVATE
            "${stack}/${module}/src/${module}.c"
            "${stack}/${module}/src/${module}_Tx.c"
        )
    endforeach()
    aosar_configure_c11(${target})
    target_link_libraries(${target} PUBLIC ${headers} aosar_comm_headers
        aosar_comm_layouts AOSAR::SchM AOSAR::Det PRIVATE aosar_memmap
    )
endfunction()

add_frame_stack(frame_stack frame_headers 2u 4u)
# The burst test can drain eight replies in one 2 ms N_Br at 250 us.
target_compile_definitions(frame_headers INTERFACE
    AOSAR_CANTP_OVFLW_QUEUE_DEPTH=8u
)
# ADR-28. Five callbacks, with the last N-SDU at the 16-bit limit.
add_frame_stack(tp_stack stack_headers 5u 65536u
    "${CMAKE_CURRENT_SOURCE_DIR}/stack"
    "${PROJECT_SOURCE_DIR}/tests/support/dem"
)
target_compile_definitions(stack_headers INTERFACE
    COM_RX_TIMEOUT_DEM=STD_ON COM_TX_TIMEOUT_DEM=STD_ON
)
# ADR-30. Compile real comparisons with project warnings at 2 IF +
# 65534 TP slots. No full-size ECU tables are linked or executed.
add_frame_headers(full_headers 5u 65536u 65534u
    "${CMAKE_CURRENT_SOURCE_DIR}/stack"
)
add_library(test_cantp_full_routes OBJECT
    ../../../config/check_config.c ../../../config/check_metadata.c
    "${stack}/CanIf/src/CanIf.c" "${stack}/CanIf/src/CanIf_Tx.c"
    "${stack}/LSduR/src/LSduR.c" "${stack}/LSduR/src/LSduR_Tx.c"
)
aosar_configure_c11(test_cantp_full_routes)
target_compile_definitions(test_cantp_full_routes PRIVATE COM_TX_PARTITION=0u)
target_link_libraries(test_cantp_full_routes PRIVATE full_headers
    aosar_comm_headers aosar_comm_layouts AOSAR::SchM AOSAR::Det aosar_memmap
)

aosar_add_comm(stack_com Com stack_headers)
# Observe capacity polls and terminal calls before forwarding to Com.
target_compile_definitions(tp_stack PRIVATE
    Com_CopyRxData=stack_copy_rx_data
    Com_TpRxIndication=stack_record_rx_indication
    Com_TpTxConfirmation=stack_record_tx_confirmation
)

# Keep the test binaries in the directory collected by host-coverage.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/tests")
# SEV-01/03/04. Reuse the same CAN peer and Det assertions. Only the
# enabled profiles see the IdsM header and link the recorder.
function(add_frame_test profile)
    set(target cantp_${profile})
    add_library(${target} STATIC ${cantp_sources})
    aosar_configure_c11(${target})
    # Keep conversion checks local to the existing frame test builds.
    if(NOT MSVC AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wconversion)
    endif()
    target_link_libraries(${target} PUBLIC frame_stack PRIVATE aosar_memmap)
    add_host_test(test_${target} ${target} test_frames.c
        ${target} test_cantp_check aosar_host_det unity
    )
    # Inspect the active timer at the controlled peer's callback entry.
    target_include_directories(test_${target} PRIVATE "${stack}/CanTp/src")
    if(ARGN)
        target_include_directories(${target} PUBLIC security)
        target_compile_definitions(${target} PUBLIC ${ARGN})
        if(NOT profile STREQUAL "sev_off")
            target_include_directories(${target} PUBLIC security/recorder)
        endif()
    endif()
endfunction()

add_frame_test(frames)
# Only cantp_frames runs the full gap grid for both midpoint pairs.
target_compile_definitions(test_cantp_frames PRIVATE TEST_NCR_MIDPOINT)
# Observe both metadata boundaries with the standard two-frame transport.
add_host_test(test_cantp_generic cantp_generic test_generic.c
    cantp_frames test_cantp_check aosar_host_det unity
)
add_frame_test(sev_off TEST_SEV_OFF)
add_frame_test(sev_empty TEST_SEV_EMPTY)
add_frame_test(sev_zero TEST_SEV_SN TEST_SEV_ZERO)
# Exercise the same frame cases with queueing and cross-channel FC slots.
add_frame_test(sev_wide TEST_SEV_SN CANTP_PENDING_TX_NSDU_SUPPORT=STD_ON)
add_frame_test(sev_all TEST_SEV_ALL)

# SEV-02. Compile the real binding unit without linking. A positive
# control distinguishes bad compiler arguments from rejected references.
set(paths "$<TARGET_PROPERTY:cantp_sev_all,INCLUDE_DIRECTORIES>")
foreach(probe IN ITEMS ALL INVALID MISMATCH DUPLICATE UNKNOWN RANGE
        KEY NUMBER CATALOG DET SHIFT OFFSET)
    add_test(NAME cantp_sev_check_${probe}
        COMMAND "${CMAKE_C_COMPILER}" ${syntax}
            "-I$<JOIN:${paths},;-I>" -DTEST_SEV_${probe} -DTEST_SEV_SN
            "${stack}/CanTp/src/CanTp.c"
        COMMAND_EXPAND_LISTS
    )
    if(NOT probe STREQUAL "ALL")
        set_tests_properties(cantp_sev_check_${probe} PROPERTIES WILL_FAIL TRUE)
    endif()
endforeach()

add_stop_test(cantp test_cantp_frames cantp_frames)
foreach(event IN ITEMS cts cf restart overflow)
    add_test(NAME cantp_rx_expiry_${event}
        COMMAND test_cantp_frames expiry ${event}
    )
    add_test(NAME cantp_sev_wide_expiry_${event}
        COMMAND test_cantp_sev_wide expiry ${event}
    )
endforeach()

add_test(NAME cantp_sev_restart COMMAND test_cantp_sev_all expiry restart)
foreach(profile IN ITEMS frames sev_all sev_wide)
    add_test(NAME cantp_${profile}_joint
        COMMAND test_cantp_${profile} expiry joint
    )
endforeach()

aosar_cantp_channels(stack_channels stack_headers stack/ecu.c)
aosar_cantp_channels(specific_channels stack_headers stack/ecu.c)
target_compile_definitions(specific_channels_probe PRIVATE TEST_SPECIFIC)

# The CanTp variants drive the same Com and lower layers.
foreach(profile IN ITEMS stack queued fixed)
    set(transport cantp_${profile}_transport)
    add_library(${transport} STATIC ${cantp_sources})
    aosar_configure_c11(${transport})
    target_link_libraries(${transport} PUBLIC tp_stack PRIVATE aosar_memmap)
    if(profile STREQUAL "queued")
        target_compile_definitions(${transport} PUBLIC
            CANTP_PENDING_TX_NSDU_SUPPORT=STD_ON
        )
    elseif(profile STREQUAL "fixed")
        target_compile_options(${transport} PUBLIC
            -UCANTP_CHANGE_PARAMETER_API -DCANTP_CHANGE_PARAMETER_API=STD_OFF
        )
    endif()
endforeach()

# ADR-46/47. PduR binds the Tx ID at link time. Reuse the transport
# libraries and channel counts since only the fifth route's IDs vary.
function(add_stack_case name channels transport rx tx)
    add_host_test(test_${name} ${name} stack/test_stack.c
        ${channels} stack_com ${transport} test_schm_binding
        aosar_host_det test_cantp_check unity
    )
    target_sources(test_${name} PRIVATE stack/ecu.c)
    target_compile_definitions(test_${name} PRIVATE
        STACK_CANCEL_RX_NSDU=${rx}u STACK_MIXED_TX_NSDU=${tx}u ${ARGN}
    )
endfunction()

function(add_stack_pair suffix rx tx)
    add_stack_case(cantp_stack${suffix} stack_channels
        cantp_stack_transport ${rx} ${tx})
    add_stack_case(cantp_queued${suffix} stack_channels
        cantp_queued_transport ${rx} ${tx})
    add_stack_case(cantp_specific${suffix} specific_channels
        cantp_stack_transport ${rx} ${tx} TEST_SPECIFIC)
endfunction()
add_stack_pair("" 65534 65535)
# ADR-59. The full tick sweep is independent of the fifth route's IDs.
target_compile_definitions(test_cantp_stack PRIVATE TEST_STACK_SWEEPS)
add_test(NAME com_source_maps COMMAND test_cantp_stack sweep-sources)
# ADR-62 to ADR-67. Run the extra grids once per build type. Both DET
# modes already cover every rounded deadline pair in cantp_stack.
if(NOT AOSAR_CANTP_DEV_ERROR_DETECT)
    add_test(NAME cantp_sweep_edges COMMAND test_cantp_stack sweep-edges)
    add_test(NAME cantp_sweep_mixed COMMAND test_cantp_stack sweep-mixed)
    add_test(NAME cantp_sweep_inner COMMAND test_cantp_stack sweep-inner)
    add_test(NAME cantp_sweep_inner_same
        COMMAND test_cantp_stack sweep-inner-same)
    add_test(NAME cantp_sweep_midpoint
        COMMAND test_cantp_stack sweep-midpoint)
    # Prioritize the four large sweeps after both cross builds. Only the
    # explicit sweep-midpoint-same command expands all new FF offsets.
    set_tests_properties(cantp_sweep_mixed cantp_sweep_inner
        cantp_sweep_inner_same cantp_sweep_midpoint PROPERTIES COST 1)
endif()
add_test(NAME cantp_sweep_failures
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:test_cantp_stack>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/stack/check_sweep.cmake"
)
add_stack_pair(_reverse 65535 65534)
add_stack_pair(_dense_rx 4 65535)
add_stack_pair(_dense_tx 65534 4)
add_stack_pair(_ids_31_32 31 32)
add_stack_pair(_ids_32_31 32 31)

# ADR-56. Exercise fixed BS 1 on both buses with one existing ID pair.
add_stack_case(cantp_fixed_stack stack_channels
    cantp_fixed_transport 65534 65535)
add_stack_case(cantp_fixed_specific specific_channels
    cantp_fixed_transport 65534 65535 TEST_SPECIFIC)

# Bypass the ECU checker so a bad binding reaches Com_Init. Compile the
# loopback callbacks once and link a separate read-only table per fault.
add_library(com_source_probe OBJECT stack/test_stack.c)
target_link_libraries(com_source_probe PUBLIC
    stack_channels stack_com cantp_stack_transport test_schm_binding
    aosar_host_det test_cantp_check unity
)
target_compile_definitions(com_source_probe PRIVATE STACK_CANCEL_RX_NSDU=65534u)
function(check_invalid_com name)
    add_executable(test_${name} stack/ecu.c)
    target_link_libraries(test_${name} PRIVATE com_source_probe)
    target_compile_definitions(test_${name} PRIVATE ${ARGN})
    if(AOSAR_COM_DEV_ERROR_DETECT)
        add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}" -DSUITE=invalid_tx
            "-DPROGRAM=$<TARGET_FILE:test_${name}>"
            -P "${PROJECT_SOURCE_DIR}/tests/check_stop.cmake"
        )
    else()
        add_test(NAME ${name} COMMAND test_${name} com)
    endif()
endfunction()

# Exchange two unique IDs across the boundary. Seven is inside the
# nine-signal scratch array but outside the seven transmit I-PDUs.
check_invalid_com(com_source_swap STACK_NORMAL_SOURCE=2u STACK_TP_SOURCE=0u)
check_invalid_com(com_source_duplicate_tp STACK_TP_SOURCE=3u)
check_invalid_com(com_source_limit STACK_TP_SOURCE=7u)
check_invalid_com(com_source_max STACK_TP_SOURCE=65535u)
check_invalid_com(com_default_source STACK_TX_SA_HIGH=1u)
check_invalid_com(com_default_target STACK_TX_TA_HIGH=1u)
# ECUC_Com_10047. Check a gap and a value whose low bits match each
# mapped event. The duplicate leaves both signal references resolvable.
check_invalid_com(com_rx_event_gap STACK_RX_EVENT=0x32u)
check_invalid_com(com_tx_event_gap STACK_TX_EVENT=0x61u)
check_invalid_com(com_rx_event_wide STACK_RX_EVENT=0x10031u)
check_invalid_com(com_tx_event_wide STACK_TX_EVENT=0x10062u)
check_invalid_com(com_event_duplicate
    STACK_LAST_EVENT=0x31u STACK_TX_EVENT=0x31u)
# Keep both owners on a searchable ID. Only whole-table validation
# can catch the unused zero, reversed pair or out-of-range last row.
check_invalid_com(com_event_zero STACK_FIRST_EVENT=0u STACK_RX_EVENT=0x62u)
check_invalid_com(com_event_order STACK_FIRST_EVENT=0x63u STACK_RX_EVENT=0x62u)
check_invalid_com(com_event_limit STACK_LAST_EVENT=65536u STACK_TX_EVENT=0x31u)

# Controlled confirmations, copy budgets and sparse N-SDU handles.
foreach(profile IN ITEMS pending sev_pending)
    set(target test_cantp_${profile})
    add_executable(${target} test_pending.c ${cantp_sources})
    aosar_configure_c11(${target})
    target_compile_definitions(${target} PRIVATE
        AOSAR_CANTP_TABLES CANTP_PENDING_TX_NSDU_SUPPORT=STD_ON
        CANTP_MAIN_FUNCTION_PERIOD_US=1000u
        PDUR_TP_TX_ROUTE_COUNT=5u PDUR_TP_RX_ROUTE_COUNT=2u
        LSDUR_TP_TX_ROUTE_COUNT=2u LSDUR_TP_RX_ROUTE_COUNT=6u
    )
    target_link_libraries(${target} PRIVATE
        AOSAR::ConfigHeaders aosar_comm_headers aosar_comm_layouts
        AOSAR::SchM aosar_memmap aosar_host_det unity
    )
    if(profile STREQUAL "sev_pending")
        target_compile_definitions(${target} PRIVATE TEST_SEV_ALL)
        target_include_directories(${target} BEFORE PRIVATE
            security security/recorder "${stack}/CanTp/src"
        )
    endif()
    add_test(NAME cantp_${profile} COMMAND ${target})
endforeach()
add_stop_test(cantp test_cantp_pending cantp_pending)

# ADR-30. Exercise the full local handle range with controlled peers.
add_executable(test_cantp_limits ../../unit/CanTp/test_limits.c
    ${cantp_sources}
)
aosar_configure_c11(test_cantp_limits)
target_compile_definitions(test_cantp_limits PRIVATE
    AOSAR_CANTP_TABLES
    PDUR_TP_RX_ROUTE_COUNT=65536u PDUR_TP_TX_ROUTE_COUNT=65536u
    LSDUR_TP_RX_ROUTE_COUNT=65536u LSDUR_TP_TX_ROUTE_COUNT=65536u
)
target_link_libraries(test_cantp_limits PRIVATE
    AOSAR::ConfigHeaders aosar_comm_headers aosar_comm_layouts
    AOSAR::SchM aosar_memmap aosar_host_det unity
)
add_test(NAME cantp_limits COMMAND test_cantp_limits)

# Exercise sparse read-only defaults without linking the writable instance.
add_executable(test_cantp_read_only ../../unit/CanTp/test_lifecycle.c
    "${stack}/CanTp/src/CanTp.c" "${stack}/CanTp/src/CanTp_Main.c"
)
aosar_configure_c11(test_cantp_read_only)
target_include_directories(test_cantp_read_only PRIVATE "${stack}/CanTp/src")
target_compile_options(test_cantp_read_only PRIVATE
    -UCANTP_CHANGE_PARAMETER_API -DCANTP_CHANGE_PARAMETER_API=STD_OFF
    -UCANTP_READ_PARAMETER_API -DCANTP_READ_PARAMETER_API=STD_ON
)
target_link_libraries(test_cantp_read_only PRIVATE
    AOSAR::ConfigHeaders aosar_comm_layouts AOSAR::SchM aosar_memmap
    test_cantp_check aosar_host_det unity
)
add_test(NAME cantp_read_only COMMAND test_cantp_read_only)

# ADR-07..09. Validate both five-route ECU layouts.
foreach(profile IN ITEMS layout specific_layout)
    set(target test_cantp_${profile})
    add_executable(${target} ../../../config/check_config.c
        stack/ecu.c ../../../config/host/src/CanSM_Cfg.c
    )
    aosar_configure_c11(${target})
    target_link_libraries(${target} PRIVATE
        stack_headers aosar_comm_headers aosar_comm_layouts test_cantp_check
    )
    add_test(NAME cantp_${profile} COMMAND ${target})
endforeach()
target_link_libraries(test_cantp_layout PRIVATE stack_channels)
target_link_libraries(test_cantp_specific_layout PRIVATE specific_channels)
target_compile_definitions(test_cantp_specific_layout PRIVATE TEST_SPECIFIC)

# Exercise the cross build path with the supported x86-64 platform ABI.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND NOT AOSAR_CANTP_DEV_ERROR_DETECT)
    # Each group mutates and backdates its own ECU and build outputs.
    foreach(group IN ITEMS config sparse)
        set(test cantp_cross_${group})
        set(work "${CMAKE_CURRENT_BINARY_DIR}/${test}")
        file(MAKE_DIRECTORY "${work}")
        add_test(NAME ${test}
            COMMAND "${CMAKE_COMMAND}" "-Droot=${PROJECT_SOURCE_DIR}"
                "-Dcompiler=${CMAKE_C_COMPILER}" "-Dgroup=${group}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cross.cmake"
            WORKING_DIRECTORY "${work}"
        )
        set_tests_properties(${test} PROPERTIES COST 2
            ENVIRONMENT "CMAKE_BUILD_PARALLEL_LEVEL=2")
    endforeach()
endif()

# Compile the module without the native checker. On these hosts ~0u
# has 32 bits in C and more in #if. Vary each side independently.
function(check_cantp_setting target key c_value pp_value)
    set(probe cantp_check_${key}_${c_value}_${pp_value})
    if(target STREQUAL "aosar_host_config")
        set(probe ${probe}_no_tables)
        set(source "${PROJECT_SOURCE_DIR}/config/check_metadata.c")
    else()
        set(source "${stack}/CanTp/src/CanTp.c")
    endif()
    set(paths "$<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES>")
    set(defs "$<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>")
    set(others "$<FILTER:${defs},EXCLUDE,^${key}=>")
    set(value "(((~0u)==4294967295u)?${c_value}:${pp_value})")
    add_test(NAME ${probe}
        COMMAND "${CMAKE_C_COMPILER}" ${syntax}
            "-I$<JOIN:${paths},;-I>" "-D$<JOIN:${others},;-D>"
            "-D${key}=${value}" "${source}"
        COMMAND_EXPAND_LISTS
    )
    if(NOT c_value EQUAL pp_value OR c_value GREATER 65536)
        set_tests_properties(${probe} PROPERTIES WILL_FAIL TRUE)
    endif()
endfunction()

foreach(api IN ITEMS CANTP_CHANGE_PARAMETER_API CANTP_READ_PARAMETER_API
                     CANTP_FLEXIBLE_DATA_RATE_SUPPORT)
    check_cantp_setting(aosar_cantp ${api} 0 0)
    check_cantp_setting(aosar_cantp ${api} 1 1)
    check_cantp_setting(aosar_cantp ${api} 1 0)
    check_cantp_setting(aosar_cantp ${api} 0 1)
    check_cantp_setting(aosar_cantp ${api} 0 2)
endforeach()

# A physical data connection can require a reverse frame even when the
# upper layer has no SDUs in that direction. Link both frame callbacks.
foreach(direction IN ITEMS RX TX)
    # Without transport tables neither the preprocessor nor C may see
    # an LSduR frame route, even when CanTp.c omits the frame callbacks.
    set(key LSDUR_TP_${direction}_ROUTE_COUNT)
    check_cantp_setting(aosar_host_config ${key} 0 0)
    check_cantp_setting(aosar_host_config ${key} 1 0)
    check_cantp_setting(aosar_host_config ${key} 0 1)
    check_cantp_setting(aosar_host_config ${key} 0 -1)

    string(TOLOWER "${direction}" name)
    set(target test_cantp_${name}_only)
    add_executable(${target} ../../unit/CanTp/test_endpoints.c ${cantp_sources})
    aosar_configure_c11(${target})
    target_include_directories(${target} PRIVATE "${stack}/CanTp/src")
    target_compile_definitions(${target} PRIVATE
        AOSAR_CANTP_TABLES PDUR_TP_${direction}_ROUTE_COUNT=1u
        LSDUR_TP_RX_ROUTE_COUNT=1u LSDUR_TP_TX_ROUTE_COUNT=1u
    )
    target_link_libraries(${target} PRIVATE
        AOSAR::ConfigHeaders aosar_comm_headers aosar_comm_layouts
        AOSAR::SchM aosar_memmap aosar_host_det unity
    )
    add_test(NAME cantp_${name}_only COMMAND ${target})
    add_stop_test(cantp ${target} cantp_${name}_only)

    # ADR-28. The ID space is a C constant. It can include holes up to
    # ID 65535, but no handle can ever select a 65537th entry.
    set(key CANTP_${direction}_NSDU_COUNT)
    check_cantp_setting(${target} ${key} 65536 65536)
    check_cantp_setting(${target} ${key} 65537 65536)
    check_cantp_setting(${target} ${key} -1 0)

    # The missing N-SDU direction can still carry reverse FC frames.
    if(direction STREQUAL "RX")
        set(missing TX)
    else()
        set(missing RX)
    endif()
    foreach(key IN ITEMS PDUR_TP_${missing}_ROUTE_COUNT
                         LSDUR_TP_${missing}_ROUTE_COUNT)
        check_cantp_setting(${target} ${key} 0 0)
        check_cantp_setting(${target} ${key} 1 1)
        check_cantp_setting(${target} ${key} 0 -1)
        check_cantp_setting(${target} ${key} 1 0)
        check_cantp_setting(${target} ${key} 0 1)
        # ADR-30. The peer can use all 16 bits. Check the C extent even
        # when preprocessing selects the same nonempty direction.
        check_cantp_setting(${target} ${key} 65536 65536)
        check_cantp_setting(${target} ${key} 65537 65537)
        check_cantp_setting(${target} ${key} 65537 65536)
    endforeach()
endforeach()
