/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_events.c
 * @brief Check Com timeout references against the entire Dem ID space.
 */

#include "Com_Config.h"
#include "Std_Types.h"
#include "unity.h"

#include <stdint.h>

void setUp(void)
{
}

void tearDown(void)
{
}

/* ECUC_Com_10047, SWS_Dem_00925. The oracle is independent of the table
 * generator and the search. Zero omits the binding even without a period. */
static void test_timeout_events(void)
{
#ifdef TEST_INVALID_LAST_EVENT
    /* Even an unreferenced final row must be checked before any lookup. */
    TEST_ASSERT_FALSE(Com_ValidateTimeoutEvents());
#else
    TEST_ASSERT_TRUE(Com_ValidateTimeoutEvents());
    TEST_ASSERT_TRUE(Com_ValidTimeoutEvent(0u, 0u));
    TEST_ASSERT_TRUE(Com_ValidTimeoutEvent(0u, 1u));
    for (uint32 event = 1u; event <= UINT16_MAX; ++event) {
#if (COM_TIMEOUT_EVENT_COUNT) == 1u
        const boolean expected = event == 32768u;
#elif (COM_TIMEOUT_EVENT_COUNT) == 32768u
        const boolean expected = (event % 2u) != 0u;
#else
        const boolean expected = TRUE;
#endif /* (COM_TIMEOUT_EVENT_COUNT) == 1u */
        if ((Com_ValidTimeoutEvent(event, 1u) != expected) ||
            Com_ValidTimeoutEvent(event, 0u)) {
            UnityPrint("Dem ID ");
            UnityPrintNumberUnsigned(event);
            UnityPrint(" ");
            TEST_FAIL_MESSAGE("Unexpected timeout binding");
        }
    }
    TEST_ASSERT_FALSE(Com_ValidTimeoutEvent(65536u, 1u));
    TEST_ASSERT_FALSE(Com_ValidTimeoutEvent(65537u, 1u));
    TEST_ASSERT_FALSE(Com_ValidTimeoutEvent(UINT32_MAX, UINT32_MAX));
#endif /* defined(TEST_INVALID_LAST_EVENT) */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_timeout_events);
    return UNITY_END();
}
