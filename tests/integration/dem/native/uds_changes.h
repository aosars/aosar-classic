/* Copyright 2027 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file uds_changes.h
 * @brief Match each committed event byte against the public read service.
 */

#ifndef TEST_UDS_CHANGES_H
#define TEST_UDS_CHANGES_H

#include <Dem_Externals.h>

typedef struct
{
    uint16 Id;    /**< Event ID, independent of the selected DTC. */
    uint8 Tag;    /**< Zero for general, one to three for local callbacks. */
    uint8 Before; /**< Visible byte before the transition. */
    uint8 After;  /**< Visible byte at the time of the callback. */
} UdsCall;

static UdsCall callsUds[16];
static unsigned nextUds;
static unsigned countUds;

static Std_ReturnType observe_uds(uint16 id, uint8 tag, uint8 before,
                                  uint8 after)
{
    uint8 actual = 0u;
    TEST_ASSERT_NOT_EQUAL(before, after);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(id, &actual));
    TEST_ASSERT_EQUAL_UINT8(after, actual);
    TEST_ASSERT_LESS_THAN_UINT(16u, countUds);
    callsUds[countUds] = (UdsCall){ id, tag, before, after };
    ++countUds;
    return E_OK;
}

#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
Std_ReturnType App_DemGeneralTriggerOnEventUdsStatus(
    Dem_EventIdType id, Dem_UdsStatusByteType before,
    Dem_UdsStatusByteType after)
{
    return observe_uds(id, 0u, before, after);
}
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */

#ifdef AOSAR_DEM_UDS_CHANGE_COUNT
Std_ReturnType Supply_DemTriggerOnEventUdsStatus(Dem_UdsStatusByteType before,
                                                Dem_UdsStatusByteType after)
{
    return observe_uds(1u, 1u, before, after);
}

Std_ReturnType Log_DemTriggerOnEventUdsStatus(Dem_UdsStatusByteType before,
                                             Dem_UdsStatusByteType after)
{
    return observe_uds(1u, 2u, before, after);
}

Std_ReturnType Service_DemTriggerOnEventUdsStatus(Dem_UdsStatusByteType before,
                                                 Dem_UdsStatusByteType after)
{
    return observe_uds(65535u, 3u, before, after);
}
#endif /* defined(AOSAR_DEM_UDS_CHANGE_COUNT) */

static void listener(uint16 id, uint8 tag, uint8 before, uint8 after)
{
    TEST_ASSERT_LESS_THAN_UINT(countUds, nextUds);
    const UdsCall *item = &callsUds[nextUds];
    TEST_ASSERT_EQUAL_UINT16(id, item->Id);
    TEST_ASSERT_EQUAL_UINT8(tag, item->Tag);
    TEST_ASSERT_EQUAL_UINT8(before, item->Before);
    TEST_ASSERT_EQUAL_UINT8(after, item->After);
    ++nextUds;
}

static void expect_uds(uint16 id, uint8 before, uint8 after)
{
#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
    listener(id, 0u, before, after);
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */
#ifdef AOSAR_DEM_UDS_CHANGE_COUNT
    if (id == 1u) {
        listener(id, 1u, before, after);
        listener(id, 2u, before, after);
    } else if (id == 65535u) {
        listener(id, 3u, before, after);
    } else {
        /* No event-specific listener for this event. */
    }
#endif /* defined(AOSAR_DEM_UDS_CHANGE_COUNT) */
}

static void no_more_uds(void)
{
    TEST_ASSERT_EQUAL_UINT(countUds, nextUds);
    nextUds = 0u;
    countUds = 0u;
}
#endif /* TEST_UDS_CHANGES_H */
