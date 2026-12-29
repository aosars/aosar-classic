# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/ecu_checks.cmake")
macro(select_comm_ecu name profile)
    set(ecu "${CMAKE_CURRENT_BINARY_DIR}/${name}")
    file(GLOB inputs RELATIVE "${root}/config/${profile}"
        "${root}/config/${profile}/include/*" "${root}/config/${profile}/src/*")
    foreach(input IN LISTS inputs)
        configure_file("${root}/config/${profile}/${input}"
            "${ecu}/${input}" COPYONLY)
    endforeach()
    set(h "${ecu}/include/ComM_Cfg.h")
    set(c "${ecu}/src/ComM_Cfg.c")
    set(configure "${CMAKE_COMMAND}" -G Ninja -S "${root}"
        "-DCMAKE_C_COMPILER=${compiler}" -DBUILD_TESTING=OFF
        "-DAOSAR_CONFIG_DIR=${ecu}" "-DAOSAR_TRUSTED_CONFIG_DIR=${ecu}"
        -DAOSAR_ENABLE_COMM=ON)
endmacro()

# Avoid depending on column alignment of the fixture macros.
function(normalize_defines)
    file(READ "${h}" original)
    string(REGEX REPLACE "  +" " " normalized "${original}")
    file(WRITE "${h}" "${normalized}")
endfunction()

select_comm_ecu(light host)
normalize_defines()
set(check "${CMAKE_COMMAND}" --build native --target aosar_check_config)
set(binding "${CMAKE_CURRENT_LIST_DIR}/comm/binding.cmake")
execute_process(COMMAND ${configure} -B native
    "-DCMAKE_PROJECT_INCLUDE=${binding}" COMMAND_ERROR_IS_FATAL ANY)
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(memmap "${CMAKE_CURRENT_BINARY_DIR}/native/adapters/host/memmap")
    execute_process(COMMAND ${configure} -B cross -DCMAKE_SYSTEM_NAME=Generic
        "-DAOSAR_MEMMAP_DIR=${memmap}"
        "-DCMAKE_C_FLAGS=$ENV{CFLAGS} -DTEST_COM_TARGET"
        COMMAND_ERROR_IS_FATAL ANY)
    set(cross "${CMAKE_COMMAND}" --build cross --target aosar_host_config)
endif()

function(build_comm)
    foreach(dir IN LISTS builds)
        execute_process(COMMAND "${CMAKE_COMMAND}" --build ${dir}
            --target aosar_comm COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
endfunction()

function(run_binding)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build native
        --target comm_binding COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${CMAKE_CURRENT_BINARY_DIR}/native/comm_binding"
        COMMAND_ERROR_IS_FATAL ANY)
endfunction()

accept_config()
run_binding()
set(reason "Invalid ComM users")

# Check the declared object even if an unused typedef still looks valid.
# A wider handle can wrap to the real Powertrain key 7 on access.
set(sm "${ecu}/include/CanSM_Cfg.h")
change("${sm}" "CANSM_NETWORK_HANDLE 0u" "CANSM_NETWORK_HANDLE 7u")
change("${h}" "Powertrain 0u" "Powertrain 7u")
accept_config()
file(READ "${h}" header)
file(READ "${c}" source)
string(CONCAT channel "typedef struct { uint16 Channel; uint32 MinFullTicks; "
    "uint32 LightTimeoutTicks; uint16 Users[AOSAR_COMM_USER_COUNT]; "
    "} ExternalChannelType;\nextern const ExternalChannelType")
change("${h}" "extern const Aosar_ComMChannelType" "${channel}")
change("${c}" "const Aosar_ComMChannelType" "const ExternalChannelType")
change("${c}" ".Channel = ComMConf_ComMChannel_Powertrain" ".Channel = 263u")
reject_config("Invalid ComM handle or timing types")
write_input("${h}" "${header}")
write_input("${c}" "${source}")
accept_config()
change("${sm}" "CANSM_NETWORK_HANDLE 7u" "CANSM_NETWORK_HANDLE 0u")
change("${h}" "Powertrain 7u" "Powertrain 0u")
file(READ "${h}" header)
accept_config()

# Compile the actual module in each tree with a mismatched public version.
set(builds native)
if(cross)
    list(APPEND builds cross)
endif()
foreach(field IN ITEMS AR_RELEASE_MAJOR AR_RELEASE_MINOR AR_RELEASE_REVISION
                       SW_MAJOR SW_MINOR SW_PATCH)
    set(key "COMM_${field}_VERSION")
    string(CONCAT mismatch "#define COMM_CFG_H\n#include \"Aosar_Version.h\"\n"
        "#undef ${key}\n#define ${key} 98u")
    change("${h}" "#define COMM_CFG_H" "${mismatch}")
    foreach(dir IN LISTS builds)
        reject(${dir} aosar_comm "Inconsistent ComM version")
    endforeach()
    write_input("${h}" "${header}")
endforeach()
build_comm()

# Preserve the grouping of arithmetic ECU macros. Dividing by 1000 and
# then multiplying by 10 would accept 241 and 141 ticks instead of 3 and 2.
change("${h}" "PERIOD_US 10000u" "PERIOD_US 1000u * 10u")
accept_config()
run_binding()
file(READ "${c}" valid_ticks)
change("${c}" "MinFullTicks = 3u" "MinFullTicks = 241u")
change("${c}" "LightTimeoutTicks = 2u" "LightTimeoutTicks = 141u")
reject_config("${reason}")
write_input("${c}" "${valid_ticks}")
accept_config()
change("${h}" "PERIOD_US 1000u * 10u" "PERIOD_US 10000u")
accept_config()

reject_change("${h}" "uint16 Users" "uint32 Users" "Invalid ComM user ID type")
reject_change("${h}" "uint32 MinFullTicks" "uint16 MinFullTicks"
    "Invalid ComM handle or timing types")
reject_change("${h}" "Telemetry 42u" "Telemetry 0u" "${reason}")
reject_change("${h}" "Telemetry 42u" "Telemetry 65535u" "${reason}")
reject_change("${h}" "Powertrain 0u" "Powertrain 9u" "${reason}")
reject_change("${c}" "MinFullTicks = 3u" "MinFullTicks = 2u" "${reason}")
reject_change("${c}" "LightTimeoutTicks = 2u" "LightTimeoutTicks = 1u"
    "${reason}")
reject_change("${h}" "PERIOD_US 10000u" "PERIOD_US 0u"
    "Invalid ComM user count or period")
reject_change("${h}" "#define COMM_CFG_H"
    "#define COMM_CFG_H\n#define AOSAR_COMM_PNC_COUNT 2u"
    "Native ComM requires direct users")
reject_change("${h}" "#define COMM_CFG_H"
    "#define COMM_CFG_H\n#define AOSAR_COMM_INHIBITION"
    "Native ComM requires direct users")
string(CONCAT override "#undef COMM_DEV_ERROR_DETECT\n"
    "#define COMM_DEV_ERROR_DETECT STD_ON")
reject_change("${h}" "#define COMM_CFG_H" "#define COMM_CFG_H\n${override}"
    "Inconsistent COMM_DEV_ERROR_DETECT")
accept_config()
if(cross)
    reject_target("${h}" "#define AOSAR_COMM_MAIN_PERIOD_US 10000u"
        "#define AOSAR_COMM_MAIN_PERIOD_US 9999u"
        "Inconsistent AOSAR_COMM_MAIN_PERIOD_US" repeat)
    reject_target("${h}" "#define AOSAR_COMM_USER_COUNT 2u"
        "#define AOSAR_COMM_USER_COUNT 3u"
        "Inconsistent AOSAR_COMM_USER_COUNT")
endif()
run_binding()

# Reuse the alternate ECU's Nm paths with two logical users of one bus.
# Both Nm rows require FULL. Their PDU order differs from the ComM order.
select_comm_ecu(multi host-three)
set(fixture "${CMAKE_CURRENT_LIST_DIR}/comm")
configure_file("${fixture}/ComM_Cfg.h" "${h}" COPYONLY)
configure_file("${fixture}/ComM_Cfg.c" "${c}" COPYONLY)
normalize_defines()
change("${h}" "#define TEST_COMM_CFG_H"
    "#define TEST_COMM_CFG_H\n#define TEST_BOTH_FULL")
change("${ecu}/include/CanSM_Cfg.h" "CANSM_NETWORK_HANDLE 0u"
    "CANSM_NETWORK_HANDLE 7u")
# CanSM accepts counts defined by C constants. The anchor must still
# cover both logical channels in the checker and in the runtime.
change("${ecu}/include/CanSM_Cfg.h" "#define CANSM_NETWORK_COUNT    1u"
    "enum { CANSM_NETWORK_COUNT = 1u };")
execute_process(COMMAND ${configure} -B native -UCMAKE_PROJECT_INCLUDE
    COMMAND_ERROR_IS_FATAL ANY)
if(cross)
    execute_process(COMMAND ${configure} -B cross COMMAND_ERROR_IS_FATAL ANY)
endif()
accept_config()
build_comm()
reject_change("${c}" "0u, 1u, 0u, 2u" "0u, 1u, 0u, 3u" "${reason}")
reject_change("${c}" "0u, 1u, 0u, 2u" "0u, 1u, 2u, 2u" "${reason}")
reject_change("${c}" "0u, 1u, 0u, 2u" "0u, 1u, 0u, 1u" "${reason}")
reject_change("${h}" "uint16 FirstMember" "uint32 FirstMember"
    "Invalid ComM membership types")
reject_change("${c}" "FirstMember = 2u" "FirstMember = 1u" "${reason}")
reject_change("${c}" "MemberCount = 2u" "MemberCount = 65535u" "${reason}")
reject_change("${c}" "Channel = 3u" "Channel = 7u" "${reason}")
# The other FULL channel still has the correct bus but no matching Nm row.
reject_change("${c}" "Channel = 3u" "Channel = 9u" "Invalid NM path")
reject_change("${h}" "BUS_HANDLE 7u" "BUS_HANDLE 3u" "${reason}")
# A signed value must not narrow to the valid handle 7.
reject_change("${h}" "BUS_HANDLE 7u" "BUS_HANDLE (-249LL)" "Invalid ComM bus")
reject_change("${c}" ".FullNm = TRUE" ".FullNm = TRUE, .MinFullTicks = 1u"
    "${reason}")
accept_config()
if(cross)
    reject_target("${h}" "#define AOSAR_COMM_MEMBER_COUNT 4u"
        "#define AOSAR_COMM_MEMBER_COUNT 5u"
        "Inconsistent AOSAR_COMM_MEMBER_COUNT")
    reject_target("${h}" "#define AOSAR_COMM_BUS_HANDLE 7u"
        "#define AOSAR_COMM_BUS_HANDLE 3u"
        "Inconsistent AOSAR_COMM_BUS_HANDLE")

    # The application can own ComM and share its handles with CanSM.
    # Drop native checks in both builds and restore them in the same tree.
    change("${ecu}/include/CanSM_Cfg.h" "#define CANSM_CFG_H"
        "#define CANSM_CFG_H\n#include \"ComM_Cfg.h\"")
    foreach(enabled IN ITEMS OFF ON)
        foreach(dir IN ITEMS native cross)
            execute_process(COMMAND ${configure} -B ${dir}
                "-DAOSAR_ENABLE_COMM=${enabled}" COMMAND_ERROR_IS_FATAL ANY)
        endforeach()
        accept_config()
    endforeach()
    reject_change("${c}" "Channel = 3u" "Channel = 9u" "Invalid NM path")
    accept_config()
endif()

# Keep Rx and Tx on the same valid controller and change only its network.
# Body (3) uses controller 9 and Legacy (7) uses controller 0.
set(sm "${ecu}/include/CanSM_Cfg.h")
set(networks "${ecu}/src/CanSM_Cfg.c")
set(canif "${ecu}/include/CanIf_Cfg.h")
set(frames "${ecu}/src/CanIf_Cfg.c")
change("${sm}" "CANSM_NETWORK_COUNT = 1u" "CANSM_NETWORK_COUNT = 2u")
change("${sm}" "CANSM_CONTROLLER_COUNT 1u" "CANSM_CONTROLLER_COUNT 2u")
change("${sm}" "CANSM_SINGLE_NETWORK    STD_ON" "CANSM_SINGLE_NETWORK STD_OFF")
change("${sm}" "CANSM_SINGLE_CONTROLLER STD_ON"
    "CANSM_SINGLE_CONTROLLER STD_OFF")
change("${networks}" "{ CANIF_CONTROLLER_ID }" "{ 0u, 9u }")
change("${networks}" "} };" [=[}, {
    .Handle = 3u, .ControllerCount = 1u, .BorTxConfirmationPolling = TRUE,
} };]=])
string(CONCAT counts "#define CANIF_CONTROLLER_COUNT 2u\n"
    "#define CANIF_HTH_COUNT 2u\n#define CANIF_HRH_COUNT 2u")
change("${canif}" "#define CANIF_HRH_COUNT     1u" "${counts}")
file(APPEND "${frames}" [=[
AOSAR_TABLE_CONST uint8 AOSAR_TABLE(CanIf_ControllerIds,
    CANIF_CONTROLLER_COUNT) = { 0u, 9u };
AOSAR_TABLE_CONST uint8 AOSAR_TABLE(CanIf_HohControllers,
    CANIF_HRH_COUNT + CANIF_HTH_COUNT) = { 0u, 9u, 0u, 9u };
#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(CanIf_ControllerIds, CANIF_CONTROLLER_COUNT);
AOSAR_CHECK_TABLE(CanIf_HohControllers, CANIF_HRH_COUNT + CANIF_HTH_COUNT);
#endif /* defined(AOSAR_COUNT_ROWS) */
]=])
change("${frames}" "RxPduCfg_BodyNm){\n        .Hrh = 0u"
    "RxPduCfg_BodyNm){\n        .Hrh = 1u")
change("${frames}" "TxPduCfg_BodyNm){\n        .Hth = CANIF_HTH"
    "TxPduCfg_BodyNm){\n        .Hth = 3u")
accept_config()
change("${networks}" "{ 0u, 9u }" "{ 9u, 0u }")
reject_config("Invalid NM path")
reject_config("Invalid NM path")
change("${networks}" "{ 9u, 0u }" "{ 0u, 9u }")
accept_config()
