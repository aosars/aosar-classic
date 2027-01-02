/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_memory.c
 * @brief Exercise volatile primary and user destinations via public APIs.
 */

#include "Dem.h"
#include "Aosar_Dem.h"
#include <Aosar_DemDtc_Cfg.h>
#include <Dem_Cfg.h>
#include "Rte_Dem_Type.h"
#include "SchM_Dem.h"
#include "Std_Types.h"
#include "entry_checks.h"
#include "unity.h"

void setUp(void)
{
    Dem_PreInit();
    Dem_Init(NULL_PTR);
}

void tearDown(void)
{
    Dem_Shutdown();
}

static void fail_event(uint16 id)
{
    report(id, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
}

static void restart(uint8 cycle)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(cycle));
    Dem_MainFunction();
}

#ifdef AOSAR_DEM_SIGNIFICANCE
static void test_significance(void)
{
    uint8 data[4] = { 0u };
    uint16 size = sizeof(data);
    fail_event(1u);
    fail_event(65535u);
    /* The same numeric DTC has a different classification in each origin. */
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EQUAL_UINT8(1u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(255u, data[1]);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(65535u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(2u, size);
    TEST_ASSERT_EQUAL_UINT8(0u, data[0]);
    clear(PRIMARY, GROUP_CODE);
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 1u, FALSE);
}
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */

#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
static void test_associated_id(void)
{
#if (AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN == STD_ON)
    const uint8 group[] = { 0x34u, 0x12u, 255u, 255u, 0x34u, 0x12u };
#else
    const uint8 group[] = { 0x12u, 0x34u, 255u, 255u, 0x12u, 0x34u };
#endif /* Associated ID byte order */
    uint8 data[512] = { 0u };
    uint16 size = sizeof(data);
    fail_event(1u);
    fail_event(65535u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(group), size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(group, data, sizeof(group));

    /* Zero is a real identifier in the user memory with the same code. */
    selected(SERVICE, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xfeu));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(3u, size);
    TEST_ASSERT_EQUAL_UINT8(0xfeu, data[0]);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &data[1], 2u);

    /* All 255 elements expand to two bytes, plus one selected header. */
    clear(PRIMARY, GROUP_CODE);
    fail_event(13u);
    selected(PRIMARY, URGENT);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xffu));
    uint32 total = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(515u, total);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xefu));
    size = 510u;
    TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(510u, size);
    TEST_ASSERT_EQUAL_UINT8(0xfeu, data[0]);
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(511u, size);
    TEST_ASSERT_EQUAL_UINT8(0xefu, data[0]);
    TEST_ASSERT_EACH_EQUAL_UINT8(0xffu, &data[1], 510u);
    TEST_ASSERT_EQUAL_UINT8(0u, data[511]);
}
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */

#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
static void monitor_result(uint16 id, uint8 status, uint32 first, uint32 second)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetEventStatusWithMonitorData(id, status, first, second));
}

static void group_words(const uint8 *expected)
{
    uint8 data[13];
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(1u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(data), size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, 8u);
    TEST_ASSERT_EQUAL_UINT8(255u, data[8]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, &data[9], 4u);
}

static void test_monitor_words(void)
{
    const uint8 first[] = { 0x80u, 0u, 0u, 1u, 0xffu, 0xffu, 0xffu, 0xffu };
    const uint8 second[] = { 0u, 0u, 0u, 2u, 0u, 0u, 0u, 3u };
    const uint8 zero[8] = { 0u };
    monitor_result(2u, DEM_EVENT_STATUS_FAILED, 0x80000001u, 0xffffffffu);
    Dem_MainFunction();
    group_words(first);
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetEventStatus(2u, DEM_EVENT_STATUS_PASSED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventStatusWithMonitorData(
        1u, DEM_EVENT_STATUS_FAILED, 0u, 0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventStatusWithMonitorData(
        2u, 0xffu, 0u, 0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventStatusWithMonitorData(
        65535u, DEM_EVENT_STATUS_PREFAILED, 0u, 0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventStatusWithMonitorData(
        3u, DEM_EVENT_STATUS_FAILED, 0u, 0u));
    boolean available = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventAvailable(2u, &available));
    TEST_ASSERT_TRUE(available);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventStatusWithMonitorData(
        2u, DEM_EVENT_STATUS_FAILED, 0u, 0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEnableCondition(0u, FALSE));
    available = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventAvailable(2u, &available));
    TEST_ASSERT_TRUE(available);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventStatusWithMonitorData(
        2u, DEM_EVENT_STATUS_PASSED, 0u, 0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEnableCondition(0u, TRUE));
    group_words(first);
    monitor_result(2u, DEM_EVENT_STATUS_PREFAILED, 2u, 3u);
    group_words(second);
    monitor_result(65535u, DEM_EVENT_STATUS_FAILED, 3u, 2u);
    Dem_MainFunction();
    uint8 user[8];
    uint16 size = sizeof(user);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(65535u, 2u, user, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(user), size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(second, user, size);
    clear(SERVICE, GROUP_CODE);
    group_words(second);
    report(1u, DEM_EVENT_STATUS_FAILED);
    group_words(zero);
}

static void test_timer_words(void)
{
    monitor_result(13u, DEM_EVENT_STATUS_PREFAILED, 0u, 0x12345678u);
    Dem_MainFunction();
    Dem_MainFunction();
    memory(PRIMARY, 0u, FALSE);
    Dem_MainFunction();
    memory(PRIMARY, 1u, FALSE);
    uint8 data[1020];
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(13u, 0xefu, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(data), size);
    const uint8 sample[] = { 0x12u, 0x34u, 0x56u, 0x78u };
    for (uint32 i = 0u; i < sizeof(data); i += 4u) {
        TEST_ASSERT_EQUAL_UINT8_ARRAY(sample, &data[i], 4u);
    }
}
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */

static void test_origins(void)
{
    Dem_DTCSeverityType mask = 0xffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetDTCSeverityAvailabilityMask(0u, &mask));
    TEST_ASSERT_EQUAL_UINT8(0u, mask);
    TEST_ASSERT_EQUAL_UINT8(DEM_DTC_TRANSLATION_ISO14229_1,
                            Dem_GetTranslationType(0u));
    memory(PRIMARY, 0u, FALSE);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    memory(PRIMARY, 0u, FALSE);
    Dem_MainFunction();
    memory(PRIMARY, 1u, FALSE);
    memory(SERVICE, 1u, FALSE);
    resident(GROUP_CODE, TRUE);
    uint8 data[4] = { 0u };
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventFreezeFrameDataEx(1u, 1u, 0x123u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EQUAL_UINT8(0u, data[0]);
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(1u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EQUAL_UINT8(0u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(
        (Aosar_DemDtcs[1].AttributesIndex == 3u) ? 128u : 255u, data[1]);
#else
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventExtendedDataRecordEx(1u, 2u, data, &size));
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
    fail_event(2u);
    memory(PRIMARY, 1u, FALSE);
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    memory(SERVICE, 0u, FALSE);
    memory(PRIMARY, 1u, FALSE);
    clear(PRIMARY, GROUP_CODE);
    memory(PRIMARY, 0u, FALSE);
}

static void test_confirmation(void)
{
    fail_event(1u);
    memory(PRIMARY, 0u, FALSE);
    chronology(0u, 0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    Dem_MainFunction();
    memory(PRIMARY, 1u, FALSE);
    resident(GROUP_CODE, TRUE);
    fail_event(11u);
    memory(PRIMARY, 1u, TRUE);
    resident(SINGLE, FALSE);
    chronology(GROUP_CODE, GROUP_CODE, GROUP_CODE, GROUP_CODE);
    restart(0u);
    report(11u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    fail_event(11u);
    resident(SINGLE, TRUE);
    resident(GROUP_CODE, FALSE);
}

/* Equal priority protects a tested entry, even if passive. A full
 * memory alone is not an overflow, and a single clear cannot reset it. */
static void test_one_slot(void)
{
    fail_event(65535u);
    fail_event(1u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    memory(PRIMARY, 1u, FALSE);
    fail_event(11u);
    memory(PRIMARY, 1u, TRUE);
    resident(GROUP_CODE, TRUE);
    resident(SINGLE, FALSE);
    restart(0u);
    report(11u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    fail_event(11u);
    const boolean replace =
        Aosar_DemMemories[0].Displacement != AOSAR_DEM_DISPLACEMENT_NONE;
    resident(GROUP_CODE, !replace);
    resident(SINGLE, replace);
    fail_event(13u);
    resident(URGENT, replace);
    resident(SINGLE, FALSE);
    resident(GROUP_CODE, !replace);
    clear(PRIMARY, replace ? URGENT : GROUP_CODE);
    memory(PRIMARY, 0u, TRUE);
    memory(SERVICE, 1u, FALSE);
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    memory(PRIMARY, 0u, TRUE);
    fail_event(65535u);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 1u, FALSE);
}

static void test_record_ranges(void)
{
    fail_event(13u);
    fail_event(65535u);
    uint8 data[256] = { 0u };
    uint16 size = sizeof(data);
    uint32 total = 0u;
    selected(PRIMARY, URGENT);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xfeu));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(4u, total);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(0x90u, data[0]);
    TEST_ASSERT_EQUAL_UINT16(2u, size);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(0x9fu, data[0]);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xefu));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(256u, total);
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(256u, size);
    TEST_ASSERT_EQUAL_UINT8(0xefu, data[0]);
    TEST_ASSERT_EACH_EQUAL_UINT8(1u, &data[1], 255u);
    selected(SERVICE, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xffu));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(5u, total);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(2u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(0xfeu, data[0]);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xfeu));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(0xfeu, data[0]);
    TEST_ASSERT_EQUAL_UINT16(2u, size);
}

static void test_lower_priority(void)
{
    fail_event(13u);
    uint8 data[256] = { 0u };
    uint16 size = 254u;
    TEST_ASSERT_EQUAL_UINT8(
        DEM_BUFFER_TOO_SMALL,
        Dem_GetEventExtendedDataRecordEx(13u, 0xefu, data, &size));
    TEST_ASSERT_EQUAL_UINT16(254u, size);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, data, sizeof(data));
    size = 255u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(13u, 0xefu, data, &size));
    TEST_ASSERT_EQUAL_UINT16(255u, size);
    TEST_ASSERT_EACH_EQUAL_UINT8(1u, data, size);
    TEST_ASSERT_EQUAL_UINT8(0u, data[255]);
    report(13u, DEM_EVENT_STATUS_PASSED);
    restart(255u);
    fail_event(1u);
    resident(URGENT, TRUE);
    resident(GROUP_CODE, FALSE);
    memory(PRIMARY, 1u, TRUE);
}

static void test_members(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    fail_event(2u);
    fail_event(13u);
    resident(GROUP_CODE, FALSE);
    resident(URGENT, TRUE);
    for (uint16 id = 1u; id <= 2u; ++id) {
        uint8 bits = 0u;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(id, &bits));
#ifdef AOSAR_DEM_DTC_AGING_COUNT
        TEST_ASSERT_BITS(0x7fu, 0x03u, bits);
#else
        TEST_ASSERT_EQUAL_UINT8(0x23u, bits);
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    }
    clear(PRIMARY, URGENT);
    /* TF remains set. Only pending rises for the two-trip member. */
    fail_event(1u);
    uint8 actual = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(1u, &actual));
    TEST_ASSERT_BITS(0x7fu, 0x27u, actual);
    resident(GROUP_CODE, TRUE);
    memory(PRIMARY, 1u, TRUE);
}

/* A rejected pending code can recover and fail again before confirmation. */
static void test_pending(void)
{
    fail_event(13u);
    fail_event(1u);
    resident(GROUP_CODE, FALSE);
    clear(PRIMARY, URGENT);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(1u, &bits));
    TEST_ASSERT_BITS(0x7fu, 0x26u, bits);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(1u, &bits));
    TEST_ASSERT_BITS(0x7fu, 0x27u, bits);
    resident(GROUP_CODE, TRUE);
}

#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
/* Displacement resets pending, not the number of failed lamp cycles. */
static void test_lamp_cycles(void)
{
    Dem_IndicatorStatusType lamp;
    uint8 bits = 0u;
    fail_event(11u);
    fail_event(13u);
    resident(SINGLE, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetIndicatorStatus(0u, &lamp));
    TEST_ASSERT_EQUAL_UINT8(DEM_INDICATOR_OFF, lamp);
    fail_event(11u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(11u, &bits));
    TEST_ASSERT_BITS_LOW(DEM_UDS_STATUS_WIR, bits);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetIndicatorStatus(0u, &lamp));
    TEST_ASSERT_EQUAL_UINT8(DEM_INDICATOR_OFF, lamp);
    restart(7u);
    fail_event(11u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(11u, &bits));
    TEST_ASSERT_BITS_HIGH(DEM_UDS_STATUS_WIR, bits);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetIndicatorStatus(0u, &lamp));
    TEST_ASSERT_EQUAL_UINT8(DEM_INDICATOR_BLINKING, lamp);
}
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */

/* Both orders are possible in one main period. The later entry is
 * passive. Only FULL prefers it over the older active entry. */
static void test_rank(void)
{
    const boolean full =
        Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_FULL;
    for (uint32 reverse = 0u; reverse < 2u; ++reverse) {
        const uint16 older = (reverse == 0u) ? 11u : 1u;
        const uint16 newer = (reverse == 0u) ? 1u : 11u;
        report(older, DEM_EVENT_STATUS_FAILED);
        report(newer, DEM_EVENT_STATUS_FAILED);
        report(newer, DEM_EVENT_STATUS_PASSED);
        Dem_MainFunction();
        memory(PRIMARY, 2u, FALSE);
        fail_event(13u);
        resident(URGENT, TRUE);
        resident(SINGLE, (reverse == 0u) == full);
        resident(GROUP_CODE, (reverse != 0u) == full);
        memory(PRIMARY, 2u, TRUE);
        clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    }
}

static void start_pair(void)
{
    fail_event(1u);
    fail_event(11u);
}

static void check_survivor(boolean group)
{
    Dem_MainFunction();
    memory(PRIMARY, 2u, FALSE);
    fail_event(13u);
    resident(URGENT, TRUE);
    resident(SINGLE, !group);
    resident(GROUP_CODE, group);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
}

static void test_locked_victim(void)
{
    fail_event(1u);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    fail_event(11u);
    memory(PRIMARY, 2u, FALSE);
    fail_event(13u);
    memory(PRIMARY, 2u, TRUE);
    resident(GROUP_CODE, TRUE);
    resident(SINGLE, FALSE);
    resident(URGENT, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
}

static void test_occurrence_time(void)
{
    chronology(0u, 0u, 0u, 0u);
    fail_event(65535u);
    chronology(0u, 0u, 0u, 0u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    chronology(0u, 0u, 0u, 0u);
    Dem_MainFunction();
    chronology(GROUP_CODE, GROUP_CODE, 0u, 0u);
    fail_event(11u);
    chronology(GROUP_CODE, SINGLE, SINGLE, SINGLE);

    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCFilter(0u, 0u, DEM_DTC_FORMAT_UDS,
                                                  PRIMARY, FALSE, 0u, FALSE));
    /* Confirmation alone leaves the most recent failure unchanged. */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    Dem_MainFunction();
    chronology(GROUP_CODE, SINGLE, SINGLE, GROUP_CODE);
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    chronology(SINGLE, SINGLE, SINGLE, SINGLE);
    selected(PRIMARY, SINGLE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    chronology(0u, 0u, 0u, 0u);
    memory(PRIMARY, 2u, FALSE);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
    chronology(GROUP_CODE, GROUP_CODE, GROUP_CODE, GROUP_CODE);
    selected(PRIMARY, SINGLE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
    selected(PRIMARY, GROUP_CODE);
    chronology(GROUP_CODE, SINGLE, SINGLE, GROUP_CODE);
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    uint32 code = 0u;
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTC(0u, &code, &bits));
    TEST_ASSERT_EQUAL_UINT32(SINGLE, code);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_BITS(9u, 9u, bits);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    chronology(GROUP_CODE, SINGLE, SINGLE, GROUP_CODE);
    fail_event(1u);
    chronology(GROUP_CODE, GROUP_CODE, SINGLE, GROUP_CODE);
    fail_event(2u);
    chronology(GROUP_CODE, GROUP_CODE, SINGLE, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));

    clear(SERVICE, GROUP_CODE);
    chronology(GROUP_CODE, GROUP_CODE, SINGLE, GROUP_CODE);
    clear(PRIMARY, GROUP_CODE);
    chronology(SINGLE, SINGLE, SINGLE, SINGLE);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    chronology(0u, 0u, 0u, 0u);
}

static void test_recency(void)
{
    start_pair();
    report(2u, DEM_EVENT_STATUS_FAILED);
    check_survivor(FALSE);
    /* Member 2 overlaps member 1. Combined TF never falls. */
    start_pair();
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    check_survivor(FALSE);
    for (uint16 id = 1u; id <= 2u; ++id) {
        start_pair();
        report(1u, DEM_EVENT_STATUS_PASSED);
        report(id, DEM_EVENT_STATUS_FAILED);
        check_survivor(TRUE);
        start_pair();
        report(1u, DEM_EVENT_STATUS_PASSED);
        Dem_MainFunction();
        report(id, DEM_EVENT_STATUS_FAILED);
        check_survivor(TRUE);
    }
}

static void requalify(uint16 id)
{
    report(id, DEM_EVENT_STATUS_PASSED);
    report(id, DEM_EVENT_STATUS_FAILED);
}

/* Order by the last real combined TF rise in the current batch. */
static void test_interleaved(void)
{
    start_pair();
    report(1u, DEM_EVENT_STATUS_FAILED);
    requalify(11u);
    requalify(1u);
    check_survivor(TRUE);
    start_pair();
    requalify(1u);
    requalify(11u);
    requalify(1u);
    check_survivor(TRUE);
    start_pair();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 2u));
    requalify(11u);
    requalify(1u);
    check_survivor(TRUE);
    start_pair();
    requalify(1u);
    requalify(11u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    check_survivor(FALSE);
    /* Requeue the middle request without losing either neighbour. */
    start_pair();
    report(65535u, DEM_EVENT_STATUS_FAILED);
    requalify(1u);
    requalify(11u);
    requalify(1u);
    check_survivor(TRUE);
    memory(SERVICE, 1u, FALSE);
}

/* Once displaced, a later request in this batch cannot reuse the old
 * pending status to displace the untested peer. A fresh report can. */
static void test_displaced_request(void)
{
    start_pair();
    restart(7u);
    report(13u, DEM_EVENT_STATUS_FAILED);
    requalify(1u);
    Dem_MainFunction();
    memory(PRIMARY, 2u, TRUE);
    resident(URGENT, TRUE);
    resident(GROUP_CODE, FALSE);
    resident(SINGLE, TRUE);
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(1u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x23u, bits);
    fail_event(1u);
    resident(GROUP_CODE, TRUE);
    resident(SINGLE, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(1u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x27u, bits);
}

/* An active 255 loses to a passive 128 in either admission order. */
static void test_priority(void)
{
    start_pair();
    report(1u, DEM_EVENT_STATUS_PASSED);
    check_survivor(TRUE);
    fail_event(11u);
    fail_event(1u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    check_survivor(TRUE);
}

static void test_fdc(void)
{
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    memory(PRIMARY, 0u, FALSE);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    memory(PRIMARY, 2u, FALSE);
    resident(SINGLE, TRUE);
    resident(GROUP_CODE, TRUE);
    chronology(0u, 0u, 0u, 0u);
    /* Event 11 qualifies on the third tick, after the explicit report. */
    fail_event(1u);
    chronology(GROUP_CODE, SINGLE, SINGLE, SINGLE);
    fail_event(11u);
    memory(PRIMARY, 2u, FALSE);
    fail_event(13u);
    memory(PRIMARY, 2u, TRUE);
}

#ifdef AOSAR_DEM_DTC_AGING_COUNT
/* An unsuccessful insertion cannot age. Retiring the resident frees its
 * slot but leaves overflow set until this origin is cleared explicitly. */
static void test_aging_release(void)
{
    fail_event(11u);
    fail_event(1u);
    memory(PRIMARY, 1u, TRUE);
    resident(GROUP_CODE, FALSE);
    restart(7u);
    report(11u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    resident(SINGLE, TRUE);
    restart(0u);
    resident(SINGLE, FALSE);
    memory(PRIMARY, 0u, TRUE);
    chronology(0u, 0u, 0u, 0u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    fail_event(1u);
    resident(GROUP_CODE, TRUE);
    memory(PRIMARY, 1u, TRUE);
}
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */

static void test_full_range(void)
{
    report(65535u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    for (uint16 key = 22u; key <= 274u; ++key) {
        report(key, DEM_EVENT_STATUS_FAILED);
    }
    Dem_MainFunction();
    memory(PRIMARY, 255u, FALSE);
    memory(SERVICE, 1u, FALSE);
    resident(SINGLE, TRUE);
    resident(0x123553u, TRUE);
    chronology(SINGLE, 0x123553u, SINGLE, 0x123553u);
    /* The second member fills confirmation rank 255 without a TF rise. */
    fail_event(2u);
    chronology(SINGLE, 0x123553u, SINGLE, GROUP_CODE);
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    selected(PRIMARY, SINGLE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    selected(PRIMARY, 0x123553u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    chronology(GROUP_CODE, 0x123552u, 0x123457u, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    fail_event(13u);
    memory(PRIMARY, 255u, TRUE);
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    /* Displacement does not release suppression. The aging helper uses
     * the public status query, so reveal the code before checking its slot. */
    selected(PRIMARY, SINGLE);
    boolean hidden = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCSuppression(0u, &hidden));
    TEST_ASSERT_TRUE(hidden);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    resident(SINGLE, FALSE);
    resident(URGENT, TRUE);
    resident(GROUP_CODE, TRUE);
    chronology(GROUP_CODE, URGENT, 0x123457u, GROUP_CODE);
    clear(PRIMARY, 0x123553u);
    chronology(GROUP_CODE, URGENT, 0x123457u, GROUP_CODE);
    memory(PRIMARY, 254u, TRUE);
    report(11u, DEM_EVENT_STATUS_PASSED);
    fail_event(11u);
    memory(PRIMARY, 255u, TRUE);
    resident(SINGLE, TRUE);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 1u, FALSE);
}

#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
#include "clear_allowed.h"
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */

#ifdef AOSAR_DEM_UNAVAILABLE_EVENT_COUNT
static void availability(uint16 id, boolean expected)
{
    boolean value = !expected;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventAvailable(id, &value));
    TEST_ASSERT_EQUAL(expected, value);
}

static void test_excluded_events(void)
{
    availability(1u, TRUE);
    availability(3u, FALSE);
    availability(12u, FALSE);
    availability(65533u, FALSE);
    availability(65534u, TRUE);
    availability(65535u, TRUE);
    uint8 byte = 0x5au;
    uint16 size = 1u;
    sint8 fdc = 42;
    uint32 dtc = 42u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(3u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetMonitorStatus(3u, &byte));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetMonitorStatus(3u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventUdsStatus(3u, &byte));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventStatus(3u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFaultDetectionCounter(3u, &fdc));
    TEST_ASSERT_EQUAL_INT8(42, fdc);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDebouncingOfEvent(3u, &byte));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventDebounceStatus(
        3u, DEM_DEBOUNCE_STATUS_RESET));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetWIRStatus(3u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventConfirmationThresholdCounter(3u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetDTCOfEvent(3u, DEM_DTC_FORMAT_UDS, &dtc));
    TEST_ASSERT_EQUAL_UINT32(42u, dtc);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetEventExtendedDataRecordEx(3u, 1u, &byte, &size));
    TEST_ASSERT_EQUAL_UINT16(1u, size);
    TEST_ASSERT_EQUAL_UINT8(0x5au, byte);
    Dem_MainFunction();
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 0u, FALSE);
}

static void test_variant_visibility(void)
{
    selected(SERVICE, URGENT);
    uint8 value = 0xa5u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCSelectionResult(0u));
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    boolean suppressed = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCSuppression(0u, &suppressed));
    TEST_ASSERT_FALSE(suppressed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCSuppression(0u, &suppressed));
    TEST_ASSERT_TRUE(suppressed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCSuppression(0u, &suppressed));
    TEST_ASSERT_FALSE(suppressed);
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetStatusOfDTC(0u, &value));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetFunctionalUnitOfDTC(0u, &value));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetSeverityOfDTC(&value, 0u));
    TEST_ASSERT_EQUAL_UINT8(0xa5u, value);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCFilter(0u, 0u, DEM_DTC_FORMAT_UDS,
                                                  SERVICE, FALSE, 0u, FALSE));
    uint16 count = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNumberOfFilteredDTC(0u, &count));
    TEST_ASSERT_EQUAL_UINT16(1u, count);
    availability(65535u, TRUE);
    availability(12u, FALSE);
    uint32 code = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTC(0u, &code, &value));
    TEST_ASSERT_EQUAL_UINT32(GROUP_CODE, code);
    selected(PRIMARY, URGENT);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &value));
    selected(PRIMARY, GROUP_CODE);
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    availability(1u, TRUE);
    fail_event(1u);
    availability(2u, TRUE);
    memory(PRIMARY, 1u, FALSE);
}
#endif /* defined(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) */

#ifdef AOSAR_DEM_EVENT_AVAILABILITY
#include <Dem_Externals.h>

static unsigned eventChanges;
static unsigned codeChanges;
static unsigned initializations;
static uint8 oldByte;
static uint8 newByte;
static uint8 initReason;

Std_ReturnType App_DemGeneralTriggerOnEventUdsStatus(
    Dem_EventIdType id, Dem_UdsStatusByteType before, Dem_UdsStatusByteType after)
{
    boolean active = FALSE;
    uint8 bits = 0xa5u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventAvailable(id, &active));
    if (active) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(id, &bits));
        TEST_ASSERT_EQUAL_UINT8(after, bits);
    } else {
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventUdsStatus(id, &bits));
        TEST_ASSERT_EQUAL_UINT8(0xa5u, bits);
        TEST_ASSERT_EQUAL_UINT8(0u, after);
    }
    ++eventChanges;
    oldByte = before;
    newByte = after;
    return E_OK;
}

Std_ReturnType App_DemTriggerOnDTCStatus(uint32 code,
                                        Dem_UdsStatusByteType before,
                                        Dem_UdsStatusByteType after)
{
    (void)code;
    TEST_ASSERT_NOT_EQUAL(before, after);
    ++codeChanges;
    return E_OK;
}

Std_ReturnType Log_DemTriggerOnDTCStatus(uint32 code,
                                        Dem_UdsStatusByteType before,
                                        Dem_UdsStatusByteType after)
{
    (void)code;
    (void)before;
    (void)after;
    return E_OK;
}

Std_ReturnType App_DemInitMonitorForService(Dem_InitMonitorReasonType reason)
{
    availability(65535u, TRUE);
    ++initializations;
    initReason = reason;
    return E_OK;
}

static void toggle(uint16 id, boolean available)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(id, available));
    availability(id, !available);
    Dem_MainFunction();
    availability(id, available);
}

static void test_availability_queue(void)
{
    availability(1u, TRUE);
    availability(2u, FALSE);
    availability(65535u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(3u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(3u, FALSE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(2u, DEM_EVENT_STATUS_FAILED));
    eventChanges = 0u;
    initializations = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(65535u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(65535u, FALSE));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, eventChanges);
    TEST_ASSERT_EQUAL_UINT(0u, initializations);
    toggle(65535u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(0u, oldByte);
    TEST_ASSERT_EQUAL_UINT8(0x50u, newByte);
    TEST_ASSERT_EQUAL_UINT(1u, initializations);
    TEST_ASSERT_EQUAL_UINT8(DEM_INIT_MONITOR_REENABLED, initReason);
    toggle(65535u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(0x50u, oldByte);
    TEST_ASSERT_EQUAL_UINT8(0u, newByte);
    restart(255u);
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    availability(65535u, FALSE);
    TEST_ASSERT_EQUAL_UINT(2u, eventChanges);
    TEST_ASSERT_EQUAL_UINT(1u, initializations);
}

static void test_availability_combined(void)
{
    selected(PRIMARY, GROUP_CODE);
    uint8 bits = 0u;
    codeChanges = 0u;
    toggle(2u, TRUE);
    toggle(1u, FALSE);
    TEST_ASSERT_EQUAL_UINT(0u, codeChanges);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x50u, bits);
    toggle(2u, FALSE);
    TEST_ASSERT_EQUAL_UINT(1u, codeChanges);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_ClearDTC(0u));
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    boolean flag = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCSuppression(0u, &flag));
    TEST_ASSERT_FALSE(flag);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    toggle(1u, TRUE);
    TEST_ASSERT_EQUAL_UINT(2u, codeChanges);
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits));
    selected(SERVICE, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetStatusOfDTC(0u, &bits));
    toggle(65535u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0u, bits);
}

static void test_availability_faults(void)
{
    toggle(2u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(2u, FALSE));
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(1u, FALSE));
    Dem_MainFunction();
    availability(2u, TRUE);
    memory(PRIMARY, 1u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(2u, FALSE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(1u, FALSE));
    decide(PRIMARY, GROUP_CODE, 0u, 3u, E_OK);
    toggle(2u, FALSE);
    decide(PRIMARY, GROUP_CODE, 2u, 1u, E_OK);
    availability(2u, FALSE);
    toggle(11u, FALSE);
    toggle(13u, FALSE);
    decide(PRIMARY, DEM_DTC_GROUP_ALL_DTCS, 1u, 1u, DEM_CLEAR_FAILED);
    denyMask = 0u;

    /* A DTC-less event still has protected status and an explicit WIR. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(21u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(21u, FALSE));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(21u, FALSE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(21u, FALSE));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(21u, FALSE));
    fail_event(21u);
    availability(21u, TRUE);
    report(21u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(21u, FALSE));
}

static void test_availability_progress(void)
{
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(1u, FALSE));
    toggle(11u, FALSE);
    sint8 fdc = 42;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFaultDetectionCounter(1u, &fdc));
    TEST_ASSERT_EQUAL_INT8(42, fdc);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetMonitorStatus(1u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetWIRStatus(1u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    restart(0u);
    Dem_MainFunction();
    memory(PRIMARY, 0u, FALSE);
    toggle(1u, TRUE);
    toggle(11u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(11u, &fdc));
    TEST_ASSERT_EQUAL_INT8(0, fdc);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(1u, &fdc));
    TEST_ASSERT_EQUAL_INT8(0, fdc);
}

static void test_availability_startup(void)
{
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(65535u, TRUE));
    Dem_Init(NULL_PTR);
    availability(65535u, FALSE);
    initializations = 0u;
    Dem_MainFunction();
    availability(65535u, TRUE);
    TEST_ASSERT_EQUAL_UINT(1u, initializations);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(1u, FALSE));
    eventChanges = 0u;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(1u, eventChanges);
    Dem_Init(NULL_PTR);
    availability(1u, TRUE);
    availability(65535u, FALSE);
}
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */

#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
#include <Dem_Externals.h>

static unsigned storageCalls;
static uint8 storageReason;

Std_ReturnType App_DemInitMonitorForService(Dem_InitMonitorReasonType reason)
{
    ++storageCalls;
    storageReason = reason;
    return E_OK;
}

static void storage(uint8 id, boolean value)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(id, value));
}

static void event_bits(uint16 id, uint8 expected)
{
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(id, &bits));
    TEST_ASSERT_EQUAL_UINT8(expected, bits);
}

static void test_storage_status(void)
{
#if (AOSAR_DEM_STORAGE_CONDITION_COUNT) == 32u
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetStorageCondition(32u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetStorageCondition(255u, FALSE));
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetStorageCondition(0u, TRUE));
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    event_bits(65535u, 0x23u);
    memory(SERVICE, 0u, FALSE);
#endif /* Invalid calls with DET off */
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_DebouncingStateType state = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDebouncingOfEvent(1u, &state));
    TEST_ASSERT_EQUAL_UINT8(DEM_FINALLY_DEFECTIVE | DEM_TEST_COMPLETE, state);
    storage(0u, TRUE);
    Dem_MainFunction();
    event_bits(1u, 0x23u);
    memory(PRIMARY, 0u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDebouncingOfEvent(1u, &state));
    TEST_ASSERT_BITS_HIGH(DEM_DTR_UPDATE, state);

    /* A new result qualifies even with TF high. Closing the condition
     * before the task cannot revoke that result. */
    report(1u, DEM_EVENT_STATUS_FAILED);
    storage(0u, FALSE);
    Dem_MainFunction();
    event_bits(1u, 0x27u);
    resident(GROUP_CODE, TRUE);
    clear(PRIMARY, GROUP_CODE);
    fail_event(1u);
    event_bits(1u, 0x23u);
    memory(PRIMARY, 0u, FALSE);
}

static void test_storage_confirmation(void)
{
    storage(0u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 3u));
    fail_event(1u);
    restart(0u);
    storage(0u, FALSE);
    fail_event(1u);
    event_bits(1u, 0x27u);
    restart(0u);
    /* The blocked cycle did not add a trip to the old pending bit. */
    storage(0u, TRUE);
    fail_event(1u);
    event_bits(1u, 0x27u);
    restart(0u);
    fail_event(1u);
    event_bits(1u, 0x2fu);
    storage(0u, FALSE);
    fail_event(1u);
    event_bits(1u, 0x2fu);
    resident(GROUP_CODE, TRUE);
}

static void test_storage_timer(void)
{
    storage(1u, TRUE);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    storage(1u, FALSE);
    Dem_MainFunction();
    Dem_MainFunction();
    event_bits(11u, 0x23u);
    resident(SINGLE, FALSE);
    storage(1u, TRUE);
    fail_event(11u);
    event_bits(11u, 0x2fu);
    resident(SINGLE, TRUE);
}

static void test_storage_limit(void)
{
    storage(0u, TRUE);
    fail_event(1u);
    restart(0u);
    storage(0u, FALSE);
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    Dem_MainFunction();
    event_bits(1u, 0x27u);
    storage(0u, TRUE);
    Dem_MainFunction();
    event_bits(1u, 0x27u);
    fail_event(1u);
    event_bits(1u, 0x2fu);
}

/* Exercise every sequence of eight eligible or blocked failures.
 * Changing the condition after qualification must not move a trip. */
static void test_storage_sequences(void)
{
    for (uint32 run = 0u; run < 256u; ++run) {
        Dem_Shutdown();
        setUp();
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Dem_SetEventConfirmationThresholdCounter(1u, 3u));
        uint32 trips = 0u;
        for (uint32 i = 0u; i < 8u; ++i) {
            const boolean allowed = (run & ((uint32)1u << i)) != 0u;
            storage(0u, allowed);
            report(1u, DEM_EVENT_STATUS_FAILED);
            storage(0u, !allowed);
            Dem_MainFunction();
            if (allowed) {
                ++trips;
            }
            event_bits(1u, (trips >= 3u) ? 0x2fu
                                         : ((trips > 0u) ? 0x27u : 0x23u));
            resident(GROUP_CODE, trips > 0u);
            restart(0u);
        }
    }
}

/* Two independent primary members and a two-condition user event. */
static void test_storage_masks(void)
{
    const uint8 last = AOSAR_DEM_STORAGE_CONDITION_COUNT - 1u;
    for (uint32 mask = 0u; mask < 8u; ++mask) {
        Dem_Shutdown();
        setUp();
        const boolean low = (mask & 1u) != 0u;
        const boolean high = (mask & 4u) != 0u;
        const boolean user = (mask & 3u) == 3u;
        storage(0u, low);
        storage(1u, (mask & 2u) != 0u);
        storage(last, high);
        report(1u, DEM_EVENT_STATUS_FAILED);
        report(2u, DEM_EVENT_STATUS_FAILED);
        fail_event(65535u);
        event_bits(1u, low ? 0x27u : 0x23u);
        event_bits(2u, high ? 0x2fu : 0x23u);
        event_bits(65535u, user ? 0x2fu : 0x23u);
        memory(SERVICE, user ? 1u : 0u, FALSE);
        memory(PRIMARY, (low || high) ? 1u : 0u, FALSE);
    }
}

static void test_storage_combined(void)
{
    const uint8 last = AOSAR_DEM_STORAGE_CONDITION_COUNT - 1u;
    storage(last, FALSE);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    storage(last, TRUE);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event_bits(1u, 0x23u);
    event_bits(2u, 0x2fu);
    resident(GROUP_CODE, TRUE);
    fail_event(11u);
    memory(PRIMARY, 1u, FALSE);
    resident(SINGLE, FALSE);
    clear(PRIMARY, GROUP_CODE);
    storage(0u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEnableCondition(0u, FALSE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEnableCondition(0u, TRUE));
    fail_event(1u);
    resident(GROUP_CODE, TRUE);
}

static void test_storage_monitor(void)
{
    storageCalls = 0u;
    storage(0u, TRUE);
    storage(1u, TRUE);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, storageCalls);
    storage(0u, FALSE);
    storage(1u, FALSE);
    report(65535u, DEM_EVENT_STATUS_PASSED);
    storage(1u, TRUE);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, storageCalls);
    storage(0u, TRUE);
    storage(0u, TRUE);
    TEST_ASSERT_EQUAL_UINT(0u, storageCalls);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, storageCalls);
    TEST_ASSERT_EQUAL_UINT8(DEM_INIT_MONITOR_STORAGE_REENABLED, storageReason);
    storage(1u, FALSE);
    fail_event(65535u);
    memory(SERVICE, 0u, FALSE);
    storage(1u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    restart(0u);
    TEST_ASSERT_EQUAL_UINT(2u, storageCalls);
    TEST_ASSERT_EQUAL_UINT8(DEM_INIT_MONITOR_RESTART, storageReason);
    fail_event(65535u);
    memory(SERVICE, 1u, FALSE);
    memory(PRIMARY, 0u, FALSE);
}

#ifdef AOSAR_DEM_COUNTER_FDC
static void test_storage_threshold(void)
{
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    memory(PRIMARY, 0u, FALSE);
    storage(0u, TRUE);
    Dem_MainFunction();
    memory(PRIMARY, 0u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventDebounceStatus(
                                      1u, DEM_DEBOUNCE_STATUS_RESET));
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    resident(GROUP_CODE, TRUE);
    event_bits(1u, 0x50u);
}
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */

int main(void)
{
    UNITY_BEGIN();
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    RUN_TEST(test_storage_status);
    RUN_TEST(test_storage_confirmation);
    RUN_TEST(test_storage_limit);
    RUN_TEST(test_storage_timer);
    RUN_TEST(test_storage_combined);
    RUN_TEST(test_storage_sequences);
    RUN_TEST(test_storage_masks);
    RUN_TEST(test_storage_monitor);
#ifdef AOSAR_DEM_COUNTER_FDC
    RUN_TEST(test_storage_threshold);
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
    return UNITY_END();
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    RUN_TEST(test_availability_queue);
    RUN_TEST(test_availability_combined);
    RUN_TEST(test_availability_faults);
    RUN_TEST(test_availability_progress);
    RUN_TEST(test_availability_startup);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef AOSAR_DEM_UNAVAILABLE_EVENT_COUNT
    RUN_TEST(test_excluded_events);
    RUN_TEST(test_variant_visibility);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
    RUN_TEST(test_monitor_words);
    RUN_TEST(test_timer_words);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
    RUN_TEST(test_clear_allowed);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
#ifdef AOSAR_DEM_SIGNIFICANCE
    RUN_TEST(test_significance);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
    RUN_TEST(test_associated_id);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
    RUN_TEST(test_origins);
    if (Aosar_DemMemories[0].Capacity == 255u) {
        RUN_TEST(test_full_range);
    } else if (Aosar_DemMemories[0].Trigger == AOSAR_DEM_TRIGGER_ON_CONFIRMED) {
        RUN_TEST(test_confirmation);
    } else if (Aosar_DemMemories[0].Capacity == 1u) {
        RUN_TEST(test_one_slot);
        RUN_TEST(test_record_ranges);
        RUN_TEST(test_lower_priority);
        if (Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_FULL) {
            RUN_TEST(test_members);
            RUN_TEST(test_pending);
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
            RUN_TEST(test_lamp_cycles);
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
            RUN_TEST(test_aging_release);
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
        }
    } else if (Aosar_DemDtcs[1].AttributesIndex == 3u) {
        RUN_TEST(test_priority);
    } else if (Aosar_DemMemories[0].Trigger ==
               AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD) {
        RUN_TEST(test_fdc);
    } else {
        RUN_TEST(test_rank);
        RUN_TEST(test_locked_victim);
        RUN_TEST(test_occurrence_time);
        RUN_TEST(test_recency);
        RUN_TEST(test_interleaved);
        RUN_TEST(test_displaced_request);
    }
    return UNITY_END();
}
