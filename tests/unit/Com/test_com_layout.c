/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_layout.c
 * @brief Check receive layouts and transmit deadline configuration.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_Internal.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "PduR_Com.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_schm.h"
#include "unity.h"

/* Reverse the references so neither I-PDU index is its signal handle. */
const Com_RxIPduConfigType Com_RxIPdus[] = { { { 2u, 0u, 1u }, COM_IMMEDIATE },
                                             { { 2u, 1u, 1u }, COM_DEFERRED } };
const uint32 Com_RxIPduCount = 2u;
const Com_SignalIdType Com_RxSignalRefs[] = { 1u, 0u };
const Com_SignalConfigType Com_RxSignalConfigs[] = {
    { 7u, 16u, COM_BIG_ENDIAN, COM_UINT16, 0xABCDu },
    { 0u, 16u, COM_LITTLE_ENDIAN, COM_UINT16, 0u }
};
const uint32 Com_RxSignalCount = 2u;

static unsigned attempts;

static void unexpected_timeout(CbkHandleIdType handle)
{
    (void)handle;
    TEST_FAIL_MESSAGE("Unexpected transmit timeout");
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = {
    unexpected_timeout, unexpected_timeout
};

Std_ReturnType PduR_ComTransmit(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(Com_TxIPdus[1].PduRId, TxPduId);
    TEST_ASSERT_EQUAL_UINT32(2u, PduInfoPtr->SduLength);
    ++attempts;
    return E_NOT_OK;
}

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
    TEST_ASSERT_EQUAL_HEX16(0xABCDu, value);
    data[0] = 0u;
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(0u, &value));
    TEST_ASSERT_EQUAL_HEX16(0x1234u, value);
}

static void test_invalid_signal_layouts(void)
{
    const Com_RxIPduConfigType overlap = { { 2u, 0u, 2u }, COM_IMMEDIATE };
    const Com_RxIPduConfigType short_ipdu = { { 1u, 0u, 1u }, COM_DEFERRED };
    boolean short_layout[2] = { FALSE };
    boolean short_frame[2] = { FALSE };
    boolean shared[2] = { FALSE };
    Com_RxIPduConfigType invalid = Com_RxIPdus[0];

    invalid.SignalProcessing = (Com_SignalProcessingType)2;
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&invalid, 2u, shared));

    /* Both definitions use the first two bytes. They cannot share an
     * I-PDU, and neither fits a route that accepts one byte. */
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&Com_RxIPdus[0], 1u, short_frame));
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&short_ipdu, 2u, short_layout));
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&overlap, 2u, shared));
}

static boolean valid_tx_ipdu(const Com_TxIPduConfigType *ipdu)
{
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };

    return Com_ValidateTxIPdu(ipdu, assigned);
}

static void test_tx_deadline_configuration(void)
{
    const Com_TxTimeoutCallbackType
        incomplete[COM_TX_TIMEOUT_CALLBACK_COUNT] = { unexpected_timeout, 0 };
    Com_TxIPduConfigType bound = Com_TxIPdus[0];
    Com_TxIPduConfigType unbound = Com_TxIPdus[1];

    TEST_ASSERT_FALSE(
        Com_CallbacksBound(incomplete, COM_TX_TIMEOUT_CALLBACK_COUNT));
    TEST_ASSERT_TRUE(valid_tx_ipdu(&bound));
    bound.TimeoutTicks = 0u;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&bound));

    unbound.FirstTimeoutTicks = 0u;
    unbound.TimeoutTicks = 3u;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&unbound));
    unbound.FirstTimeoutTicks = 5u;
    TEST_ASSERT_TRUE(valid_tx_ipdu(&unbound));
    unbound.TimeoutTicks = 0u;
    TEST_ASSERT_TRUE(valid_tx_ipdu(&unbound));
}

static void test_rejection_with_monitoring_disabled(void)
{
    const uint8 value = 1u;

    attempts = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_LimitValue, &value));
    Com_MainFunctionTx_Host();
    /* This I-PDU has no callback. Observe the timer before another tick
     * could hide an erroneous one-tick start (SWS_Com_00333). */
    const Com_TxDeadlineType *deadline =
        &Com_TxDeadlines[ComConf_ComIPdu_Limit];
    TEST_ASSERT_FALSE(deadline->Started);
    TEST_ASSERT_EQUAL_UINT32(0u, deadline->RemainingTicks);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, attempts);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_network_order_and_incomplete_read);
    RUN_TEST(test_invalid_signal_layouts);
    RUN_TEST(test_tx_deadline_configuration);
    RUN_TEST(test_rejection_with_monitoring_disabled);
    return UNITY_END();
}
