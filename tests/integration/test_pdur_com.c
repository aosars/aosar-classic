/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_pdur_com.c
 * @brief Verify PduR routing, rejection and recovery against Com.
 */

#include "PduR.h"
#include "PduR_LSduR.h"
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

static void test_routes_select_distinct_com_ipdus(void)
{
    uint8 data[] = { 0x5Au, 0x11u, 0x22u, 0x33u };
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };

    PduR_LSduRRxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(1u, host_schm_entry_count());
    data[0] = 0xF0u;
    data[1] = 0x3Cu;
    CHECK_COM_SIGNALS(0x5Au, 0u);

    const size_t before = host_schm_entry_count();
    pdu.SduLength = 2u;
    PduR_LSduRRxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, host_schm_entry_count());
    data[1] = 0xFFu;
    CHECK_COM_SIGNALS(0x5Au, 0x3Cu);

    /* Only the signal at offset zero fits in a one-byte PDU. */
    pdu.SduLength = 1u;
    PduR_LSduRRxIndication(0u, &pdu);
    PduR_LSduRRxIndication(1u, &pdu);
    CHECK_COM_SIGNALS(0xF0u, 0x3Cu);
}

#ifdef TEST_DEV_ERROR_DETECT
static int run_stop_case(const char *mode)
{
    static const Det_HookType hooks[] = { observe_stop };
    const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    uint8 data[] = { 1u, 2u };
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };

    Det_Init(&config);
    Det_Start();

    if (strcmp(mode, "uninit") == 0) {
        PduR_LSduRRxIndication(2u, NULL_PTR);
        return 1;
    }
    PduR_Init(NULL_PTR);
    Com_Init(NULL_PTR);
    if (strcmp(mode, "repeat") == 0) {
        PduR_Init(NULL_PTR);
    } else if (strcmp(mode, "id") == 0) {
        PduR_LSduRRxIndication(2u, &pdu);
    } else if (strcmp(mode, "pdu") == 0) {
        PduR_LSduRRxIndication(0u, NULL_PTR);
    } else if (strcmp(mode, "data") == 0) {
        pdu.SduDataPtr = NULL_PTR;
        PduR_LSduRRxIndication(1u, &pdu);
    }
    return 1;
}
#else
static void test_uninitialized_router_does_not_deliver_to_ready_com(void)
{
    uint8 data = 0x5Au;
    PduInfoType pdu = { &data, NULL_PTR, 1u };

    PduR_LSduRRxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(0u, host_schm_entry_count());
    CHECK_COM_SIGNALS(0u, 0u);
}

static void test_invalid_input_leaves_routes_usable(void)
{
    uint8 data[] = { 0x5Au, 0x3Cu };
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };

    PduR_LSduRRxIndication(2u, &pdu);
    PduR_LSduRRxIndication(0u, NULL_PTR);
    pdu.SduDataPtr = NULL_PTR;
    PduR_LSduRRxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(0u, host_schm_entry_count());
    CHECK_COM_SIGNALS(0u, 0u);

    pdu.SduDataPtr = data;
    PduR_LSduRRxIndication(0u, &pdu);
    CHECK_COM_SIGNALS(0u, 0x3Cu);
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
#ifndef TEST_DEV_ERROR_DETECT
    RUN_TEST(test_uninitialized_router_does_not_deliver_to_ready_com);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    PduR_Init(NULL_PTR);
    RUN_TEST(test_routes_select_distinct_com_ipdus);
#ifndef TEST_DEV_ERROR_DETECT
    RUN_TEST(test_invalid_input_leaves_routes_usable);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    return UNITY_END();
}
