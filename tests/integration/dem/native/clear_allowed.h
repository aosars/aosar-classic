/* Copyright 2027 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file clear_allowed.h
 * @brief Exercise vetoes on single, combined and group clears.
 */

#ifndef TEST_CLEAR_ALLOWED_H
#define TEST_CLEAR_ALLOWED_H

#include <Dem_Externals.h>

static uint8 denyMask;
static uint8 checked;
static boolean readerError;
#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
static unsigned phase;

Std_ReturnType App_ClearDtcNotification(uint32 code, Dem_DTCFormatType format,
                                        Dem_DTCOriginType origin)
{
    (void)code;
    (void)format;
    (void)origin;
    TEST_ASSERT_EQUAL_UINT(0u, phase);
    TEST_ASSERT_EQUAL_UINT8(0u, checked);
    ++phase;
    return E_OK;
}

Std_ReturnType Log_ClearDtcNotification(uint32 code, Dem_DTCFormatType format,
                                        Dem_DTCOriginType origin)
{
    (void)code;
    (void)format;
    (void)origin;
    TEST_ASSERT_EQUAL_UINT(1u, phase);
    ++phase;
    return E_OK;
}
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */

static Std_ReturnType permit(uint8 bit, boolean *allowed)
{
#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
    TEST_ASSERT_EQUAL_UINT(1u, phase);
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_GetDTCSelectionResult(0u));
    TEST_ASSERT_TRUE(checked < bit);
    checked |= bit;
    *allowed = (denyMask & bit) == 0u;
    /* Even a stale FALSE output must not veto on a callback error. */
    return (readerError && (bit == 2u)) ? E_NOT_OK : E_OK;
}

Std_ReturnType App_DemClearEventAllowedLow(boolean *allowed)
{
    return permit(1u, allowed);
}

Std_ReturnType App_DemClearEventAllowedHigh(boolean *allowed)
{
    return permit(2u, allowed);
}

Std_ReturnType App_DemClearEventAllowedBus(boolean *allowed)
{
    return permit(4u, allowed);
}

Std_ReturnType App_DemClearEventAllowedUrgent(boolean *allowed)
{
    return permit(8u, allowed);
}

Std_ReturnType App_DemClearEventAllowedService(boolean *allowed)
{
    return permit(16u, allowed);
}

static void decide(uint16 origin, uint32 code, uint8 refused, uint8 expected,
                   Std_ReturnType result)
{
    denyMask = refused;
    selected(origin, code);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(0u, checked);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(expected, checked);
    TEST_ASSERT_EQUAL_UINT8(result, Dem_ClearDTC(0u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(expected, checked);
    checked = 0u;
#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
    TEST_ASSERT_EQUAL_UINT(2u, phase);
    phase = 0u;
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */
}

static void check_member(uint16 id, uint8 expected)
{
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(id, &bits));
    TEST_ASSERT_EQUAL_UINT8(expected, bits);
}

static void test_clear_allowed(void)
{
#ifdef TEST_NULL_ALLOWED
    TEST_ASSERT_EQUAL_UINT8(0xffu, Dem_GetTranslationType(0u));
    return;
#endif /* defined(TEST_NULL_ALLOWED) */
    TEST_ASSERT_EQUAL_UINT8(7u, DEM_CLEAR_FAILED);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    selected(7u, SINGLE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTCORIGIN, Dem_ClearDTC(0u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(0u, checked);

#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    report(21u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    decide(PRIMARY, GROUP_CODE, 1u, 3u, DEM_CLEAR_FAILED);
    check_member(1u, 0x27u);
    check_member(2u, 0x2fu);
    sint8 fdc = 0;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(1u, &fdc));
    TEST_ASSERT_EQUAL_INT8(127, fdc);
    decide(SERVICE, GROUP_CODE, 16u, 16u, DEM_CLEAR_FAILED);
    check_member(65535u, 0x2fu);
    /* The last user DTC is configured but has no event or veto. */
    decide(SERVICE, DEM_DTC_GROUP_ALL_DTCS, 16u, 16u, E_OK);
    memory(SERVICE, 1u, FALSE);

#ifndef AOSAR_DEM_NVM_ENTRY_COUNT
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    memory(PRIMARY, 1u, TRUE);
#else
    memory(PRIMARY, 2u, FALSE);
#endif /* RAM overflow or ordered storage */
    decide(PRIMARY, DEM_DTC_GROUP_ALL_DTCS, 14u, 15u, DEM_CLEAR_FAILED);
    check_member(11u, 0x2fu);
    check_member(21u, 0x27u);
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    /* Commit the deferred bus code too. Its removal now needs a write
     * even when both protected entries were saved on first failure. */
    round_trip();
    memory(PRIMARY, 2u, FALSE);
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    decide(PRIMARY, DEM_DTC_GROUP_ALL_DTCS, 2u, 15u, E_OK);
    check_member(11u, 0x50u);
    check_member(1u, 0x27u);
    check_member(2u, 0x2fu);
    /* A mixed result leaves overflow and unassigned events intact. */
    check_member(21u, 0x27u);
    resident(GROUP_CODE, TRUE);
    resident(SINGLE, FALSE);
    chronology(GROUP_CODE, GROUP_CODE, GROUP_CODE, GROUP_CODE);
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    const unsigned saved = writes;
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(saved + 1u, writes);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(saved + 2u, writes);
    boot();
    TEST_ASSERT_EQUAL_UINT8(0u, checked);
    memory(PRIMARY, 1u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(2u, image[ORDER + 2u]);
    check_member(2u, 0x2fu);
    check_member(11u, 0x50u);
    round_trip();
#else
    memory(PRIMARY, 1u, TRUE);
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    readerError = TRUE;
    decide(PRIMARY, GROUP_CODE, 2u, 3u, E_OK);
    readerError = FALSE;
    check_member(1u, 0x50u);
    check_member(2u, 0x50u);
    memory(SERVICE, 1u, FALSE);
    check_member(21u, 0x27u);
    decide(PRIMARY, DEM_DTC_GROUP_ALL_DTCS, 0u, 15u, E_OK);
    check_member(21u, 0x50u);
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    round_trip();
    check_member(21u, 0x50u);
    sint8 restored = -1;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(21u, &restored));
    TEST_ASSERT_EQUAL_INT8(0, restored);
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    memory(PRIMARY, 0u, FALSE);
    decide(SERVICE, GROUP_CODE, 0u, 16u, E_OK);
    memory(SERVICE, 0u, FALSE);
}

#endif /* TEST_CLEAR_ALLOWED_H */
