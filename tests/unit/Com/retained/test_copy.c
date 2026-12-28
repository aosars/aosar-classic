/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_copy.c
 * @brief Observe retained IF payloads at a serial PduR boundary without CAN.
 */

#include "Com_Cfg.h"
#include "Com.h"
#include "Com_Config.h"
#include "Com_GroupConfig.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "PduR_Com.h"
#include "SchM_Com.h"
#include "Std_Types.h"
#include "host_det.h"
#include "host_schm.h"
#include "unity.h"

#include <stdint.h>
#include <string.h>

const Com_IpduGroupConfigType Com_IpduGroups[COM_IPDU_GROUP_COUNT] = {
    { COM_GROUP_TX, 0u, 2u },
    { COM_GROUP_TX, 2u, 1u },
    { COM_GROUP_RX, 3u, 2u },
    { COM_GROUP_RX, 5u, 1u }
};
const PduIdType Com_IpduGroupMembers[COM_IPDU_GROUP_REF_COUNT] = { 0u, 1u, 0u,
                                                                   0u, 1u, 0u };

const uint32 Com_RxIPduCount = COM_RX_IPDU_COUNT;
const uint32 Com_RxSignalCount = COM_RX_SIGNAL_COUNT;
const Com_RxIPduConfigType Com_RxIPdus[COM_RX_IPDU_COUNT] = {
    { .Layout = { 8u, 0u, 1u, COM_NORMAL }, .Retention = { 1u, 8u } },
    { .Layout = { 64u, 1u, 1u, COM_NORMAL },
      .Retention = { 2u, 2u },
      .CalloutSlot = 1u },
    { .Layout = { 8u, 2u, 2u, COM_NORMAL }, .Retention = { 3u, 1u } },
    { .Layout = { 8u, 4u, 1u, COM_NORMAL },
      .Retention = { 4u, 4u },
      .SignalProcessing = COM_DEFERRED }
};
const Com_SignalIdType Com_RxSignalRefs[COM_RX_SIGNAL_COUNT] = { 0u, 1u, 2u, 4u,
                                                                 3u };
static const Com_ArrayConfigType tail = { .Length = 7u };
const Com_SignalConfigType Com_RxSignalConfigs[COM_RX_SIGNAL_COUNT] = {
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 504u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 8u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &tail }
};
const Com_RxAckConfigType Com_RxAcks[COM_RX_SIGNAL_COUNT] = {
    [4] = { TRUE, 0u, 2u }, [3] = { TRUE, 0u, 3u }
};
const Com_RxPolicyType Com_RxPolicies[COM_RX_SIGNAL_COUNT] = {
    [1] = { .FirstTimeoutTicks = 2u, .TimeoutTicks = 4u, .Notify = TRUE }
};

/* Only the borrowed route carries CAN_ID_32, in a separate slot space. */
static const Com_CanId32Type default_id = { { 0x23u, 1u, 0u, 0u } };
static const Com_MetaDataConfigType metadata = { 0u, &default_id };

const Com_TxIPduConfigType Com_TxIPdus[COM_TX_IPDU_COUNT] = {
    { .Layout = { 8u, 0u, 1u, COM_NORMAL },
      .Retention = { 1u, 8u },
      .ClearUpdateBit = COM_CLEAR_ON_CONFIRMATION,
      .PduRId = 2u },
    { .Layout = { 64u, 1u, 1u, COM_NORMAL },
      .Retention = { 2u, 4u },
      .MinimumDelayTicks = 3u,
      .ClearUpdateBit = COM_CLEAR_ON_TRANSMIT,
      .PduRId = 0u },
    { .Layout = { 8u, 2u, 1u, COM_NORMAL },
      .PduRId = 1u,
      .MetaData = &metadata }
};
const Com_SignalIdType Com_TxSignalRefs[COM_TX_SIGNAL_COUNT] = { 5u, 6u, 7u };
static const Com_TxNotificationType tx_ack = { 0u, 0u };
const Com_TxSignalConfigType Com_TxSignalConfigs[COM_TX_SIGNAL_COUNT] = {
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .HasUpdateBit = TRUE,
      .UpdateBitPosition = 8u,
      .AckNotification = &tx_ack },
    { .Layout = { 504u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .HasUpdateBit = TRUE,
      .AckNotification = &tx_ack },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR } }
};

/** @brief Only the data pointers survive an accepted copy request. */
typedef struct
{
    const uint8 *Source;  /**< Static test data until release. */
    uint8 *Target;        /**< Com destination until completion. */
    PduLengthType Length; /**< Bytes requested by Com. */
    unsigned Starts;      /**< Requests, including synchronous rejection. */
    unsigned Releases;    /**< Calls to the matching PduR handle. */
} Copy;

/* The peer observes two delayed routes and two with an ACK deadline. */
#define PEER_RX_ROUTES 4u
_Static_assert(PEER_RX_ROUTES == COM_RX_IPDU_COUNT,
               "Expected two delayed and two time-sensitive Rx routes");
static Copy copies[PEER_RX_ROUTES];
static _Alignas(8) uint8 input[PEER_RX_ROUTES][72];
static unsigned rx_acks[PEER_RX_ROUTES];
static boolean releasing[PEER_RX_ROUTES];

static const PduIdType owner[] = { 1u, 2u, 0u };
#define PEER_TX_ROUTES (sizeof(owner) / sizeof(owner[0]))
_Static_assert(PEER_TX_ROUTES == COM_TX_IPDU_COUNT,
               "Expected two retained Tx routes and one borrowed route");
static const uint8 *sent[PEER_TX_ROUTES];
static unsigned writes[PEER_TX_ROUTES];
static unsigned tx_acks;
static boolean reject;
static boolean immediate;
static boolean restart_during_submit;
static boolean restart_after_confirmation;
static boolean restart_during_inspection;
static boolean reuse_on_release;
static boolean veto;
static unsigned indications;
static PduLengthType indicated_length;
static unsigned expiries;

static boolean inspect(PduIdType id, const PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(1u, id);
    TEST_ASSERT_NOT_NULL(pdu);
    TEST_ASSERT_EQUAL_PTR(input[1], pdu->SduDataPtr);
    indicated_length = pdu->SduLength;
    ++indications;
    if (restart_during_inspection) {
        Com_IpduGroupStop(2u);
        Com_IpduGroupStart(2u, FALSE);
    }
    return !veto;
}

static void expire(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(0u, handle);
    ++expiries;
}

const Com_RxIpduCalloutType Com_RxIpduCallouts[COM_RX_CALLOUT_COUNT] = {
    inspect
};
const Com_RxTimeoutCallbackType
    Com_RxTimeoutCallbacks[COM_RX_TIMEOUT_CALLBACK_COUNT] = { expire };

static void acknowledge_rx(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_LESS_THAN_UINT32(COM_RX_IPDU_COUNT, handle);
    ++rx_acks[handle];
}

static void acknowledge_tx(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(0u, handle);
    ++tx_acks;
}

const Com_RxAckCallbackType Com_RxAckCallbacks[COM_RX_ACK_CALLBACK_COUNT] = {
    acknowledge_rx
};
const Com_TxAckCallbackType Com_TxAckCallbacks[COM_TX_ACK_CALLBACK_COUNT] = {
    acknowledge_tx
};

static void send_value(PduIdType id, uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK,
        Com_SendSignal((Com_SignalIdType)(COM_RX_SIGNAL_COUNT + id), &value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
}

/* MISRA C:2025 R11.4, host probe only. Check the alignment of actual
 * buffers, never convert an integer back to a pointer. */
static void check_alignment(const uint8 *payload, uint32 alignment)
{
    TEST_ASSERT_NOT_NULL(payload);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, alignment);
    TEST_ASSERT_EQUAL_UINT32(0u, (uintptr_t)payload % alignment);
}

/* Return handles differ from the PduR source handles. */
Std_ReturnType PduR_ComTransmit(PduIdType id, const PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_LESS_THAN_UINT32(COM_TX_IPDU_COUNT, id);
    const PduIdType local = owner[id];
    TEST_ASSERT_NOT_NULL(pdu);
    TEST_ASSERT_NOT_NULL(pdu->SduDataPtr);
    TEST_ASSERT_EQUAL_UINT32(Com_TxIPdus[local].Layout.Length, pdu->SduLength);
    if (local == 2u) {
        TEST_ASSERT_NOT_NULL(pdu->MetaDataPtr);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(default_id.Bytes, pdu->MetaDataPtr, 4u);
    } else {
        TEST_ASSERT_NULL(pdu->MetaDataPtr);
    }
    ++writes[local];
    if (restart_during_submit) {
        Com_IpduGroupStop(0u);
        Com_IpduGroupStart(0u, TRUE);
    }
    if (reject) {
        return E_NOT_OK;
    }
    if (immediate) {
        Com_TxConfirmation(local, E_OK);
        if (restart_after_confirmation) {
            Com_IpduGroupStop(0u);
            Com_IpduGroupStart(0u, TRUE);
            send_value(local, 0xD1u);
        }
        if (restart_during_submit || restart_after_confirmation) {
            /* Both orders still belong to the returning submission. */
            uint8 output[64] = { 0u };
            PduInfoType next = { output, NULL_PTR, sizeof(output) };
            TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                                    Com_TriggerTransmit(local, &next));
            TEST_ASSERT_EQUAL_UINT32(sizeof(output), next.SduLength);
            TEST_ASSERT_EACH_EQUAL_HEX8(0u, output, sizeof(output));
        }
    } else if (local != 2u) {
        check_alignment(pdu->SduDataPtr,
                        Com_TxIPdus[local].Retention.Alignment);
        sent[local] = pdu->SduDataPtr;
    }
    return E_OK;
}

Std_ReturnType Aosar_ComStartRxCopy(PduIdType id, const uint8 *src, uint8 *dest,
                                    PduLengthType length, boolean finishInline)
{
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_LESS_THAN_UINT32(COM_RX_IPDU_COUNT, id);
    TEST_ASSERT_EQUAL_PTR(input[id], src);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(Com_RxIPdus[id].Layout.Length, length);
    check_alignment(dest, Com_RxIPdus[id].Retention.Alignment);
    TEST_ASSERT_EQUAL(id >= 2u, finishInline);
    ++copies[id].Starts;
    if (reject) {
        return E_NOT_OK;
    }
    copies[id].Source = src;
    copies[id].Target = dest;
    copies[id].Length = length;
    if (finishInline || immediate) {
        (void)memcpy(dest, src, length);
        if (!finishInline) {
            Aosar_ComRxCopyComplete(id, E_OK);
        }
    }
    return E_OK;
}

void PduR_ComReleaseRxBuffer(PduIdType id)
{
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_LESS_THAN_UINT32(COM_RX_IPDU_COUNT, id);
    TEST_ASSERT_FALSE(releasing[id]);
    releasing[id] = TRUE;
    ++copies[id].Releases;
    copies[id].Source = NULL_PTR;
    copies[id].Target = NULL_PTR;
    (void)memset(input[id], 0xEE, sizeof(input[id]));
    if (reuse_on_release) {
        reuse_on_release = FALSE;
        const PduInfoType next = { input[id], NULL_PTR, 8u };
        Com_RxIndication(id, &next);
    }
    releasing[id] = FALSE;
}

void setUp(void)
{
    host_schm_reset();
    host_det_clear();
    reject = FALSE;
    immediate = FALSE;
    restart_during_submit = FALSE;
    restart_after_confirmation = FALSE;
    restart_during_inspection = FALSE;
    reuse_on_release = FALSE;
    veto = FALSE;
    indications = 0u;
    indicated_length = 0u;
    tx_acks = 0u;
    expiries = 0u;
    for (unsigned i = 0u; i < COM_RX_IPDU_COUNT; ++i) {
        copies[i] = (Copy){ .Source = NULL_PTR, .Target = NULL_PTR };
        releasing[i] = FALSE;
        rx_acks[i] = 0u;
    }
    for (unsigned i = 0u; i < COM_TX_IPDU_COUNT; ++i) {
        writes[i] = 0u;
        sent[i] = NULL_PTR;
    }
    Com_Init(NULL_PTR);
    TEST_ASSERT_EQUAL(COM_INIT, Com_GetStatus());
    Com_IpduGroupStart(0u, TRUE);
    Com_IpduGroupStart(2u, TRUE);
}

void tearDown(void)
{
    Com_DeInit();
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static void check_loss(size_t index, uint8 service)
{
    const host_det_event *event = host_det_get(index);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(50u, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(0u, event->instance_id);
    TEST_ASSERT_EQUAL_UINT8(service, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(0x06u, event->error_id);
}

static void receive(PduIdType id, uint8 value, PduLengthType length)
{
    TEST_ASSERT_LESS_THAN_UINT32(COM_RX_IPDU_COUNT, id);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(sizeof(input[id]), length);
    (void)memset(input[id], value, sizeof(input[id]));
    const PduInfoType pdu = { input[id], NULL_PTR, length };
    Com_RxIndication(id, &pdu);
}

static void check_value(Com_SignalIdType id, uint8 expected)
{
    uint8 value = 0xFFu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(id, &value));
    TEST_ASSERT_EQUAL_UINT8(expected, value);
}

static void complete(PduIdType id, Std_ReturnType result)
{
    const Copy *copy = &copies[id];
    TEST_ASSERT_NOT_NULL(copy->Source);
    TEST_ASSERT_NOT_NULL(copy->Target);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(64u, copy->Length);
    (void)memcpy(copy->Target, copy->Source, copy->Length);
    Aosar_ComRxCopyComplete(id, result);
}

/* The first entry in the next batch must not reuse an outstanding image. */
static void test_tx_hold(void)
{
    send_value(0u, 0xA1u);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_NOT_NULL(sent[0]);
    send_value(0u, 0xA2u);
    send_value(1u, 0xB1u);
    send_value(2u, 0xC1u);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, writes[0]);
    TEST_ASSERT_EQUAL_UINT(1u, writes[2]);
    TEST_ASSERT_NOT_NULL(sent[1]);
    TEST_ASSERT_EQUAL_HEX8(0xA1u, sent[0][0]);
    TEST_ASSERT_EQUAL_HEX8(0xB1u, sent[1][63]);
    Com_TxConfirmation(0u, E_NOT_OK);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, writes[0]);
    TEST_ASSERT_EQUAL_HEX8(0xA2u, sent[0][0]);
    Com_TxConfirmation(0u, E_OK);
    Com_TxConfirmation(1u, E_OK);
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

/* Each last stop reports once. The old result has no credit after restart. */
static void test_tx_stop(void)
{
    Com_IpduGroupStart(1u, TRUE);
    send_value(0u, 0x18u);
    send_value(1u, 0x19u);
    Com_MainFunctionTx_Host();
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    check_loss(0u, 0x04u);
    Com_IpduGroupStop(1u);
    Com_IpduGroupStop(1u);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
    check_loss(1u, 0x04u);
    Com_IpduGroupStart(0u, TRUE);
    send_value(0u, 0x29u);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, writes[0]);
    Com_TxConfirmation(1u, E_NOT_OK);
    Com_TxConfirmation(0u, E_OK);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, writes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x29u, sent[0][0]);
    Com_TxConfirmation(0u, E_OK);
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
}

static void test_tx_inline_and_reject(void)
{
    reject = TRUE;
    send_value(0u, 2u);
    Com_MainFunctionTx_Host();
    reject = FALSE;
    immediate = TRUE;
    send_value(0u, 3u);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, writes[0]);
    send_value(1u, 4u);
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

/* A rejected lower request never lent the bytes, even across a stop. */
static void test_tx_stop_during_submit(void)
{
    restart_during_submit = TRUE;
    reject = TRUE;
    send_value(0u, 0x33u);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
    reject = FALSE;
    send_value(0u, 0x44u);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    check_loss(0u, 0x04u);
    Com_TxConfirmation(0u, E_NOT_OK);
    immediate = TRUE;
    send_value(0u, 0x55u);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(3u, writes[0]);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
    check_loss(1u, 0x04u);
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
}

/* Returning from the old submission cannot reload MDT or clear new bits. */
static void test_tx_confirm_then_restart(void)
{
    restart_after_confirmation = TRUE;
    immediate = TRUE;
    send_value(1u, 0xA1u);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, tx_acks);
    immediate = FALSE;
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, writes[1]);
    TEST_ASSERT_NOT_NULL(sent[1]);
    TEST_ASSERT_EQUAL_HEX8(0xD1u, sent[1][63]);
    TEST_ASSERT_EQUAL_HEX8(1u, sent[1][0]);
    Com_TxConfirmation(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, tx_acks);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

/* An independent pull has a result even without a routed pull binding. */
static void test_tx_independent_pull(void)
{
    uint8 bytes[8] = { 0 };
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
    const uint8 value = 0x37u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(COM_RX_SIGNAL_COUNT, &value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(0u, &pdu));
    TEST_ASSERT_EQUAL_HEX8(value, bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(1u, bytes[1]);
    Com_TxConfirmation(0u, E_OK);
    Com_TxConfirmation(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, tx_acks);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(0u, &pdu));
    TEST_ASSERT_EQUAL_HEX8(0u, bytes[1]);
    send_value(0u, 0x5Bu);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, writes[0]);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(0u, &pdu));
    TEST_ASSERT_EQUAL_HEX8(value, bytes[0]);
    Com_TxConfirmation(0u, E_NOT_OK);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, writes[0]);
    TEST_ASSERT_NOT_NULL(sent[0]);
    TEST_ASSERT_EQUAL_HEX8(0x5Bu, sent[0][0]);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(0u, &pdu));
    Com_TxConfirmation(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, tx_acks);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

static void test_tx_multiple_losses(void)
{
    send_value(0u, 0x42u);
    send_value(1u, 0x43u);
    send_value(2u, 0x44u);
    Com_MainFunctionTx_Host();
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
    check_loss(0u, 0x04u);
    check_loss(1u, 0x04u);
    Com_TxConfirmation(1u, E_OK);
    Com_TxConfirmation(0u, E_NOT_OK);
    Com_TxConfirmation(2u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
}

static void test_rx_overlap(void)
{
    receive(0u, 0x11u, 4u);
    check_value(0u, 0x11u);
    TEST_ASSERT_EQUAL_UINT(0u, copies[0].Starts);
    TEST_ASSERT_EQUAL_UINT(1u, copies[0].Releases);
    receive(0u, 0x12u, 5u);
    receive(1u, 0x78u, 64u);
    TEST_ASSERT_EQUAL_UINT32(5u, copies[0].Length);
    TEST_ASSERT_EQUAL_UINT32(64u, copies[1].Length);
    TEST_ASSERT_EQUAL_UINT(1u, copies[0].Releases);
    check_value(0u, 0x11u);
    complete(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, copies[1].Releases);
    check_value(1u, 0x78u);
    complete(0u, E_OK);
    check_value(0u, 0x12u);
    TEST_ASSERT_EQUAL_UINT(2u, copies[0].Releases);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

/* Reset the shared deadline at indication, never at DMA completion. */
static void test_rx_indication_timing(void)
{
    Com_MainFunctionRx_Host();
    receive(1u, 0x61u, 64u);
    TEST_ASSERT_EQUAL_UINT(1u, indications);
    TEST_ASSERT_EQUAL_UINT32(64u, indicated_length);
    Com_MainFunctionRx_Host();
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, expiries);
    complete(1u, E_OK);
    Com_MainFunctionRx_Host();
    check_value(1u, 0x61u);
    TEST_ASSERT_EQUAL_UINT(0u, expiries);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, expiries);
    TEST_ASSERT_EQUAL_UINT(1u, indications);
    Com_MainFunctionRx_Host();
    veto = TRUE;
    receive(1u, 0x62u, 64u);
    TEST_ASSERT_EQUAL_UINT(2u, indications);
    TEST_ASSERT_EQUAL_UINT(1u, copies[1].Starts);
    TEST_ASSERT_EQUAL_UINT(2u, copies[1].Releases);
    for (unsigned i = 0u; i < 3u; ++i) {
        Com_MainFunctionRx_Host();
        TEST_ASSERT_EQUAL_UINT(1u, expiries);
    }
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, expiries);
    check_value(1u, 0x61u);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

/* A final stop inside a successful hook revokes the pre-stop frame. */
static void test_rx_restart_during_hook(void)
{
    receive(1u, 0x31u, 64u);
    complete(1u, E_OK);
    check_value(1u, 0x31u);
    restart_during_inspection = TRUE;
    receive(1u, 0x32u, 64u);
    TEST_ASSERT_EQUAL_UINT(2u, indications);
    TEST_ASSERT_EQUAL_UINT(1u, copies[1].Starts);
    TEST_ASSERT_EQUAL_UINT(2u, copies[1].Releases);
    Aosar_ComRxCopyComplete(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, copies[1].Releases);
    check_value(1u, 0x31u);
    restart_during_inspection = FALSE;
    receive(1u, 0x43u, 64u);
    TEST_ASSERT_EQUAL_UINT(2u, copies[1].Starts);
    check_value(1u, 0x31u);
    complete(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT(3u, copies[1].Releases);
    check_value(1u, 0x43u);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

static void test_rx_failure(void)
{
    receive(0u, 0x53u, 8u);
    complete(0u, E_NOT_OK);
    Aosar_ComRxCopyComplete(0u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(1u, copies[0].Releases);
    check_value(0u, 0u);
    reject = TRUE;
    receive(1u, 0x54u, 64u);
    TEST_ASSERT_EQUAL_UINT(1u, copies[1].Releases);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
    check_loss(0u, 0x42u);
    check_loss(1u, 0x42u);
    reject = FALSE;
    immediate = TRUE;
    receive(0u, 0x55u, 8u);
    check_value(0u, 0x55u);
    TEST_ASSERT_EQUAL_UINT(2u, copies[0].Releases);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
}

static void test_rx_stop(void)
{
    Com_IpduGroupStart(3u, TRUE);
    receive(0u, 0x31u, 8u);
    Com_IpduGroupStop(3u);
    complete(0u, E_OK);
    check_value(0u, 0x31u);
    receive(0u, 0x32u, 8u);
    Com_IpduGroupStop(2u);
    Com_IpduGroupStart(2u, FALSE);
    complete(0u, E_OK);
    check_value(0u, 0x31u);
    TEST_ASSERT_EQUAL_UINT(2u, copies[0].Releases);
    Com_IpduGroupStop(2u);
    receive(0u, 0x33u, 8u);
    TEST_ASSERT_EQUAL_UINT(2u, copies[0].Starts);
    TEST_ASSERT_EQUAL_UINT(3u, copies[0].Releases);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

/* The hook sees the complete frame. Only configured bytes enter the copy. */
static void test_rx_surplus(void)
{
    receive(0u, 0x21u, 9u);
    TEST_ASSERT_EQUAL_UINT32(8u, copies[0].Length);
    complete(0u, E_OK);
    check_value(0u, 0x21u);
    TEST_ASSERT_EQUAL_UINT(1u, copies[0].Releases);
    Com_MainFunctionRx_Host();
    receive(1u, 0x32u, 65u);
    TEST_ASSERT_EQUAL_UINT32(65u, indicated_length);
    TEST_ASSERT_EQUAL_UINT32(64u, copies[1].Length);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, expiries);
    complete(1u, E_OK);
    check_value(1u, 0x32u);
    TEST_ASSERT_EQUAL_UINT(1u, copies[1].Releases);

    /* A surplus byte cannot turn an oversized dynamic tail into valid data. */
    receive(2u, 0x44u, 8u);
    receive(2u, 0x55u, 9u);
    check_value(2u, 0x55u);
    uint8 data[7] = { 0 };
    uint32 length = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignal(4u, data, &length));
    TEST_ASSERT_EQUAL_UINT32(7u, length);
    TEST_ASSERT_EACH_EQUAL_HEX8(0x44u, data, 7u);
    TEST_ASSERT_EQUAL_UINT(1u, rx_acks[2]);
    TEST_ASSERT_EQUAL_UINT(2u, copies[2].Releases);
}

static void test_rx_ack_timing(void)
{
    receive(2u, 0x43u, 8u);
    TEST_ASSERT_EQUAL_UINT(1u, rx_acks[2]);
    check_value(2u, 0x43u);
    receive(3u, 0x54u, 8u);
    TEST_ASSERT_EQUAL_UINT(0u, rx_acks[3]);
    check_value(3u, 0u);
    TEST_ASSERT_EQUAL_UINT(1u, copies[2].Releases);
    TEST_ASSERT_EQUAL_UINT(1u, copies[3].Releases);
    reject = TRUE;
    receive(3u, 0x65u, 8u);
    TEST_ASSERT_EQUAL_UINT(0u, rx_acks[3]);
    check_value(3u, 0u);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, rx_acks[3]);
    TEST_ASSERT_EQUAL_UINT(2u, copies[3].Releases);
    check_value(3u, 0x54u);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, rx_acks[3]);
    check_value(3u, 0x54u);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    check_loss(0u, 0x42u);
}

static void test_rx_release_and_reuse(void)
{
    receive(0u, 0x22u, 8u);
    const PduInfoType duplicate = { input[0], NULL_PTR, 8u };
    Com_RxIndication(0u, &duplicate);
    Aosar_ComRxCopyComplete(COM_RX_IPDU_COUNT, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, copies[0].Starts);
    TEST_ASSERT_EQUAL_UINT(0u, copies[0].Releases);
    Com_IpduGroupStop(2u);
    Com_IpduGroupStart(2u, TRUE);
    reuse_on_release = TRUE;
    complete(0u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    check_loss(0u, 0x42u);
    check_value(0u, 0u);
    TEST_ASSERT_EQUAL_UINT(2u, copies[0].Starts);
    complete(0u, E_OK);
    check_value(0u, 0xEEu);
    TEST_ASSERT_EQUAL_UINT(2u, copies[0].Releases);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
}

/* A second return on the same handle must wait for the first to finish. */
static void test_rx_serial_release(void)
{
    receive(0u, 0x22u, 8u);
    reuse_on_release = TRUE;
    immediate = TRUE;
    complete(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, copies[0].Releases);
    check_value(0u, 0xEEu);
    immediate = FALSE;
    receive(0u, 0x33u, 8u);
    reuse_on_release = TRUE;
    reject = TRUE;
    complete(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT(4u, copies[0].Releases);
    check_value(0u, 0x33u);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    check_loss(0u, 0x42u);
}

/* Give TP a real byte budget so only the retention rule rejects it. */
static void check_layout(Com_IPduType type, uint32 slot, uint32 alignment,
                         boolean valid)
{
    uint8 mask[8];
    Com_LayoutCheckType check = { .Occupied = mask,
                                  .MaskBytes = 8u,
                                  .TpCapacity = 8u };
    Com_RxLayoutStateType state = { 0 };
    Com_RxIPduConfigType rx = Com_RxIPdus[0];
    rx.Layout.Type = type;
    rx.Retention = (Com_RetentionType){ slot, alignment };
    TEST_ASSERT_EQUAL(valid, Com_ValidateRxLayout(&rx, 8u, &state, &check));
    check.TpBytes = 0u;
    Com_TxIPduConfigType tx = Com_TxIPdus[0];
    tx.Layout.Type = type;
    tx.Retention = rx.Retention;
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };
    uint32 timeout = 0u;
    TEST_ASSERT_EQUAL(valid,
                      Com_ValidateTxLayout(&tx, assigned, &check, &timeout));
    if (valid && (slot != 0u)) {
        tx.TriggerTransmit = TRUE;
        assigned[0] = FALSE;
        TEST_ASSERT_FALSE(
            Com_ValidateTxLayout(&tx, assigned, &check, &timeout));
        tx.TriggerTransmit = FALSE;
        tx.MetaData = &metadata;
        assigned[0] = FALSE;
        TEST_ASSERT_FALSE(
            Com_ValidateTxLayout(&tx, assigned, &check, &timeout));
        rx.MetaData = &metadata;
        state = (Com_RxLayoutStateType){ 0 };
        TEST_ASSERT_FALSE(Com_ValidateRxLayout(&rx, 8u, &state, &check));
    }
}

static void test_retained_layout(void)
{
    check_layout(COM_TP, 0u, 0u, TRUE);
    check_layout(COM_TP, 1u, 2u, FALSE);
    check_layout(COM_NORMAL, 0u, 0u, TRUE);
    check_layout(COM_NORMAL, 0u, 8u, FALSE);
    check_layout(COM_NORMAL, 1u, 0u, FALSE);
    check_layout(COM_NORMAL, 1u, 1u, TRUE);
    check_layout(COM_NORMAL, 1u, 3u, FALSE);
    check_layout(COM_NORMAL, 2u, 8u, TRUE);
    check_layout(COM_NORMAL, 2u, 9u, FALSE);
    check_layout(COM_NORMAL, 5u, 8u, FALSE);
}

int main(void)
{
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_tx_hold);
    RUN_TEST(test_tx_stop);
    RUN_TEST(test_tx_inline_and_reject);
    RUN_TEST(test_tx_stop_during_submit);
    RUN_TEST(test_tx_confirm_then_restart);
    RUN_TEST(test_tx_independent_pull);
    RUN_TEST(test_tx_multiple_losses);
    RUN_TEST(test_rx_overlap);
    RUN_TEST(test_rx_indication_timing);
    RUN_TEST(test_rx_restart_during_hook);
    RUN_TEST(test_rx_failure);
    RUN_TEST(test_rx_stop);
    RUN_TEST(test_rx_surplus);
    RUN_TEST(test_rx_ack_timing);
    RUN_TEST(test_rx_release_and_reuse);
    RUN_TEST(test_rx_serial_release);
    RUN_TEST(test_retained_layout);
    return UNITY_END();
}
