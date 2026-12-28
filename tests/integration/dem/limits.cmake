# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# A C enumerator can have the right value while #ifdef selects the
# numeric-only path and drops the eligible event table on the target.
reject_target("${header}" "#define COM_TIMEOUT_EVENT_COUNT 6u"
    "enum { COM_TIMEOUT_EVENT_COUNT = 6 };"
    "Inconsistent COM_TIMEOUT_EVENT_COUNT" repeat)
check_events(65535 50)

# Match the generator's numeric Com bindings and symbolic Dem key.
# Changing the last key keeps the same count and strictly ordered IDs.
set(last "${symbol}_FdRecord")
file(READ "${events}" original_events)
change("${table}" "${last}," "65535u,")
change("${source}" "{ 65535u, 0u," "{ ${last}, 0u,")
check_events(65535 50)
file(STRINGS "${events}" line REGEX "^#define ${last} +65535u$")
reject_target("${events}" "${line}" "#define ${last} 65534u"
    "Inconsistent ${last}" repeat)
change_target("${events}" "${line}"
    "#define ${last} ((Dem_EventIdType)65535u)")
change("${source}" "#include \"Dem_Cfg.h\"" "#include \"Dem.h\"")
check_events(65535 50)
write_input("${events}" "${original_events}")
write_input("${table}" "${original_table}")
write_input("${source}" "${original_source}")
check_events(65535 50)

# The native checker sees the same ECU, but only the target would run
# out of metadata slots or use a different unit for its deadlines.
set(rx "#define COM_MAIN_RX_TIME_BASE_US 10000u")
foreach(side IN ITEMS RX TX)
    set(key "COM_${side}_METADATA_COUNT")
    reject_target("${header}" "#define ${key} 2u" "#define ${key} 1u"
        "Inconsistent ${key}")
    set(key "COM_MAIN_${side}_TIME_BASE_US")
    set(override "#define ${key} 1000000000u")
    if(side STREQUAL "TX")
        set(override "${rx}\n${override}")
    endif()
    reject_target("${header}" "${rx}" "${override}" "Inconsistent ${key}")
    set(key "COM_${side}_TIMEOUT_DEM")
    reject_target("${header}" "#define ${key} STD_ON" "#define ${key} STD_OFF"
        "Inconsistent ${key}")
endforeach()
foreach(kind IN ITEMS RX_METADATA_DEFERRED RX_METADATA_SHADOW
                      TX_METADATA_SHADOW)
    set(key "COM_${kind}_COUNT")
    reject_target("${header}" "${rx}" "${rx}\n#define ${key} 1u"
        "Inconsistent ${key}")
endforeach()

# Both exact clocks are valid, including when the target spells one
# as a constant expression. A one-microsecond drift is not an overflow.
file(READ "${header}" original_header)
set(clocks "#define COM_MAIN_RX_TIME_BASE_US 1250u\n")
string(APPEND clocks "#define COM_MAIN_TX_TIME_BASE_US 2500u")
change("${header}" "${rx}" "${clocks}")
string(REPLACE "2500u" "2501u" drift "${clocks}")
reject_target("${header}" "${clocks}" "${drift}"
    "Inconsistent COM_MAIN_TX_TIME_BASE_US")
string(REPLACE "2500u" "(2u * 1250u)" equivalent "${clocks}")
change_target("${header}" "${clocks}" "${equivalent}")
accept_config()
write_input("${header}" "${original_header}")
accept_config()

foreach(line IN ITEMS "#define AOSAR_DEM_COUNTER_BASED_SUPPORT STD_ON"
                      "#define AOSAR_DEM_TIME_BASED_SUPPORT    STD_ON")
    foreach(value IN ITEMS STD_OFF "${on}")
        string(REPLACE "STD_ON" "${value}" override "${line}")
        reject_target("${profile}" "${line}" "${override}" "${support}")
    endforeach()
endforeach()
foreach(kind IN ITEMS EVENT COUNTER_CLASS TIME_CLASS)
    set(key "AOSAR_DEM_${kind}_COUNT")
    file(STRINGS "${profile}" line REGEX "^#define ${key} +[0-9]+u$")
    reject_target("${profile}" "${line}" "#define ${key} 3u"
        "Inconsistent ${key}")
    reject_target("${profile}" "${line}" "#define ${key} 65536u"
        "Invalid Dem adapter counts")
endforeach()
reject_target("${profile}" "sint16 FailedThreshold;" "sint32 FailedThreshold;"
    "Invalid Dem counter class types")
reject_target("${profile}" "uint32 PassedThresholdUs;"
    "uint64 PassedThresholdUs;" "Invalid Dem time class types")
foreach(field IN ITEMS FailedThreshold PassedThreshold)
    reject_target("${profile}" "sint16 ${field};" "uint16 ${field};"
        "Invalid Dem counter class types")
    reject_target("${profile}" "uint32 ${field}Us;" "sint32 ${field}Us;"
        "Invalid Dem time class types")
endforeach()
foreach(field IN ITEMS IncrementStepSize DecrementStepSize)
    reject_target("${profile}" "uint16 ${field};" "sint16 ${field};"
        "Invalid Dem counter class types")
endforeach()

# Like the generator, use numeric Com owners and symbolic Dem keys.
# Run the large symbol expansion only after the class rejection cases.
function(check_full_symbols)
    string(REPLACE "#include \"Dem.h\"" "" numeric "${original_table}")
    set(ids 1 47 48 49 50 65535)
    set(id 0)
    foreach(name IN ITEMS BatteryVoltage FdPageTx FdRecordTx CommandState
                          CommandByte FdRecord)
        list(GET ids ${id} value)
        string(REPLACE "${symbol}_${name}," "${value}u," numeric "${numeric}")
        math(EXPR id "${id} + 1")
    endforeach()
    write_input("${table}" "${numeric}")
    com_event_prefix(keys 65535 "#define ${symbol}_Key" "")
    string(REGEX REPLACE "([0-9]+u)\n" "\\1 \\1\n" keys "${keys}")
    set(line "#define ${last} 65535u")
    string(CONCAT content "#ifndef DEM_CFG_H\n#define DEM_CFG_H\n"
        "#include \"events.h\"\n" "${keys}" "${line}\n#endif /* DEM_CFG_H */\n")
    write_input("${events}" "${content}")
    file(READ "${source}" full)
    string(REGEX REPLACE "\\{ ([0-9]+u), 65534u,"
        "{ ${symbol}_Key\\1, 65534u," full "${full}")
    string(REPLACE "${symbol}_Key65535u" "${last}" full "${full}")
    write_input("${source}" "${full}")

    # No Dem.h dependency for numeric definitions. Add the API back with
    # a typed key, keeping the input timestamps older than the objects.
    file(READ "${api}" saved_api)
    file(REMOVE "${api}")
    accept_config()
    file(GLOB_RECURSE checked "cross/Aosar_CheckedCom.h")
    file(STRINGS "${checked}" assertions
        REGEX "^_Static_assert\\(\\(${symbol}_")
    list(LENGTH assertions count)
    if(NOT count EQUAL 65535)
        message(FATAL_ERROR "Expected 65535 event checks, got ${count}")
    endif()
    reject_target("${events}" "${line}" "#define ${last} 65533u"
        "Inconsistent ${last}")
    write_input("${api}" "${saved_api}")
    change("${source}" "#include \"Dem_Cfg.h\"" "#include \"Dem.h\"")
    change("${events}" "${line}" "#define ${last} ((Dem_EventIdType)65535u)")
    check_events(65535 50)
    write_input("${events}" "${original_events}")
    write_input("${table}" "${original_table}")
endfunction()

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
    foreach(counter IN ITEMS "0, -32768, 32767u, 32768u"
                             "32767, 0, 32767u, 32768u"
                             "32767, -32768, 32768u, 32768u"
                             "32767, -32768, 32767u, 0u")
        reject_change("${source}" "32767, -32768, 32767u, 32768u"
            "${counter}" "${bad} 1")
        accept_config()
    endforeach()
    foreach(times IN ITEMS "3600000001u, 3600000000u" "1000u, 999u")
        reject_change("${source}" "1000u, 3600000000u" "${times}"
            "${bad} 65535")
        accept_config()
    endforeach()
    reject_change("${source}" "{ 1u, 65534u," "{ 1u, 65535u," "${bad} 1")
    accept_config()
    reject_change("${source}" "{ 65535u, 65534u," "{ 65535u, 65535u,"
        "${bad} 65535")
    accept_config()
    reject_change("${source}" "{ 65535u, 65534u," "{ 65534u, 65534u,"
        "${invalid} 65534")
    accept_config()
    check_full_symbols()
    write_input("${source}" "${original_source}")
    write_input("${profile}" "${saved}")
    check_events(65535 50)
endfunction()
check_full_dem()
