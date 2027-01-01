/* Copyright 2027 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file monitor_changes.h
 * @brief Read the published monitor state inside synchronous callbacks.
 */

#ifndef TEST_MONITOR_CHANGES_H
#define TEST_MONITOR_CHANGES_H

static unsigned changeCount;
static uint16 changeId;
static uint8 changeStatus;
static sint8 changeFdc;
static uint8 trace[3];

static Std_ReturnType changed(uint16 id, uint8 tag)
{
    TEST_ASSERT_LESS_THAN_UINT(3u, changeCount);
    trace[changeCount] = tag;
    ++changeCount;
    if (changeCount > 1u) {
        TEST_ASSERT_EQUAL_UINT16(changeId, id);
    }
    changeId = id;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetMonitorStatus(id, &changeStatus));
    if (id != 65535u) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(id,
                                                                  &changeFdc));
    }
    return E_OK;
}

#ifdef AOSAR_DEM_GENERAL_MONITOR_CHANGE
Std_ReturnType App_DemGeneralTriggerOnMonitorStatus(Dem_EventIdType id)
{
    return changed(id, 0u);
}
#endif /* defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) */

Std_ReturnType Supply_DemTriggerOnMonitorStatus(void)
{
    return changed(1u, 1u);
}

Std_ReturnType Log_DemTriggerOnMonitorStatus(void)
{
    return changed(1u, 2u);
}

Std_ReturnType Bus_DemTriggerOnMonitorStatus(void)
{
    return changed(11u, 3u);
}

Std_ReturnType Service_DemTriggerOnMonitorStatus(void)
{
    return changed(65535u, 4u);
}

#ifndef TEST_NULL_CHANGE
static void expect_change(uint16 id, uint8 status, sint8 fdc)
{
    unsigned count = 0u;
#ifdef AOSAR_DEM_GENERAL_MONITOR_CHANGE
    TEST_ASSERT_EQUAL_UINT8(0u, trace[count]);
    ++count;
#endif /* defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) */
    if (id == 1u) {
        TEST_ASSERT_EQUAL_UINT8(1u, trace[count]);
        ++count;
        TEST_ASSERT_EQUAL_UINT8(2u, trace[count]);
        ++count;
    } else if (id == 11u) {
        TEST_ASSERT_EQUAL_UINT8(3u, trace[count]);
        ++count;
    } else if (id == 65535u) {
        TEST_ASSERT_EQUAL_UINT8(4u, trace[count]);
        ++count;
    } else {
        /* No event-specific callback for the second combined member. */
    }
    TEST_ASSERT_EQUAL_UINT(count, changeCount);
    if (count > 0u) {
        TEST_ASSERT_EQUAL_UINT16(id, changeId);
        TEST_ASSERT_EQUAL_UINT8(status, changeStatus);
        if (id != 65535u) {
            TEST_ASSERT_EQUAL_INT8(fdc, changeFdc);
        }
    }
    changeCount = 0u;
}
#endif /* !defined(TEST_NULL_CHANGE) */

static void test_monitor_changes(void)
{
    Dem_Init(NULL_PTR);
#ifdef TEST_NULL_CHANGE
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEnableCondition(0u, TRUE));
#else
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    TEST_ASSERT_EQUAL_UINT(0u, changeCount);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    expect_change(1u, 1u, 127);
    event(1u, 0x50u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT(0u, changeCount);
    report(1u, DEM_EVENT_STATUS_PASSED);
    expect_change(1u, 0u, -128);
    report(2u, DEM_EVENT_STATUS_FAILED);
    expect_change(2u, 1u, 127);
    /* Member 2 cannot recover during this cycle. */
    report(2u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    monitor(2u, 1u);
    TEST_ASSERT_EQUAL_UINT(0u, changeCount);
    condition(0u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(2u, DEM_EVENT_STATUS_FAILED));
    Dem_Shutdown();
    boot();
    TEST_ASSERT_EQUAL_UINT(0u, changeCount);
    Dem_Shutdown();
#endif /* defined(TEST_NULL_CHANGE) */
}

#ifndef TEST_NULL_CHANGE
static void test_changed_timers(void)
{
    report(65535u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    Dem_MainFunction();
    monitor(65535u, 1u);
    monitor(11u, 1u);
    TEST_ASSERT_EQUAL_UINT(0u, changeCount);
    report(11u, DEM_EVENT_STATUS_PREPASSED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, changeCount);
    Dem_MainFunction();
    expect_change(11u, 0u, -128);
    report(11u, DEM_EVENT_STATUS_FAILED);
    expect_change(11u, 1u, 127);
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    TEST_ASSERT_EQUAL_UINT(0u, changeCount);
    report(65535u, DEM_EVENT_STATUS_PASSED);
    expect_change(65535u, 0u, 0);
    Dem_Shutdown();
}

static void test_changed_cycles(void)
{
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_FAILED);
    expect_change(1u, 1u, 127);
    restart(0u);
    expect_change(1u, 3u, 0);
    check_reasons(2u, 2u, 0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetMonitorStatus(1u));
    expect_change(1u, 2u, 0);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetMonitorStatus(1u));
    report(11u, DEM_EVENT_STATUS_PASSED);
    expect_change(11u, 0u, -128);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    expect_change(11u, 2u, 0);
    check_reasons(1u, 1u, 1u, 0u, 0u);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT(0u, changeCount);
    check_reasons(1u, 1u, 1u, 0u, 0u);
    Dem_Shutdown();
}
#endif /* !defined(TEST_NULL_CHANGE) */
#endif /* TEST_MONITOR_CHANGES_H */
