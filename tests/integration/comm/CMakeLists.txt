# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Reuse the two physical layouts from the CanIf and CanSM tests.
set(bsw "${PROJECT_SOURCE_DIR}/bsw/communication")
set(aosar_nm_modules Nm CanNm OsekNm)
add_library(vote_headers INTERFACE)
target_link_libraries(vote_headers INTERFACE network_headers AOSAR::SchM
    AOSAR::Det
)
target_include_directories(vote_headers INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}" "${bsw}/Nm/include" "${bsw}/CanNm/include"
    "${bsw}/OsekNm/include" "${bsw}/Nm/config"
)
target_compile_definitions(vote_headers INTERFACE
    TEST_SECOND_ID=9u
)
if(NOT AOSAR_ENABLE_COMM)
    target_compile_definitions(vote_headers INTERFACE
        COMM_DEV_ERROR_DETECT=$<BOOL:${AOSAR_COMM_DEV_ERROR_DETECT}>
    )
endif()
foreach(module IN ITEMS ComM CanNm Nm)
    string(TOUPPER "${module}" prefix)
    configure_file("${PROJECT_SOURCE_DIR}/adapters/host/MemMap.h.in"
        "${module}_MemMap.h" @ONLY)
endforeach()
target_include_directories(vote_headers INTERFACE "${CMAKE_CURRENT_BINARY_DIR}")
aosar_add_comm(vote_nm Nm vote_headers)
aosar_add_comm(vote_can_nm CanNm vote_headers)
# Hold one driver indication without changing the shared host driver.
add_library(vote_driver OBJECT
    "${PROJECT_SOURCE_DIR}/adapters/host/host_can_tx.c")
aosar_configure_c11(vote_driver)
target_link_libraries(vote_driver PRIVATE vote_headers aosar_comm_headers
    aosar_comm_layouts)
target_compile_definitions(vote_driver PRIVATE
    CanIf_ControllerModeIndication=Test_ControllerModeIndication)
foreach(layout IN ITEMS separate grouped)
    set(test test_comm_${layout})
    aosar_add_comm(${test}_stack ComM vote_headers)
    target_link_libraries(${test}_stack PUBLIC network_${layout}_sm)
    add_host_test(${test} comm_${layout} test_comm.c
        ${test}_stack vote_nm vote_can_nm network_canif aosar_comm_headers
        aosar_comm_layouts aosar_host_det unity
    )
    target_sources(${test} PRIVATE $<TARGET_OBJECTS:vote_driver>)
    set_property(TARGET ${test} PROPERTY C_STANDARD 11)
    target_sources(${test} PRIVATE ComM_Cfg.c ../networks/network_tables.c)
endforeach()
add_stop_test(comm test_comm_separate)
add_host_test(test_comm_peers comm_peer_failures test_peers.c
    test_comm_separate_stack aosar_host_det unity
)
target_sources(test_comm_peers PRIVATE ComM_Cfg.c)
add_host_test(test_comm_grouped_peers comm_grouped_peer_failures test_peers.c
    test_comm_grouped_stack aosar_host_det unity
)
target_sources(test_comm_grouped_peers PRIVATE ComM_Cfg.c)
