/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_entries.c
 * @brief Check ordered storage through public Dem and NvM calls.
 */

#include "Dem.h"
#include "Aosar_Dem.h"
#include <Aosar_DemDtc_Cfg.h>
#include "Aosar_DemNvM.h"
#include <Aosar_DemNvM_Cfg.h>
#include <Dem_Cfg.h>
#include "NvM.h"
#include "Rte_Dem_Type.h"
#include "SchM_Dem.h"
#include "SchM_NvM.h"
#include "Std_Types.h"
#include "entry_checks.h"
#include "status_crc.h"
#include "unity.h"

#include <string.h>

/* One or two slots in primary and one in user memory, before padding. */
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
#define ORDER 92u
#elif defined(AOSAR_DEM_NVM_AGING_COUNT)
#define ORDER 80u
#elif (AOSAR_DEM_NVM_COUNT) == 0u
#define ORDER 55u
#else
#define ORDER 67u
#endif /* AOSAR_DEM_NVM_INDICATOR_COUNT or earlier sections */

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
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
    /* Keep the preceding successful block for same-tick order checks. */
    (void)memcpy(frozen, image, sizeof(frozen));
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */
    (void)memcpy(image, data, sizeof(image));
    return E_OK;
}

static void boot(void)
{
    Dem_PreInit();
    Dem_Init(NULL_PTR);
}

void setUp(void)
{
    (void)memset(image, 0, sizeof(image));
    writes = 0u;
    rejectWrite = FALSE;
    NvM_Init(NULL_PTR);
    boot();
}

void tearDown(void)
{
    Dem_Shutdown();
}

/* A second shutdown must neither repair nor reorder the record. */
static void round_trip(void)
{
    Dem_Shutdown();
    const unsigned saved = writes;
    boot();
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(saved, writes);
    boot();
}

#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
/* Reopen exactly the first write, discarding the later shutdown. */
static void restart_first(void)
{
    uint8 first[sizeof(image)];
    (void)memcpy(first, image, sizeof(first));
    Dem_Shutdown();
    (void)memcpy(image, first, sizeof(image));
    boot();
    round_trip();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(first, image, sizeof(first));
}

#if (AOSAR_DEM_DTC_IMMEDIATE_COUNT) == 2u
/* The saved group loses its slot to event 11. When 13 displaces 11,
 * preserve the group's committed TF and lamp count unless cleared. */
static void first_chain(boolean cleared)
{
    const boolean reject = Aosar_DemImmediateDtcs[0] == 0u;
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    round_trip();
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[80]);
    const unsigned saved = writes;
    rejectWrite = reject;
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    rejectWrite = FALSE;
    TEST_ASSERT_EQUAL_UINT(saved + (reject ? 1u : 0u), writes);
    resident(SINGLE, TRUE);
    resident(GROUP_CODE, FALSE);
    if (cleared) {
        clear(PRIMARY, GROUP_CODE);
    }
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(saved + (reject ? 2u : 1u), writes);
    TEST_ASSERT_EQUAL_UINT8(3u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(0x50u, image[46]);
    restart_first();
    memory(PRIMARY, 1u, !cleared);
    resident(URGENT, TRUE);
    TEST_ASSERT_EQUAL_UINT8(cleared ? 0x50u : 0x03u, image[34]);
    TEST_ASSERT_EQUAL_UINT8(cleared ? 0u : 1u, image[80]);
    TEST_ASSERT_EQUAL_UINT8(3u, image[16]);
}

static void test_first_chain(void)
{
    first_chain(FALSE);
}

static void test_first_chain_clear(void)
{
    first_chain(TRUE);
}

/* A deferred replacement clears pending on member 1. Member 2 brings
 * the group back before shutdown. Its history explains the overflow. */
static void test_deferred_victim(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    resident(GROUP_CODE, FALSE);
    memory(PRIMARY, 2u, TRUE);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT8(0u, image[ORDER + 1u]);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 2u]);
    clear(PRIMARY, SINGLE);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    restart_first();
    memory(PRIMARY, 1u, TRUE);
    memory(SERVICE, 1u, FALSE);
    resident(GROUP_CODE, TRUE);
    resident(URGENT, FALSE);
}
#else
static void test_ordered_first(void)
{
    /* Event 11 waits until shutdown. Only 1 and 2 share the first write. */
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    memory(PRIMARY, 2u, FALSE);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER]);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(3u, image[16]);
    TEST_ASSERT_EQUAL_UINT8(3u, image[20]);
    uint8 primary[sizeof(image)];
    (void)memcpy(primary, image, sizeof(primary));
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    /* All rows before the service event, including counters and UDS. */
#ifdef AOSAR_DEM_NVM_AGING_COUNT
    TEST_ASSERT_EQUAL_UINT8_ARRAY(primary, image, 68u);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&primary[74], &image[74], 4u);
#else
    TEST_ASSERT_EQUAL_UINT8_ARRAY(primary, image, 62u);
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&primary[80], &image[80], 10u);
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&primary[ORDER], &image[ORDER], 6u);
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 6u]);
    TEST_ASSERT_EQUAL_UINT8(4u, image[ORDER + 8u]);
    restart_first();
    memory(PRIMARY, 1u, FALSE);
    memory(SERVICE, 1u, FALSE);
    resident(GROUP_CODE, TRUE);
    resident(SINGLE, FALSE);
    const unsigned before = writes;
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(before, writes);
    clear(PRIMARY, GROUP_CODE);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
    restart_first();
    memory(PRIMARY, 1u, FALSE);
    memory(SERVICE, 1u, FALSE);
}

/* One tick, two first writes. The DTC list is sorted in the opposite
 * order. Rejection cannot commit an overflow or retry another code. */
static void test_first_rollback(void)
{
    rejectWrite = TRUE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(2u, frozen[ORDER + 2u]);
    chronology(GROUP_CODE, GROUP_CODE, 0u, 0u);
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
    /* A failed first write leaves the combined record live in RAM. */
    uint8 data[4] = { 0u };
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EQUAL_UINT8(255u, data[1]);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
    rejectWrite = FALSE;
    report(65535u, DEM_EVENT_STATUS_FAILED);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    TEST_ASSERT_EQUAL_UINT8(0u, frozen[ORDER]);
    TEST_ASSERT_EQUAL_UINT8(4u, frozen[ORDER + 8u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[16]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER]);
    TEST_ASSERT_EQUAL_UINT8(3u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(4u, image[ORDER + 8u]);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(4u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER]);
    TEST_ASSERT_EQUAL_UINT8(2u, frozen[ORDER]);
    TEST_ASSERT_EQUAL_UINT8(2u, frozen[ORDER + 2u]);
    uint8 shutdown[sizeof(image)];
    (void)memcpy(shutdown, frozen, sizeof(shutdown));
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(shutdown, image, sizeof(image));
    TEST_ASSERT_EQUAL_UINT(5u, writes);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER]);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 2u]);
    boot();
    chronology(GROUP_CODE, URGENT, 0u, 0u);
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
    uint8 restored[4] = { 0u };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(1u, 2u, restored, &size));
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(data, restored, size);
    TEST_ASSERT_EQUAL_UINT(5u, writes);
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
    memory(PRIMARY, 2u, FALSE);
    memory(SERVICE, 1u, FALSE);
}

/* The old image is full, but a pending clear made room without overflow. */
static void test_first_vacancy(void)
{
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    round_trip();
    clear(PRIMARY, SINGLE);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(3u, image[ORDER + 4u]);
    restart_first();
    memory(PRIMARY, 2u, FALSE);
    resident(GROUP_CODE, TRUE);
    resident(URGENT, TRUE);
    resident(SINGLE, FALSE);
}

/* The early report waits behind initialization, even on backend failure. */
static void test_early_first(void)
{
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    rejectWrite = TRUE;
    NvM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    rejectWrite = FALSE;
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    memory(PRIMARY, 2u, FALSE);
    chronology(URGENT, SINGLE, SINGLE, SINGLE);
    restart_first();
    memory(PRIMARY, 1u, FALSE);
    resident(URGENT, TRUE);
    chronology(URGENT, URGENT, 0u, 0u);
}

#ifdef AOSAR_DEM_COUNTER_FDC
static void test_first_fdc(void)
{
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(2u, image[16]);
    TEST_ASSERT_EQUAL_UINT8(0x50u, image[34]);
    restart_first();
    resident(GROUP_CODE, TRUE);
    chronology(0u, 0u, 0u, 0u);
    const unsigned saved = writes;
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(saved, writes);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(saved + 1u, writes);
    TEST_ASSERT_EQUAL_UINT8(3u, image[16]);
    boot();
    chronology(GROUP_CODE, GROUP_CODE, 0u, 0u);
}
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */

static void test_first_competition(void)
{
    const boolean keep =
        Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_NONE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    round_trip();
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER]);
    const unsigned before = writes;
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    memory(PRIMARY, 2u, TRUE);
    resident(URGENT, !keep);
    TEST_ASSERT_EQUAL_UINT(before + (keep ? 0u : 1u), writes);
    TEST_ASSERT_EQUAL_UINT8(keep ? 0u : 1u, image[ORDER + 1u]);
    TEST_ASSERT_EQUAL_UINT8(keep ? 2u : 1u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(keep ? 1u : 3u, image[ORDER + 4u]);
    restart_first();
    memory(PRIMARY, 2u, !keep);
    resident(GROUP_CODE, keep);
    if (!keep) {
        clear(PRIMARY, SINGLE);
        const unsigned saved = writes;
        report(2u, DEM_EVENT_STATUS_FAILED);
        Dem_MainFunction();
        TEST_ASSERT_EQUAL_UINT(saved + 1u, writes);
        restart_first();
        resident(GROUP_CODE, TRUE);
        resident(URGENT, TRUE);
        resident(SINGLE, FALSE);
    }
}
#endif /* Two or three immediate codes */
#else
/* Compare the entire frozen initialization with a clean repair. */
static void test_poll_initialization(void)
{
    Dem_Shutdown();
    uint8 clean[sizeof(image)];
    (void)memcpy(clean, image, sizeof(clean));
    boot();
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    Dem_Init(NULL_PTR);
    report(11u, DEM_EVENT_STATUS_FAILED);
    rejectWrite = TRUE;
    NvM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(clean, frozen, sizeof(clean));
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER]);
    rejectWrite = FALSE;
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    round_trip();
    TEST_ASSERT_EQUAL_UINT(4u, writes);
    resident(SINGLE, TRUE);
    resident(GROUP_CODE, FALSE);
}

static void fill(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    memory(PRIMARY, 2u, FALSE);
    memory(SERVICE, 1u, FALSE);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
}

#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
static void check_active(uint8 stored, uint8 displayed)
{
#ifdef AOSAR_DEM_NVM_AGING_COUNT
    const uint8 down = (uint8)(3u - stored);
#else
    const uint8 down = 255u;
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */
    const uint8 expected[] = { displayed, displayed, down, stored };
    uint8 data[sizeof(expected)] = { 0xffu };
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(expected), size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(expected));
    selected(PRIMARY, GROUP_CODE);
    Aosar_DemAgingStatusType status;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Aosar_Dem_GetAging(&status));
    TEST_ASSERT_EQUAL_UINT8(stored, status.Up);
}

static void test_first_active(void)
{
    fill();
    check_active(0u, 0u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(2u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    /* A pass cannot erase this cycle's failure, even with bit 1 masked. */
    check_active(0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
    check_active(0u, 0u);
    report(2u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    check_active(0u, 0u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    check_active(0u, 0u);
    Dem_MainFunction();
    check_active(0u, 1u);
    /* The equal user code still awaits its own test. */
    uint8 data[2] = { 9u, 9u };
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(65535u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(0u, data[0]);
    round_trip();
    check_active(0u, 1u);
#ifdef AOSAR_DEM_NVM_AGING_COUNT
    /* Only a completed aging cycle changes Up. Preserve counts above one. */
    for (uint8 i = 1u; i <= 2u; ++i) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
        Dem_MainFunction();
        check_active(i, i);
        report(1u, DEM_EVENT_STATUS_PASSED);
        report(2u, DEM_EVENT_STATUS_PASSED);
        Dem_MainFunction();
        check_active(i, i);
    }
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    check_active(0u, 0u);
    clear(PRIMARY, GROUP_CODE);
    memory(PRIMARY, 1u, FALSE);
}
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */

static void test_extended(void)
{
    uint8 data[5] = { 9u, 9u, 9u, 9u, 9u };
    const uint8 guard[] = { 9u, 9u, 9u, 9u, 9u };
    uint16 size = 3u;
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventExtendedDataRecordEx(1u, 2u, data, &size));
    fill();
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventExtendedDataRecordEx(21u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventExtendedDataRecordEx(1u, 1u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(
        DEM_BUFFER_TOO_SMALL,
        Dem_GetEventExtendedDataRecordEx(2u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(3u, size);
    size = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        DEM_BUFFER_TOO_SMALL,
        Dem_GetEventExtendedDataRecordEx(1u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(0u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(guard, data, sizeof(guard));

    /* Member 2 never failed. Both events read the same resident entry. */
#ifdef AOSAR_DEM_NVM_AGING_COUNT
    const uint8 group[] = { 0u, 255u, 2u, 0u, 9u };
    const uint8 user[] = { 0u, 1u };
#else
    const uint8 group[] = { 0u, 255u, 255u, 0u, 9u };
    const uint8 user[] = { 0u, 255u };
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */
    selected(SERVICE, GROUP_CODE);
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(group, data, sizeof(group));
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    memory(PRIMARY, 2u, TRUE);
    if (Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_NONE) {
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Dem_GetEventExtendedDataRecordEx(1u, 2u, data, &size));
        TEST_ASSERT_EQUAL_UINT8(1u, data[0]);
    } else {
        TEST_ASSERT_EQUAL_UINT8(
            DEM_NO_SUCH_ELEMENT,
            Dem_GetEventExtendedDataRecordEx(1u, 2u, data, &size));
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Dem_GetEventExtendedDataRecordEx(13u, 0xefu, data, &size));
        TEST_ASSERT_EQUAL_UINT16(1u, size);
        TEST_ASSERT_EQUAL_UINT8(1u, data[0]);
    }
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    size = sizeof(user);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(65535u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(user), size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(user, data, sizeof(user));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventExtendedDataRecordEx(65535u, 2u, data, &size));
    memory(PRIMARY, 2u, TRUE);
}
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */

/* Drop both origins' entries and the primary overflow flag. Only the
 * shutdown image may include the new early failure. */
static void test_initialize_entries(void)
{
    fill();
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 1u]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 6u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[ORDER + 7u]);
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_InitAllNvmBlocksGetResult());
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 0u, FALSE);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[ORDER], 10u);
    memory(PRIMARY, 1u, FALSE);
    memory(SERVICE, 0u, FALSE);
    resident(SINGLE, TRUE);
    round_trip();
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    memory(PRIMARY, 1u, FALSE);
    memory(SERVICE, 0u, FALSE);
    resident(SINGLE, TRUE);
}

/* A repeated qualification moves the group ahead of the single DTC.
 * Count must neither consume the first match nor restart the list. */
static void check_order(uint32 first, uint32 second, boolean refused,
                        boolean withFdc)
{
    const uint32 order[] = { first, second, URGENT };
    const uint16 total = refused ? 3u : 2u;
    uint8 bits[3];
    for (uint16 i = 0u; i < total; ++i) {
        selected(PRIMARY, order[i]);
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits[i]));
        TEST_ASSERT_TRUE((bits[i] & DEM_UDS_STATUS_PDTC) != 0u);
    }
    for (uint8 mask = 4u; mask <= 12u; mask += 4u) {
        uint16 count = 0u;
        for (uint16 i = 0u; i < total; ++i) {
            if ((bits[i] & mask) != 0u) {
                ++count;
            }
        }
        const uint16 rotations = withFdc ? 3u : 1u;
        for (uint16 r = 0u; r < rotations; ++r) {
            TEST_ASSERT_EQUAL_UINT8(
                E_OK, Dem_SetDTCFilter(0u, (uint8)mask, DEM_DTC_FORMAT_UDS,
                                       PRIMARY, FALSE, 0u, withFdc));
            uint32 result = 0u;
            uint8 status = 0u;
            uint8 sev = 0u;
            uint8 unit = 0u;
            sint8 fdc = -1;
            for (uint16 i = 0u; i < total; ++i) {
                uint16 actual = 99u;
                TEST_ASSERT_EQUAL_UINT8(
                    E_OK, Dem_GetNumberOfFilteredDTC(0u, &actual));
                TEST_ASSERT_EQUAL_UINT16(count, actual);
                if ((bits[i] & mask) == 0u) {
                    continue;
                }
                selected(SERVICE, GROUP_CODE);
                TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetFreezeFrameRecordFilter(
                                                  0u, DEM_DTC_FORMAT_UDS));
                if (withFdc) {
                    TEST_ASSERT_EQUAL_UINT8(
                        E_NOT_OK,
                        Dem_GetNextFilteredDTCAndFDC(0u, NULL_PTR, &fdc));
                }
                const uint16 which = withFdc ? ((r + i) % 3u) : 1u;
                if (which == 0u) {
                    TEST_ASSERT_EQUAL_UINT8(
                        E_OK, Dem_GetNextFilteredDTCAndFDC(0u, &result, &fdc));
                    TEST_ASSERT_EQUAL_INT8(order[i] == GROUP_CODE ? 84 : 50,
                                           fdc);
                } else if (which == 1u) {
                    TEST_ASSERT_EQUAL_UINT8(
                        E_OK, Dem_GetNextFilteredDTC(0u, &result, &status));
                    TEST_ASSERT_EQUAL_UINT8(bits[i], status);
                } else {
                    TEST_ASSERT_EQUAL_UINT8(
                        E_OK, Dem_GetNextFilteredDTCAndSeverity(
                                  0u, &result, &status, &sev, &unit));
                    TEST_ASSERT_EQUAL_UINT8(bits[i], status);
                }
                TEST_ASSERT_EQUAL_UINT32(order[i], result);
            }
            if (withFdc) {
                TEST_ASSERT_EQUAL_UINT8(
                    DEM_NO_SUCH_ELEMENT,
                    Dem_GetNextFilteredDTCAndFDC(0u, &result, &fdc));
            }
            TEST_ASSERT_EQUAL_UINT8(
                DEM_NO_SUCH_ELEMENT,
                Dem_GetNextFilteredDTC(0u, &result, &status));
        }
    }
}

static void pending_order(uint32 first, uint32 second, boolean refused)
{
    check_order(first, second, refused, FALSE);
}

#if !defined(AOSAR_DEM_NVM_AGING_COUNT) && !defined(AOSAR_DEM_COUNTER_FDC)
/* Rotate all three readers after admission or refusal, with live counters
 * reset independently of the restored history. */
static void test_fdc_order(void)
{
    fill();
    round_trip();
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    const boolean refuse =
        Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_NONE;
    const uint16 ids[] = { 1u, 2u, 11u, 13u };
    for (uint16 i = 0u; i < 4u; ++i) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventDebounceStatus(
                                          ids[i], DEM_DEBOUNCE_STATUS_RESET));
        report(ids[i], DEM_EVENT_STATUS_PREFAILED);
    }
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    check_order(refuse ? SINGLE : URGENT, refuse ? GROUP_CODE : SINGLE, refuse,
                TRUE);
}
#endif /* Ordered entries without aging or FDC storage */

static void test_restored_order(void)
{
    fill();
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    chronology(GROUP_CODE, SINGLE, SINGLE, GROUP_CODE);
    /* v9 retains the TF order but not the later confirmation order. */
    round_trip();
    chronology(GROUP_CODE, SINGLE, GROUP_CODE, SINGLE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(2u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    chronology(GROUP_CODE, GROUP_CODE, GROUP_CODE, SINGLE);
    round_trip();
    chronology(SINGLE, GROUP_CODE, SINGLE, GROUP_CODE);
}

static void test_filter_order(void)
{
    fill();
    chronology(GROUP_CODE, SINGLE, SINGLE, SINGLE);
    pending_order(SINGLE, GROUP_CODE, FALSE);
    round_trip();
    chronology(GROUP_CODE, SINGLE, SINGLE, SINGLE);
    pending_order(SINGLE, GROUP_CODE, FALSE);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    pending_order(GROUP_CODE, SINGLE, FALSE);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    if (Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_NONE) {
        pending_order(GROUP_CODE, SINGLE, TRUE);
    } else {
        pending_order(URGENT, GROUP_CODE, FALSE);
    }
}

static void test_order_and_retry(void)
{
#if (AOSAR_DEM_DTC_COUNT) > 255u
    static const uint8 order[] = { 2u, 0u, 2u, 0u, 1u, 0u, 1u, 0u, 1u, 1u };
#else
    static const uint8 order[] = { 2u, 0u, 2u, 0u, 1u, 0u, 1u, 0u, 4u, 0u };
#endif /* (AOSAR_DEM_DTC_COUNT) > 255u */
    const boolean keep =
        Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_NONE;
    fill();
    round_trip();
    TEST_ASSERT_EQUAL_UINT8(9u, image[3]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(order, &image[ORDER], sizeof(order));
    report(13u, DEM_EVENT_STATUS_FAILED);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(order, &image[ORDER], sizeof(order));
    TEST_ASSERT_EQUAL_UINT8(1u, frozen[ORDER + 1u]);
#if (AOSAR_DEM_DTC_COUNT) > 255u
    TEST_ASSERT_EQUAL_UINT8(0u, frozen[ORDER + 4u]);
    TEST_ASSERT_EQUAL_UINT8(1u, frozen[ORDER + 5u]);
#endif /* (AOSAR_DEM_DTC_COUNT) > 255u */
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(frozen, image, sizeof(image));
    boot();
    memory(PRIMARY, 2u, TRUE);
    memory(SERVICE, 1u, FALSE);
    resident(GROUP_CODE, keep);
    resident(SINGLE, TRUE);
    resident(URGENT, !keep);
    chronology(keep ? GROUP_CODE : SINGLE, keep ? SINGLE : URGENT, SINGLE,
               SINGLE);
    clear(PRIMARY, SINGLE);
    round_trip();
    chronology(keep ? GROUP_CODE : URGENT, keep ? GROUP_CODE : URGENT, 0u, 0u);
    memory(PRIMARY, 1u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(0u, image[ORDER + 4u]);
    clear(PRIMARY, keep ? GROUP_CODE : URGENT);
    round_trip();
    memory(PRIMARY, 0u, TRUE);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    round_trip();
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 1u, FALSE);
}

/* Event 11 permits reports before Init. Only a real pass followed by
 * failure can move the oldest code, even across a stopped interval. */
static void early_failure(boolean pre_init, boolean passed)
{
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 4u]);
    if (pre_init) {
        Dem_PreInit();
    }
    if (passed) {
        report(11u, DEM_EVENT_STATUS_PASSED);
    }
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    round_trip();
    TEST_ASSERT_EQUAL_UINT8(passed ? 2u : 1u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(passed ? 1u : 2u, image[ORDER + 4u]);
    TEST_ASSERT_EQUAL_UINT(passed ? 2u : 1u, writes);
    report(13u, DEM_EVENT_STATUS_FAILED);
    round_trip();
    const boolean keep =
        Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_NONE;
    memory(PRIMARY, 2u, TRUE);
    resident(SINGLE, keep || passed);
    resident(GROUP_CODE, keep || !passed);
    resident(URGENT, !keep);
}

static void test_early_repeat(void)
{
    early_failure(TRUE, FALSE);
}

static void test_stopped_repeat(void)
{
    early_failure(FALSE, FALSE);
}

static void test_early_rise(void)
{
    early_failure(TRUE, TRUE);
}

/* A repeated failure without an intervening pass keeps its position. */
static void test_overlap(void)
{
    fill();
    round_trip();
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    round_trip();
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 4u]);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    round_trip();
    resident(SINGLE, TRUE);
    resident(GROUP_CODE,
             Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_NONE);
}

static void test_combined_rise(void)
{
    const boolean keep =
        Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_NONE;
    fill();
    round_trip();
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    round_trip();
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 4u]);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    round_trip();
    resident(GROUP_CODE, TRUE);
    resident(SINGLE, keep);
    resident(URGENT, !keep);
}

/* Recompute the CRC. A bad row must discard the whole block, including
 * the valid user entry and the stored counter of event 1. */
static void corrupt(uint32 index, uint8 value)
{
    uint8 saved[sizeof(image)];
    sint8 counter = 1;
    (void)memcpy(saved, image, sizeof(image));
    TEST_ASSERT_LESS_THAN_UINT32(sizeof(image) - 4u, index);
    TEST_ASSERT_NOT_EQUAL(value, image[index]);
    image[index] = value;
    status_crc(image);
    boot();
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 0u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(1u, &counter));
    TEST_ASSERT_EQUAL_INT8(0, counter);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0u, image[ORDER]);
    (void)memcpy(image, saved, sizeof(image));
}

#ifdef AOSAR_DEM_NVM_AGING_COUNT
/* A clean primary cycle retires the surviving single code after two
 * restarts, keeping overflow and the other origin through a cold boot. */
static void test_release(void)
{
    fill();
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_MainFunction();
    report(11u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    for (uint8 i = 0u; i < 2u; ++i) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
        Dem_MainFunction();
        round_trip();
        resident(SINGLE, i == 0u);
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
        uint8 data[2] = { 0u, 0u };
        uint16 size = sizeof(data);
        TEST_ASSERT_EQUAL_UINT8(
            (i == 0u) ? E_OK : DEM_NO_SUCH_ELEMENT,
            Dem_GetEventExtendedDataRecordEx(11u, 1u, data, &size));
        if (i == 0u) {
            TEST_ASSERT_EQUAL_UINT16(2u, size);
            TEST_ASSERT_EQUAL_UINT8(1u, data[0]);
            TEST_ASSERT_EQUAL_UINT8(1u, data[1]);
        }
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
    }
    memory(PRIMARY, 1u, TRUE);
    memory(SERVICE, 1u, FALSE);
}
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */

static void test_repair(void)
{
    fill();
    Dem_Shutdown();
    corrupt(3u, 5u);
    corrupt(ORDER, 3u);
    corrupt(ORDER + 1u, 2u);
    corrupt(ORDER + 2u, 0u);
    corrupt(ORDER + 2u, 1u);
#if (AOSAR_DEM_DTC_COUNT) > 255u
    corrupt(ORDER + 3u, 2u);
#else
    corrupt(ORDER + 2u, 4u);
    corrupt(ORDER + 3u, 1u);
#endif /* (AOSAR_DEM_DTC_COUNT) > 255u */
    corrupt(ORDER + 6u, 2u);
    corrupt(ORDER + 7u, 1u);
#if (AOSAR_DEM_DTC_COUNT) > 255u
    corrupt(ORDER + 8u, 2u);
#else
    corrupt(ORDER + 8u, 5u);
#endif /* (AOSAR_DEM_DTC_COUNT) > 255u */
    corrupt(ORDER + 10u, 1u);
    /* Drop an entire entry while preserving the well-formed prefix. */
    image[ORDER + 4u] = 0u;
    corrupt(ORDER, 1u);
    image[ORDER + 4u] = 1u;
    status_crc(image);
    boot();
    clear(PRIMARY, SINGLE);
    Dem_Shutdown();
    corrupt(ORDER + 4u, 1u);
    boot();
    memory(PRIMARY, 1u, FALSE);
}

/* The primary origin overflowed. The single event still owns a slot.
 * Its pending and confirmed bits cannot both be lost to displacement. */
#if !defined(AOSAR_DEM_NVM_AGING_COUNT) && !defined(AOSAR_DEM_COUNTER_FDC)
static void test_resident_history(void)
{
    fill();
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 1u]);
    TEST_ASSERT_EQUAL_UINT8(0x2fu, image[44]);
    corrupt(44u, 0x23u);
    boot();
    resident(SINGLE, TRUE);
}
#endif /* No aging or FDC */

/* A different group member can readmit a displaced code while the
 * original member still has TF without pending or confirmation. */
static void test_group_readmission(void)
{
    if (Aosar_DemMemories[0].Displacement == AOSAR_DEM_DISPLACEMENT_NONE) {
        return;
    }
    fill();
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    resident(GROUP_CODE, FALSE);
    clear(PRIMARY, SINGLE);
    report(2u, DEM_EVENT_STATUS_FAILED);
    round_trip();
    memory(PRIMARY, 2u, TRUE);
    resident(GROUP_CODE, TRUE);
    resident(URGENT, TRUE);
}

#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
/* After a clean cycle no partial lamp count survives. Displacement
 * permits one only with the configured failure history bit. */
static void test_displaced_lamp(void)
{
    fill();
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 1u]);
    /* Seven six-byte event rows start at 32, before three aging pairs. */
    TEST_ASSERT_EQUAL_UINT8(1u, image[80]);
    corrupt(34u, AOSAR_DEM_AGING_CLEAR_TFSLC ? 0x20u : 0u);
    boot();
    memory(PRIMARY, 2u, TRUE);
}
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */

#ifdef AOSAR_DEM_COUNTER_FDC
static void test_preliminary(void)
{
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    round_trip();
    memory(PRIMARY, 1u, FALSE);
    resident(GROUP_CODE, TRUE);
    chronology(0u, 0u, 0u, 0u);
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(1u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x50u, bits);
}
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */

#if (AOSAR_DEM_NVM_COUNT) == 0u
/* Volatile counters let both members qualify before Init. A pass
 * after the second member fails cannot retroactively create a rise. */
static void early_group(boolean pass_first)
{
    fill();
    Dem_Shutdown();
    Dem_PreInit();
    if (pass_first) {
        report(1u, DEM_EVENT_STATUS_PASSED);
    }
    report(2u, DEM_EVENT_STATUS_FAILED);
    if (!pass_first) {
        report(1u, DEM_EVENT_STATUS_PASSED);
    }
    Dem_Init(NULL_PTR);
    round_trip();
    TEST_ASSERT_EQUAL_UINT8(pass_first ? 1u : 2u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(pass_first ? 2u : 1u, image[ORDER + 4u]);
}

static void test_early_handover(void)
{
    early_group(TRUE);
}

static void test_early_overlap(void)
{
    early_group(FALSE);
}

/* A provisional rise cannot move an earlier threshold request.
 * Only the new pending transition readmits this displaced group. */
static void test_early_order(void)
{
    fill();
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    resident(GROUP_CODE, FALSE);
    clear(PRIMARY, SINGLE);
    clear(PRIMARY, URGENT);
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 2u));
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    round_trip();
    memory(PRIMARY, 2u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 4u]);
}

/* Keep only the latest real rise after more reports than mappings. */
static void test_many_rises(void)
{
    fill();
    Dem_Shutdown();
    Dem_PreInit();
    for (uint8 i = 0u; i < 20u; ++i) {
        report(11u, DEM_EVENT_STATUS_PASSED);
        report(11u, DEM_EVENT_STATUS_FAILED);
        report(1u, DEM_EVENT_STATUS_PASSED);
        report(1u, DEM_EVENT_STATUS_FAILED);
    }
    Dem_Init(NULL_PTR);
    round_trip();
    TEST_ASSERT_EQUAL_UINT8(1u, image[ORDER + 2u]);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 4u]);
}

/* SWS_Dem_00167. Early thresholds alone do not allocate. After
 * Init, a fresh crossing may readmit even a displaced single. */
static void test_early_fdc(void)
{
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    resident(SINGLE, FALSE);
    clear(PRIMARY, GROUP_CODE);
    clear(PRIMARY, URGENT);
    Dem_Shutdown();
    Dem_PreInit();
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_MainFunction();
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_Init(NULL_PTR);
    Dem_Shutdown();
    boot();
    memory(PRIMARY, 0u, TRUE);
    memory(SERVICE, 0u, FALSE);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_MainFunction();
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    round_trip();
    memory(PRIMARY, 1u, TRUE);
    memory(SERVICE, 1u, FALSE);
    resident(SINGLE, TRUE);
}
#endif /* (AOSAR_DEM_NVM_COUNT) == 0u */

#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */

#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
#include "uds_changes.h"
#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
#include "dtc_changes.h"
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */

static void test_uds_displacement(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    expect_uds(1u, 0x50u, 0x27u);
    expect_uds(1u, 0x27u, 0x26u);
    expect_uds(11u, 0x50u, 0x2fu);
    no_more_uds();
    /* A high-priority event displaces the passive combined code. */
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    expect_uds(13u, 0x50u, 0x27u);
    expect_uds(1u, 0x26u, 0x22u);
    round_trip();
    no_more_uds();
#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
    expect_change_dtc(GROUP_CODE, 0x50u, 0x27u);
    expect_change_dtc(GROUP_CODE, 0x27u, 0x26u);
    expect_change_dtc(SINGLE, 0x50u, 0x2fu);
    expect_change_dtc(URGENT, 0x50u, 0x27u);
    expect_change_dtc(GROUP_CODE, 0x26u, 0x22u);
    no_more_dtc();
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */
}
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */

#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
#include "clear_allowed.h"
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */

#ifdef AOSAR_DEM_EVENT_AVAILABILITY
static void check_availability(uint16 event, boolean expected)
{
    boolean active = !expected;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventAvailable(event, &active));
    TEST_ASSERT_EQUAL(expected, active);
}

static void check_fresh(uint16 event)
{
    uint8 bits = 0u;
    check_availability(event, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(event, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x50u, bits);
}

static void test_availability_retry(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 3u));
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    round_trip();
    sint8 fdc = 0;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(1u, &fdc));
    TEST_ASSERT_EQUAL_INT8(42, fdc);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(1u, FALSE));
    check_availability(1u, TRUE);
    rejectWrite = TRUE;
    const unsigned before = writes;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
    rejectWrite = FALSE;
    uint8 retry[sizeof(image)];
    (void)memcpy(retry, frozen, sizeof(retry));
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(retry, image, sizeof(image));
    /* Seven events start at 32 after three counters and three cycles. */
    TEST_ASSERT_EQUAL_UINT8(3u, image[36]);
    Dem_PreInit();
    /* An early request cannot erase a fault restored by Init. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(11u, FALSE));
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    check_availability(11u, TRUE);
    resident(SINGLE, TRUE);
    check_fresh(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(1u, &fdc));
    TEST_ASSERT_EQUAL_INT8(0, fdc);
    round_trip();
}

static void test_availability_combination(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(2u, FALSE));
    Dem_MainFunction();
    check_availability(2u, FALSE);
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(2u, FALSE));
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    restart_first();
    resident(SINGLE, FALSE);
#else
    round_trip();
    resident(SINGLE, TRUE);
#endif /* Immediate or deferred */
    check_fresh(2u);
    resident(GROUP_CODE, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(2u, FALSE));
    clear(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(2u, FALSE));
    round_trip();
    check_fresh(2u);
}

#ifdef AOSAR_DEM_DTC_AGING_COUNT
static void restart_ignition(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
}

static void test_availability_retired_pending(void)
{
    /* Aging need not wait for another test. Event 2 stays pending. */
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    resident(GROUP_CODE, TRUE);
    report(2u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    restart_ignition();
    restart_ignition();
    resident(GROUP_CODE, FALSE);
    round_trip();

    /* A single failure of event 1 cannot admit the code again. */
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    restart_ignition();
    report(1u, DEM_EVENT_STATUS_PASSED);
    restart_ignition();
    round_trip();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(1u, FALSE));
    Dem_MainFunction();
    check_availability(1u, FALSE);
    round_trip();
    check_fresh(1u);
    resident(GROUP_CODE, FALSE);
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(2u, &bits));
    TEST_ASSERT_BITS_HIGH(DEM_UDS_STATUS_PDTC, bits);
}

static void age_primary(boolean sibling)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    restart_ignition();
    /* With indicators, the first clean cycle heals the warning lamp. */
    for (uint32 i = 0u; i < 3u; ++i) {
        report(1u, DEM_EVENT_STATUS_PASSED);
        if (sibling) {
            report(2u, DEM_EVENT_STATUS_PASSED);
        }
        restart_ignition();
    }
    resident(GROUP_CODE, FALSE);
}

static void test_availability_keeps_sibling_age(void)
{
    age_primary(TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(2u, FALSE));
    round_trip();
    check_fresh(2u);
    selected(PRIMARY, GROUP_CODE);
    Aosar_DemAgingStatusType age;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Aosar_Dem_GetAging(&age));
    TEST_ASSERT_EQUAL_UINT8(2u, age.Up);
}

static void test_availability_after_aging(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(2u, FALSE));
    Dem_MainFunction();
    age_primary(FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(1u, FALSE));
    Dem_MainFunction();
    check_availability(1u, FALSE);
    round_trip();
    check_fresh(1u);
    check_fresh(2u);
    memory(SERVICE, 1u, FALSE);
}
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */

int main(void)
{
    UNITY_BEGIN();
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    if (Aosar_DemMemories[0].Trigger == AOSAR_DEM_TRIGGER_ON_CONFIRMED) {
        RUN_TEST(test_availability_retired_pending);
        return UNITY_END();
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    RUN_TEST(test_availability_retry);
    RUN_TEST(test_availability_combination);
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    RUN_TEST(test_availability_after_aging);
    RUN_TEST(test_availability_keeps_sibling_age);
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    return UNITY_END();
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
    RUN_TEST(test_first_active);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
    RUN_TEST(test_clear_allowed);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
    RUN_TEST(test_uds_displacement);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
#if (AOSAR_DEM_DTC_IMMEDIATE_COUNT) == 2u
    if (Aosar_DemMemories[0].Capacity == 1u) {
        RUN_TEST(test_first_chain);
        RUN_TEST(test_first_chain_clear);
    } else {
        RUN_TEST(test_deferred_victim);
    }
#else
    RUN_TEST(test_ordered_first);
    RUN_TEST(test_first_rollback);
    RUN_TEST(test_first_competition);
    RUN_TEST(test_first_vacancy);
    RUN_TEST(test_early_first);
#ifdef AOSAR_DEM_COUNTER_FDC
    RUN_TEST(test_first_fdc);
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
#endif /* Two or three immediate codes */
#else
    RUN_TEST(test_initialize_entries);
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
    RUN_TEST(test_extended);
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
    RUN_TEST(test_poll_initialization);
    RUN_TEST(test_restored_order);
    RUN_TEST(test_filter_order);
    RUN_TEST(test_order_and_retry);
    RUN_TEST(test_early_repeat);
    RUN_TEST(test_stopped_repeat);
    RUN_TEST(test_early_rise);
    RUN_TEST(test_overlap);
    RUN_TEST(test_combined_rise);
#ifdef AOSAR_DEM_NVM_AGING_COUNT
    RUN_TEST(test_release);
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */
    RUN_TEST(test_repair);
    RUN_TEST(test_group_readmission);
#if !defined(AOSAR_DEM_NVM_AGING_COUNT) && !defined(AOSAR_DEM_COUNTER_FDC)
    RUN_TEST(test_fdc_order);
    RUN_TEST(test_resident_history);
#endif /* No aging or FDC */
#if (AOSAR_DEM_NVM_COUNT) == 0u
    RUN_TEST(test_early_handover);
    RUN_TEST(test_early_overlap);
    RUN_TEST(test_early_order);
    RUN_TEST(test_many_rises);
    RUN_TEST(test_early_fdc);
#endif /* (AOSAR_DEM_NVM_COUNT) == 0u */
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
    RUN_TEST(test_displaced_lamp);
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
#ifdef AOSAR_DEM_COUNTER_FDC
    RUN_TEST(test_preliminary);
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */
    return UNITY_END();
}
