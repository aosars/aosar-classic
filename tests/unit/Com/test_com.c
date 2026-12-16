/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com.c
 * @brief Check immediate signal copies and rejected access through Com.
 */

#include "Com.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "Std_Types.h"

#include "com_fixture.h"
#include "host_det.h"
#include "host_schm.h"
#include "unity.h"

#include <stddef.h>
#ifdef TEST_DEV_ERROR_DETECT
#include <string.h>
#endif /* defined(TEST_DEV_ERROR_DETECT) */

void setUp(void)
{
    Com_Init(NULL_PTR);
}

void tearDown(void)
{
    end_com_case(__LINE__);
}

static void test_immediate_copy_and_independent_reads(void)
{
    uint8 data[] = { 0x5Au, 0x11u, 0x22u, 0x33u };
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };

    CHECK_COM_SIGNALS(0u, 0u);

    const size_t before = host_schm_entry_count();
    Com_RxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT32(before + 1u, host_schm_entry_count());
    data[0] = 0xF0u;
    data[1] = 0x3Cu;
    CHECK_COM_SIGNALS(0x5Au, 0u);

    pdu.SduLength = 2u;
    Com_RxIndication(1u, &pdu);
    data[1] = 0u;
    CHECK_COM_SIGNALS(0x5Au, 0x3Cu);

    Com_DeInit();
    Com_Init(NULL_PTR);
    CHECK_COM_SIGNALS(0u, 0u);
}

static void test_incomplete_signal_preserves_last_value(void)
{
    uint8 data[] = { 0x11u, 0x3Cu };
    PduInfoType pdu = { data, NULL_PTR, 2u };

    Com_RxIndication(1u, &pdu);
    const size_t before = host_schm_entry_count();
    data[1] = 0xA5u;
    pdu.SduLength = 1u;
    Com_RxIndication(1u, &pdu);
    pdu.SduLength = 0u;
    Com_RxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    CHECK_COM_SIGNALS(0u, 0x3Cu);

    pdu.SduLength = 2u;
    Com_RxIndication(1u, &pdu);
    CHECK_COM_SIGNALS(0u, 0xA5u);
}

#ifdef TEST_DEV_ERROR_DETECT
static int run_stop_case(const char *mode)
{
    static const Det_HookType hooks[] = { observe_stop };
    const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    uint8 value = 0u;
    PduInfoType pdu = { &value, NULL_PTR, 1u };

    Det_Init(&config);
    Det_Start();

    if (strcmp(mode, "uninit") == 0) {
        Com_RxIndication(2u, NULL_PTR);
        return 1;
    }
    Com_Init(NULL_PTR);
    if (strcmp(mode, "pdu") == 0) {
        Com_RxIndication(2u, &pdu);
    } else if (strcmp(mode, "payload") == 0) {
        pdu.SduDataPtr = NULL_PTR;
        Com_RxIndication(0u, &pdu);
    } else if (strcmp(mode, "signal") == 0) {
        (void)Com_ReceiveSignal(2u, &value);
    } else if (strcmp(mode, "output") == 0) {
        (void)Com_ReceiveSignal(0u, NULL_PTR);
    } else if (strcmp(mode, "deinit") == 0) {
        Com_DeInit();
        (void)Com_ReceiveSignal(0u, &value);
    }
    return 1;
}
#else
static void test_invalid_access_preserves_storage_and_output(void)
{
    uint8 value = 0x5Au;
    PduInfoType pdu = { &value, NULL_PTR, 1u };

    Com_RxIndication(0u, &pdu);
    size_t before = host_schm_entry_count();
    value = 0xA5u;
    Com_RxIndication(2u, &pdu);
    Com_RxIndication(0u, NULL_PTR);
    pdu.SduDataPtr = NULL_PTR;
    Com_RxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignal(2u, &value));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignal(0u, NULL_PTR));
    TEST_ASSERT_EQUAL_HEX8(0xA5u, value);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    CHECK_COM_SIGNALS(0x5Au, 0u);

    Com_DeInit();
    before = host_schm_entry_count();
    pdu.SduDataPtr = &value;
    Com_RxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignal(0u, &value));
    TEST_ASSERT_EQUAL_HEX8(0xA5u, value);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    Com_Init(NULL_PTR);
}
#endif /* defined(TEST_DEV_ERROR_DETECT) */

int main(int argc, char **argv)
{
#ifdef TEST_DEV_ERROR_DETECT
    if (argc == 2) {
        return run_stop_case(argv[1]);
    }
#else
    (void)argc;
    (void)argv;
#endif /* defined(TEST_DEV_ERROR_DETECT) */
    Det_Init(&host_det_config);
    Det_Start();

    UNITY_BEGIN();
    RUN_TEST(test_immediate_copy_and_independent_reads);
    RUN_TEST(test_incomplete_signal_preserves_last_value);
#ifndef TEST_DEV_ERROR_DETECT
    RUN_TEST(test_invalid_access_preserves_storage_and_output);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    return UNITY_END();
}
