/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_layout.c
 * @brief Compare two independent network layouts with the same payload.
 */

#include "Com.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "Std_Types.h"

#include "host_schm.h"
#include "unity.h"

/* Reverse the references so neither I-PDU index is its signal handle. */
const Com_IPduConfigType Com_RxIPdus[] = { { 2u, 0u, 1u }, { 2u, 1u, 1u } };
const uint32 Com_RxIPduCount = 2u;
const Com_SignalIdType Com_RxSignalRefs[] = { 1u, 0u };
const Com_SignalConfigType Com_RxSignalConfigs[] = {
    { 7u, 16u, COM_BIG_ENDIAN, COM_UINT16, 0xABCDu },
    { 0u, 16u, COM_LITTLE_ENDIAN, COM_UINT16, 0u }
};
const uint32 Com_RxSignalCount = 2u;

void setUp(void)
{
    Det_Init(NULL_PTR);
    Det_Start();
    Com_Init(NULL_PTR);
}

void tearDown(void)
{
    Com_DeInit();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

static void test_network_order_and_incomplete_read(void)
{
    uint8 data[] = { 0x12u, 0x34u };
    PduInfoType pdu = { data, NULL_PTR, 1u };
    uint16 value = 0u;

    Com_RxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(0u, host_schm_entry_count());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(0u, &value));
    TEST_ASSERT_EQUAL_HEX16(0xABCDu, value);

    pdu.SduLength = sizeof(data);
    Com_RxIndication(0u, &pdu);
    Com_RxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(1u, &value));
    TEST_ASSERT_EQUAL_HEX16(0x3412u, value);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(0u, &value));
    TEST_ASSERT_EQUAL_HEX16(0x1234u, value);
}

static void test_invalid_signal_layouts(void)
{
    const Com_IPduConfigType overlap = { 2u, 0u, 2u };
    const Com_IPduConfigType short_ipdu = { 1u, 0u, 1u };
    boolean short_layout[2] = { FALSE };
    boolean short_frame[2] = { FALSE };
    boolean shared[2] = { FALSE };

    /* Both definitions use the first two bytes. They cannot share an
     * I-PDU, and neither fits a route that accepts one byte. */
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&Com_RxIPdus[0], 1u, short_frame));
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&short_ipdu, 2u, short_layout));
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&overlap, 2u, shared));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_network_order_and_incomplete_read);
    RUN_TEST(test_invalid_signal_layouts);
    return UNITY_END();
}
