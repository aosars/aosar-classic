/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_schm.c
 * @brief Check exclusive area pairing in the serial SchM binding.
 */

#include "SchM_Com.h"
#include "host_schm.h"
#include "unity.h"

void setUp(void)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
}

static void test_signal_access_requires_a_matching_exit(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, host_schm_entry_count());
    SchM_Enter_Com_RxSignal();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_HELD, host_schm_status());
    SchM_Exit_Com_RxSignal();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());

    SchM_Enter_Com_RxSignal();
    SchM_Exit_Com_RxSignal();
    TEST_ASSERT_EQUAL_UINT32(2u, host_schm_entry_count());
}

static void test_exit_cannot_hide_reentry(void)
{
    SchM_Enter_Com_RxSignal();
    SchM_Enter_Com_RxSignal();
    SchM_Exit_Com_RxSignal();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_REENTRY, host_schm_status());
    TEST_ASSERT_EQUAL_UINT32(1u, host_schm_entry_count());
    host_schm_reset();
}

static void test_unmatched_exit_survives_later_calls(void)
{
    SchM_Exit_Com_RxSignal();
    SchM_Enter_Com_RxSignal();
    SchM_Exit_Com_RxSignal();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_UNMATCHED_EXIT, host_schm_status());
    host_schm_reset();
}

static void test_distinct_areas_require_reverse_release(void)
{
    SchM_Enter_Com_RxSignal();
    SchM_Enter_Com_TxIPdu();
    SchM_Exit_Com_TxIPdu();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_HELD, host_schm_status());
    SchM_Exit_Com_RxSignal();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());

    SchM_Enter_Com_TxIPdu();
    SchM_Enter_Com_RxSignal();
    SchM_Exit_Com_TxIPdu();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_UNMATCHED_EXIT, host_schm_status());
    host_schm_reset();
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_signal_access_requires_a_matching_exit);
    RUN_TEST(test_exit_cannot_hide_reentry);
    RUN_TEST(test_distinct_areas_require_reverse_release);
    RUN_TEST(test_unmatched_exit_survives_later_calls);
    return UNITY_END();
}
