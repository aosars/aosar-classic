# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Only the Generic compiler sees the replacement. Rebuild the unchanged
# native configuration and prove recovery after each backdated edit.
function(reject_dem_target before after reason)
    file(READ "${profile}" saved)
    string(CONCAT conditional "#ifdef TEST_COM_TARGET\n${after}\n"
        "#else\n${before}\n#endif /* defined(TEST_COM_TARGET) */")
    change("${profile}" "${before}" "${conditional}")
    execute_process(COMMAND ${check} COMMAND_ERROR_IS_FATAL ANY)
    reject(cross aosar_host_config "${reason}")
    execute_process(COMMAND "${CMAKE_COMMAND}" --build cross
        --target aosar_validate_ecu COMMAND_ERROR_IS_FATAL ANY)
    write_input("${profile}" "${saved}")
    accept_config()
endfunction()

foreach(line IN ITEMS "#define AOSAR_DEM_COUNTER_BASED_SUPPORT STD_ON"
                      "#define AOSAR_DEM_TIME_BASED_SUPPORT    STD_ON")
    foreach(value IN ITEMS STD_OFF "${on}")
        string(REPLACE "STD_ON" "${value}" override "${line}")
        reject_dem_target("${line}" "${override}" "${support}")
    endforeach()
endforeach()
reject_dem_target("#define AOSAR_DEM_EVENT_COUNT           7u"
    "#define AOSAR_DEM_EVENT_COUNT 65536u" "Invalid Dem adapter counts")
reject_dem_target("sint16 FailedThreshold;" "sint32 FailedThreshold;"
    "Invalid Dem counter class types")
reject_dem_target("uint32 PassedThresholdUs;" "uint64 PassedThresholdUs;"
    "Invalid Dem time class types")

# Exercise the same checker with full-sized tables. Keep these large
# initializers out of the regular ECU and out of the embedded libraries.
function(check_full_dem)
    file(READ "${profile}" saved)
    change("${profile}" "EVENT_COUNT           7u" "EVENT_COUNT 65535u")
    change("${profile}" "COUNTER_CLASS_COUNT   2u" "COUNTER_CLASS_COUNT 65535u")
    change("${profile}" "TIME_CLASS_COUNT      1u" "TIME_CLASS_COUNT 65535u")
    include("${root}/tests/com_event_ids.cmake")
    set(bsw "AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING")
    com_event_prefix(rows 65535 "    { "
        ", 65534u, ${bsw},\n      AOSAR_DEM_COUNTER_BASED },")
    configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/full.c.in"
        "${source}" @ONLY)
    accept_config()
    reject_change("${source}" "{ 1u, 65534u," "{ 1u, 65535u," "${bad} 1")
    accept_config()
    reject_change("${source}" "{ 65535u, 65534u," "{ 65535u, 65535u,"
        "${bad} 65535")
    accept_config()
    reject_change("${source}" "{ 65535u, 65534u," "{ 65534u, 65534u,"
        "${invalid} 65534")
    accept_config()
    write_input("${source}" "${original_source}")
    write_input("${profile}" "${saved}")
    check_events(65535 50)
endfunction()
check_full_dem()
