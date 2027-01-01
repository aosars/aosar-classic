/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file clear_notifications.h
 * @brief Check clear scope and the state visible at each boundary.
 */

#ifndef TEST_CLEAR_NOTIFICATIONS_H
#define TEST_CLEAR_NOTIFICATIONS_H

#include <Dem_Externals.h>

static unsigned clearCalls;
static uint32 clearCode;
static uint16 clearOrigin;
static uint16 clearEvent;

static Std_ReturnType observe_clear(unsigned position, uint32 code,
                                    Dem_DTCFormatType format,
                                    Dem_DTCOriginType origin)
{
    TEST_ASSERT_EQUAL_UINT(clearCalls, position);
    TEST_ASSERT_EQUAL_UINT32(clearCode, code);
    TEST_ASSERT_EQUAL_UINT8(DEM_DTC_FORMAT_UDS, format);
    TEST_ASSERT_EQUAL_UINT16(clearOrigin, origin);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_GetDTCSelectionResult(0u));
    const unsigned starts = AOSAR_DEM_CLEAR_START_COUNT;
    if (clearEvent != 0u) {
        event(clearEvent, (position < starts) ? 0x2fu : 0x50u);
    }
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    const unsigned expected = (origin == PRIMARY) ? 4u : 1u;
    TEST_ASSERT_EQUAL_UINT((position < starts) ? 0u : expected, notifications);
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
    ++clearCalls;
    return E_OK;
}

Std_ReturnType App_ClearDtcNotification(uint32 code, Dem_DTCFormatType format,
                                        Dem_DTCOriginType origin)
{
    return observe_clear(0u, code, format, origin);
}

Std_ReturnType Log_ClearDtcNotification(uint32 code, Dem_DTCFormatType format,
                                        Dem_DTCOriginType origin)
{
    return observe_clear(1u, code, format, origin);
}

static void expect_clear(uint16 origin, uint32 code, uint16 member)
{
    TEST_ASSERT_EQUAL_UINT(0u, clearCalls);
    clearOrigin = origin;
    clearCode = code;
    clearEvent = member;
    select_code(origin, code);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_SelectDTC(0u, VOLTAGE, 1u, SERVICE));
    TEST_ASSERT_EQUAL_UINT(0u, clearCalls);
}

static void complete_clear(void)
{
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, clearCalls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, clearCalls);
    clearCalls = 0u;
}

static void test_clear_notifications(void)
{
    Dem_Init(NULL_PTR);
#ifdef TEST_NULL_CLEAR
    TEST_ASSERT_EQUAL_UINT8(0xffu, Dem_GetTranslationType(0u));
    TEST_ASSERT_EQUAL_UINT(0u, clearCalls);
    return;
#endif /* defined(TEST_NULL_CLEAR) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    condition(0u, TRUE);
    condition(1u, TRUE);
    Dem_MainFunction();
    check_reasons(3u, 3u, 3u, 0u, 3u);
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
    select_code(7u, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTCORIGIN, Dem_ClearDTC(0u));
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, clearCalls);

    report(65535u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
#ifdef AOSAR_DEM_ONLY_CLEAR_ALL_DTCS
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_ClearDTC(0u));
    const uint32 code = DEM_DTC_GROUP_ALL_DTCS;
#else
    const uint32 code = VOLTAGE;
#endif /* defined(AOSAR_DEM_ONLY_CLEAR_ALL_DTCS) */
    /* Apply pending reports first. Both members share one clear. */
    expect_clear(PRIMARY, code, 2u);
    complete_clear();
    event(1u, 0x50u);
    event(2u, 0x50u);
    event(65535u, 0x2fu);
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    /* Unmapped event 21 also got the clear reason before FINISH. */
    check_reasons(1u, 1u, 1u, 1u, 0u);
#else
    /* Accepted even when the selected DTC has no linked events. */
    expect_clear(SERVICE, UNMAPPED, 0u);
    complete_clear();
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
    expect_clear(SERVICE, code, 65535u);
    const unsigned saved = writes;
    fail = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, clearCalls);
    TEST_ASSERT_EQUAL_UINT(saved + 1u, writes);
    fail = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(saved + 2u, writes);
    boot();
    event(65535u, 0x50u);
    TEST_ASSERT_EQUAL_UINT(2u, clearCalls);
    Dem_Shutdown();
}
#endif /* defined(TEST_CLEAR_NOTIFICATIONS_H) */
