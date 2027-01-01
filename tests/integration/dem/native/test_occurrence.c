/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_occurrence.c
 * @brief Read occurrence counters only through the public extended record.
 */

#include "Dem.h"
#include <Aosar_DemDtc_Cfg.h>
#include <Dem_Cfg.h>
#include "Rte_Dem_Type.h"
#include "SchM_Dem.h"
#include "Std_Types.h"
#include "entry_checks.h"
#include "unity.h"

#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
#include "Aosar_DemNvM.h"
#include "NvM.h"
#include "status_crc.h"

#include <string.h>

#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
#define ORDER 92u
#elif (AOSAR_DEM_NVM_COUNT) == 0u
#define ORDER 55u
#else
#define ORDER 67u
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */

static uint8 image[112];
static uint8 frozen[sizeof(image)];
static unsigned writes;
static boolean rejectWrite;

Std_ReturnType Aosar_DemNvM_ReadBlock(uint16 id, uint8 *data, uint16 length)
{
    if ((id != 42u) || (data == NULL_PTR) || (length != sizeof(image))) {
        return E_NOT_OK;
    }
    (void)memcpy(data, image, sizeof(image));
    return E_OK;
}

Std_ReturnType Aosar_DemNvM_WriteBlock(uint16 id, const uint8 *data,
                                       uint16 length)
{
    if ((id != 42u) || (data == NULL_PTR) || (length != sizeof(image))) {
        return E_NOT_OK;
    }
    ++writes;
    if (rejectWrite) {
        (void)memcpy(frozen, data, sizeof(frozen));
        return E_NOT_OK;
    }
    (void)memcpy(image, data, sizeof(image));
    return E_OK;
}

#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */

static void boot(void)
{
    Dem_PreInit();
    Dem_Init(NULL_PTR);
}

void setUp(void)
{
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    (void)memset(image, 0, sizeof(image));
    writes = 0u;
    rejectWrite = FALSE;
    NvM_Init(NULL_PTR);
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    boot();
}

void tearDown(void)
{
    Dem_Shutdown();
}

/* Zero denotes absence and must leave both outputs untouched. */
static void expect_count(uint16 id, uint8 expected)
{
    uint8 data[2] = { 0x55u, 0xaau };
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        (expected == 0u) ? DEM_NO_SUCH_ELEMENT : E_OK,
        Dem_GetEventExtendedDataRecordEx(id, 1u, data, &size));
    TEST_ASSERT_EQUAL_UINT16((expected == 0u) ? 2u : 1u, size);
    TEST_ASSERT_EQUAL_UINT8((expected == 0u) ? 0x55u : expected, data[0]);
    TEST_ASSERT_EQUAL_UINT8(0xaau, data[1]);
}

static void fail_event(uint16 id)
{
    report(id, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
}

static void repeat_event(uint16 id)
{
    report(id, DEM_EVENT_STATUS_PASSED);
    report(id, DEM_EVENT_STATUS_FAILED);
}

#if (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON
static void test_reset_edges(void)
{
    fail_event(1u);
    fail_event(2u);
    expect_count(1u, 1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
    /* The other member still holds TF. No combined rise. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    fail_event(1u);
    expect_count(2u, 1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(2u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(2u));
    fail_event(1u);
    expect_count(2u, 2u);
}

static void test_combined_edges(void)
{
    const boolean tf =
        Aosar_DemMemories[0].Occurrence == AOSAR_DEM_PROCESS_OCCCTR_TF;
    report(1u, DEM_EVENT_STATUS_FAILED);
    expect_count(2u, 0u);
    Dem_MainFunction();
    fail_event(1u);
    expect_count(1u, 1u);
    repeat_event(1u);
    repeat_event(1u);
    expect_count(2u, 1u);
    Dem_MainFunction();
    expect_count(2u, tf ? 3u : 1u);
    fail_event(2u);
    repeat_event(1u);
    Dem_MainFunction();
    expect_count(1u, tf ? 3u : 1u);
    fail_event(65535u);
    repeat_event(65535u);
    Dem_MainFunction();
    clear(PRIMARY, GROUP_CODE);
    expect_count(2u, 0u);
    expect_count(65535u, 2u);
    fail_event(2u);
    expect_count(1u, 1u);
}

/* A threshold change between two rises only qualifies the latter. */
static void test_confirmation(void)
{
    const boolean tf =
        Aosar_DemMemories[0].Occurrence == AOSAR_DEM_PROCESS_OCCCTR_TF;
    fail_event(1u);
    repeat_event(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    repeat_event(1u);
    Dem_MainFunction();
    expect_count(2u, tf ? 3u : 2u);
    clear(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 2u));
    fail_event(1u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(2u);
    expect_count(1u, 2u);
}
#else
/* SWS_Dem_00536. Event 2 has its own DTC in the user memory. */
static void test_separate_entries(void)
{
    fail_event(1u);
    repeat_event(1u);
    Dem_MainFunction();
    expect_count(1u, 2u);
    expect_count(2u, 0u);
    fail_event(2u);
    memory(PRIMARY, 1u, FALSE);
    memory(SERVICE, 1u, FALSE);
    Dem_Shutdown();
    boot();
    expect_count(1u, 2u);
    expect_count(2u, 1u);

    clear(PRIMARY, GROUP_CODE);
    expect_count(1u, 0u);
    expect_count(2u, 1u);
    fail_event(1u);
    expect_count(1u, 1u);
    rejectWrite = TRUE;
    Dem_Shutdown();
    /* First primary slot, after count, overflow and key. The failed
     * write leaves 2 on disk and freezes the new entry's 1 for retry. */
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 4u]);
    TEST_ASSERT_EQUAL_UINT8(1u, frozen[ORDER + 4u]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    boot();
    expect_count(1u, 1u);
    expect_count(2u, 1u);
    clear(SERVICE, 0xffffffu);
    expect_count(1u, 1u);
    expect_count(2u, 0u);
}

/* SWS_Dem_00580. Both origins admit on TF. Only the user policy varies. */
static void test_user_confirmation(void)
{
    const boolean tf =
        Aosar_DemMemories[1].Occurrence == AOSAR_DEM_PROCESS_OCCCTR_TF;
    fail_event(1u);
    fail_event(65535u);
    repeat_event(1u);
    repeat_event(65535u);
    Dem_MainFunction();
    expect_count(1u, 2u);
    expect_count(65535u, tf ? 2u : 1u);
    Dem_Shutdown();
    boot();
    expect_count(65535u, tf ? 2u : 1u);
    report(65535u, DEM_EVENT_STATUS_PASSED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
    fail_event(65535u);
    expect_count(65535u, tf ? 3u : 2u);
    clear(SERVICE, GROUP_CODE);
    expect_count(65535u, 0u);
    expect_count(1u, 2u);
}
#endif /* (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON */

static void test_saturation(void)
{
    fail_event(11u);
    for (uint32 i = 0u; i < 253u; ++i) {
        repeat_event(11u);
    }
    Dem_MainFunction();
    expect_count(11u, 254u);
    for (uint32 i = 0u; i < 512u; ++i) {
        repeat_event(11u);
    }
    Dem_MainFunction();
    expect_count(11u, 255u);
    repeat_event(11u);
    Dem_MainFunction();
    expect_count(11u, 255u);
}

static void test_replacement(void)
{
    fail_event(11u);
    repeat_event(11u);
    Dem_MainFunction();
    fail_event(1u);
    fail_event(13u);
    expect_count(11u, 0u);
    expect_count(1u, 1u);
    expect_count(2u, (AOSAR_DEM_COMBINE_ON_STORAGE == STD_ON) ? 1u : 0u);
    clear(PRIMARY, URGENT);
    repeat_event(11u);
    Dem_MainFunction();
    expect_count(11u, 1u);
}

#ifdef AOSAR_DEM_COUNTER_FDC
static void test_preliminary(void)
{
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    expect_count(1u, 1u);
    fail_event(1u);
    expect_count(2u, 2u);
}
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */

#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
static void test_restore(void)
{
    fail_event(11u);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(AOSAR_DEM_NVM_STATE_VERSION, image[3]);
    Dem_PreInit();
    report(11u, DEM_EVENT_STATUS_FAILED);
    repeat_event(11u);
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    expect_count(11u, 2u);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 4u]);
    TEST_ASSERT_EQUAL_UINT8(2u, frozen[ORDER + 4u]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(frozen, image, sizeof(image));
    boot();
    expect_count(11u, 2u);
    const unsigned saved = writes;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(saved, writes);
    boot();
}

#if (AOSAR_DEM_NVM_COUNT) == 0u
/* The first provisional rise repeats the saved failure. The next
 * precedes confirmation, and only the last one qualifies. */
static void test_early_confirmation(void)
{
    fail_event(1u);
    Dem_Shutdown();
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_FAILED);
    repeat_event(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    repeat_event(1u);
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    expect_count(2u, 2u);
}

/* The restored previous cycle qualifies the first reduced limit.
 * A later reduction must not hide the intervening edge. */
static void test_early_limits(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 3u));
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 2u));
    repeat_event(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    repeat_event(1u);
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    expect_count(2u, 3u);
}

static void test_early_wrap(void)
{
    fail_event(1u);
    Dem_Shutdown();
    Dem_PreInit();
    for (uint32 i = 0u; i < 512u; ++i) {
        repeat_event(1u);
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    repeat_event(1u);
    repeat_event(1u);
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    expect_count(2u, 3u);
}
#endif /* (AOSAR_DEM_NVM_COUNT) == 0u */

static void test_invalid_image(void)
{
    fail_event(11u);
    fail_event(65535u);
    Dem_Shutdown();
    uint8 saved[sizeof(image)];
    (void)memcpy(saved, image, sizeof(saved));
    const uint32 offsets[] = { ORDER + 4u, ORDER + 7u, 3u };
    const uint8 values[] = { 0u, 1u, 9u };
    for (uint32 i = 0u; i < 3u; ++i) {
        (void)memcpy(image, saved, sizeof(image));
        image[offsets[i]] = values[i];
        status_crc(image);
        boot();
        memory(PRIMARY, 0u, FALSE);
        memory(SERVICE, 0u, FALSE);
        Dem_Shutdown();
    }
    boot();
}

#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
static void test_first_write(void)
{
    rejectWrite = TRUE;
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(1u, frozen[ORDER + 4u]);
    repeat_event(1u);
    Dem_MainFunction();
    expect_count(2u, 2u);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    rejectWrite = FALSE;
    fail_event(65535u);
    TEST_ASSERT_EQUAL_UINT8(0u, image[ORDER]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 12u]);
    Dem_Shutdown();
    boot();
    expect_count(2u, 2u);
    expect_count(65535u, 1u);
}

/* An immediate eviction moves the survivor's saved count, not its RAM value. */
static void test_compaction(void)
{
    fail_event(11u);
    fail_event(1u);
    repeat_event(1u);
    Dem_Shutdown();
    boot();
    repeat_event(1u);
    Dem_MainFunction();
    fail_event(13u);
    expect_count(1u, 3u);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 4u]);
    TEST_ASSERT_EQUAL_UINT8(3u, image[ORDER + 5u]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 7u]);
    Dem_Shutdown();
    boot();
    expect_count(1u, 3u);
    expect_count(13u, 1u);
}

#ifdef AOSAR_DEM_DTC_AGING_COUNT
static void test_retirement(void)
{
    fail_event(11u);
    repeat_event(11u);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_MainFunction();
    report(11u, DEM_EVENT_STATUS_PASSED);
    for (uint8 i = 0u; i < 2u; ++i) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
        Dem_MainFunction();
    }
    expect_count(11u, 0u);
    fail_event(11u);
    expect_count(11u, 1u);
}
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */

#ifdef AOSAR_DEM_CYCLE_COUNTERS
static void counts(uint16 id, uint8 last, uint8 first, uint8 failed)
{
    const uint8 expected[] = { last, first, failed, 0x55u };
    uint8 data[4] = { 0u, 0u, 0u, 0x55u };
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(id, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(3u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(data));
}

static void restart(uint8 id)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(id));
    Dem_MainFunction();
}

#ifdef AOSAR_DEM_TESTED_CYCLES
static void tested(uint16 id, uint8 last, uint8 first)
{
    const uint8 expected[] = { first, last, first };
    uint8 data[3];
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(id, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(3u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(data));
}

static void test_tested_cycles(void)
{
    uint8 data[4] = { 9u, 9u, 9u, 9u };
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventExtendedDataRecordEx(2u, 3u, data, &size));
    fail_event(1u);
    fail_event(65535u);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 3u));
    size = 3u;
    TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(3u, size);
    TEST_ASSERT_EACH_EQUAL_UINT8(9u, data, sizeof(data));
    restart(7u);
    tested(2u, 0u, 0u);
    restart(0u);
    restart(0u);
    tested(2u, 1u, 1u);
    tested(65535u, 0u, 0u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    tested(1u, 1u, 1u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(2u, DEM_EVENT_STATUS_PASSED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    restart(0u);
    tested(65535u, 1u, 1u);
    tested(2u, 2u, 2u);
    fail_event(2u);
    tested(1u, 0u, 2u);
    restart(0u);
    fail_event(1u);
    const uint8 expected[] = { 3u, 3u, 0u, 3u };
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(data));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    clear(PRIMARY, GROUP_CODE);
    tested(65535u, 1u, 1u);
    fail_event(1u);
    tested(2u, 0u, 0u);
}

static void test_tested_limits(void)
{
    fail_event(1u);
    restart(0u);
    for (uint32 i = 0u; i < 256u; ++i) {
        report(1u, DEM_EVENT_STATUS_PASSED);
        report(2u, DEM_EVENT_STATUS_PASSED);
        restart(0u);
    }
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
    Dem_Shutdown();
    boot();
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
    tested(2u, 255u, 255u);
    fail_event(1u);
    tested(1u, 0u, 255u);
}
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */

#ifdef AOSAR_DEM_NVM_CYCLE_BASE
/* DMC v26 wraps the 84-byte v10 record, before padding and CRC. */
#define ROWS 80u

static void test_saved_cycles(void)
{
    fail_event(11u);
    fail_event(1u);
    restart(0u);
    restart(0u);
    Dem_Shutdown();
    const uint8 saved[] = { 2u, 2u, 1u, 1u, 1u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, &image[ROWS + 5u], 5u);
    boot();
    counts(2u, 2u, 2u, 1u);
    tested(1u, 1u, 1u);
    fail_event(2u);
    restart(0u);
    /* The immediate write moves the saved group past the victim.
     * Its later failure and the third cycle are still deferred. */
    fail_event(13u);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, &image[ROWS], 5u);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[ROWS + 5u], 10u);
    counts(1u, 1u, 3u, 2u);
    tested(2u, 1u, 2u);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, &image[ROWS], 5u);
    const uint8 live[] = { 1u, 3u, 2u, 1u, 2u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(live, &frozen[ROWS], 5u);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(frozen, image, sizeof(image));
    boot();
    counts(2u, 1u, 3u, 2u);
    tested(1u, 1u, 2u);
    clear(PRIMARY, GROUP_CODE);
    fail_event(1u);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[ROWS], 15u);
    Dem_Shutdown();
    boot();
    tested(1u, 0u, 0u);
    restart(0u);
    tested(2u, 1u, 1u);
}

static void test_invalid_cycles(void)
{
    fail_event(1u);
    restart(0u);
    fail_event(65535u);
    Dem_Shutdown();
    uint8 saved[sizeof(image)];
    (void)memcpy(saved, image, sizeof(saved));
    const uint8 offsets[] = { 0u, 1u, 2u, 3u, 4u, 4u, 6u, 14u };
    const uint8 values[] = { 2u, 0u, 2u, 2u, 2u, 0u, 1u, 1u };
    for (uint32 i = 0u; i < sizeof(offsets); ++i) {
        (void)memcpy(image, saved, sizeof(image));
        image[ROWS + offsets[i]] = values[i];
        status_crc(image);
        boot();
        memory(PRIMARY, 0u, FALSE);
        memory(SERVICE, 0u, FALSE);
        Dem_Shutdown();
        TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[ROWS], 15u);
    }
    boot();
}
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */

static void test_cycle_counts(void)
{
    uint8 data[4] = { 9u, 9u, 9u, 9u };
    uint16 size = 3u;
    uint32 length = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventExtendedDataRecordEx(2u, 2u, data, &size));
    fail_event(1u);
    counts(2u, 0u, 0u, 0u);
    fail_event(65535u);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 2u));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &length));
    TEST_ASSERT_EQUAL_UINT32(4u, length);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(3u, size);
    TEST_ASSERT_EACH_EQUAL_UINT8(9u, data, sizeof(data));
    restart(7u);
    counts(1u, 0u, 0u, 0u);
    restart(0u);
    restart(0u);
    /* The second cycle is untested. Stale TF alone is insufficient. */
    const uint8 expected[] = { 2u, 2u, 2u, 1u };
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(data));
    counts(65535u, 0u, 0u, 0u);
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    counts(1u, 2u, 2u, 1u);
    /* Member 2 reaches its failed threshold while combined TF is high. */
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    counts(1u, 0u, 2u, 1u);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    restart(0u);
    counts(2u, 1u, 3u, 2u);
    counts(65535u, 1u, 1u, 1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    clear(PRIMARY, GROUP_CODE);
    counts(65535u, 1u, 1u, 1u);
    fail_event(1u);
    counts(1u, 0u, 0u, 0u);
}

static void test_cycle_order(void)
{
    fail_event(11u);
    restart(7u);
    fail_event(1u);
    restart(0u);
    restart(0u);
    repeat_event(11u);
    Dem_MainFunction();
    counts(11u, 0u, 1u, 1u);
    counts(1u, 2u, 2u, 1u);
    fail_event(13u);
    expect_count(1u, 0u);
    counts(13u, 0u, 0u, 0u);
    counts(11u, 0u, 1u, 1u);
#ifdef AOSAR_DEM_TESTED_CYCLES
    tested(11u, 0u, 1u);
    tested(13u, 0u, 0u);
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
    clear(PRIMARY, URGENT);
    repeat_event(1u);
    Dem_MainFunction();
    counts(2u, 0u, 0u, 0u);
#ifdef AOSAR_DEM_TESTED_CYCLES
    tested(1u, 0u, 0u);
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    Dem_Shutdown();
    boot();
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
    counts(11u, 0u, 1u, 1u);
    tested(11u, 0u, 1u);
#else
    counts(11u, 0u, 0u, 0u);
#ifdef AOSAR_DEM_TESTED_CYCLES
    tested(11u, 0u, 0u);
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
    expect_count(11u, 2u);
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
}

static void test_cycle_limits(void)
{
    for (uint32 i = 0u; i < 256u; ++i) {
        report(1u, DEM_EVENT_STATUS_FAILED);
        report(1u, DEM_EVENT_STATUS_PASSED);
        restart(0u);
    }
    counts(2u, 1u, 255u, 255u);
    for (uint32 i = 0u; i < 255u; ++i) {
        restart(0u);
    }
    counts(1u, 255u, 255u, 255u);
    fail_event(1u);
    counts(2u, 0u, 255u, 255u);
}
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */

int main(void)
{
    UNITY_BEGIN();
#ifdef AOSAR_DEM_CYCLE_COUNTERS
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
    RUN_TEST(test_saved_cycles);
    RUN_TEST(test_invalid_cycles);
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
    RUN_TEST(test_cycle_counts);
    RUN_TEST(test_cycle_order);
    RUN_TEST(test_cycle_limits);
#ifdef AOSAR_DEM_TESTED_CYCLES
    RUN_TEST(test_tested_cycles);
    RUN_TEST(test_tested_limits);
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#if (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON
    RUN_TEST(test_reset_edges);
    RUN_TEST(test_combined_edges);
    RUN_TEST(test_confirmation);
#else
    RUN_TEST(test_separate_entries);
    RUN_TEST(test_user_confirmation);
#endif /* (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON */
    RUN_TEST(test_saturation);
    RUN_TEST(test_replacement);
#ifdef AOSAR_DEM_COUNTER_FDC
    RUN_TEST(test_preliminary);
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    RUN_TEST(test_restore);
    RUN_TEST(test_invalid_image);
#if (AOSAR_DEM_NVM_COUNT) == 0u
    RUN_TEST(test_early_confirmation);
    RUN_TEST(test_early_limits);
    RUN_TEST(test_early_wrap);
#endif /* (AOSAR_DEM_NVM_COUNT) == 0u */
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
    RUN_TEST(test_first_write);
    RUN_TEST(test_compaction);
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    RUN_TEST(test_retirement);
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    return UNITY_END();
}
