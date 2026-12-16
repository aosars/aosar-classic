/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_lsdur_pdur_com.c
 * @brief Check both routes from the LSduR boundary through Com.
 */

#include "LSduR.h"
#include "LSduR_CanIf.h"
#include "PduR.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "Std_Types.h"

#include "com_fixture.h"
#include "host_det.h"
#include "host_schm.h"
#include "unity.h"

#include <stddef.h>

void setUp(void)
{
    Com_Init(NULL_PTR);
}

void tearDown(void)
{
    end_com_case(__LINE__);
}

static void test_both_routes_update_only_their_own_signal(void)
{
    uint8 data[] = { 0x5Au, 0x11u, 0x22u, 0x33u, 4u, 5u, 6u, 7u };
    PduInfoType pdu = { data, NULL_PTR, 4u };

    LSduR_CanIfRxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(1u, host_schm_entry_count());
    CHECK_COM_SIGNALS(0x5Au, 0u);

    data[0] = 0xF0u;
    data[1] = 0x3Cu;
    pdu.SduLength = 2u;
    LSduR_CanIfRxIndication(1u, &pdu);
    CHECK_COM_SIGNALS(0x5Au, 0x3Cu);

    data[0] = 0xA5u;
    pdu.SduLength = sizeof(data);
    LSduR_CanIfRxIndication(0u, &pdu);
    data[0] = 0u;
    data[1] = 0u;
    CHECK_COM_SIGNALS(0xA5u, 0x3Cu);

    const size_t before = host_schm_entry_count();
    pdu.SduLength = 1u;
    LSduR_CanIfRxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    CHECK_COM_SIGNALS(0xA5u, 0x3Cu);
}

int main(void)
{
    Det_Init(&host_det_config);
    Det_Start();
    PduR_Init(NULL_PTR);
    LSduR_Init(NULL_PTR);

    UNITY_BEGIN();
    RUN_TEST(test_both_routes_update_only_their_own_signal);
    return UNITY_END();
}
