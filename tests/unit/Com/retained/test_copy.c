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
#include "Dem.h"
#include "Det.h"
#include "PduR_Cfg.h"
#include "PduR_Com.h"
#include "SchM_Com.h"
#include "Std_Types.h"
#include "host_det.h"
#include "host_schm.h"
#include "unity.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Vary one binding or swap the two IF slots without changing capacity. */
#ifdef TEST_MIXED
_Static_assert((PDUR_RX_ROUTE_COUNT == COM_RX_RETAINED_COUNT) &&
                   (PDUR_TP_RX_ROUTE_COUNT == COM_RX_TP_COUNT) &&
                   (PDUR_TX_ROUTE_COUNT == COM_TX_RETAINED_COUNT) &&
                   (PDUR_TP_TX_ROUTE_COUNT == COM_TX_TP_COUNT),
               "The mixed peer must bind every retained IF and TP slot");
#ifndef TEST_TP_RX_SLOT
#define TEST_TP_RX_SLOT 1u
#endif /* !defined(TEST_TP_RX_SLOT) */
#ifndef TEST_TP_SOURCE
#define TEST_TP_SOURCE 2u
#endif /* !defined(TEST_TP_SOURCE) */
#else
#ifndef TEST_RX_LAST
#define TEST_RX_LAST { 4u, 4u }
#endif /* !defined(TEST_RX_LAST) */
#ifndef TEST_TX_LAST
#define TEST_TX_LAST { 2u, 4u }
#endif /* !defined(TEST_TX_LAST) */
#endif /* defined(TEST_MIXED) */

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
    { .Layout = { 64u, 1u, 4u, COM_NORMAL },
      .Retention = { 2u, 2u },
      .CalloutSlot = 1u },
    { .Layout = { 8u, 5u, 2u, COM_NORMAL }, .Retention = { 3u, 1u } },
#ifdef TEST_MIXED
    { .Layout = { 8u, 7u, 1u, COM_TP },
      .TpSlot = TEST_TP_RX_SLOT,
#ifdef TEST_RX_HOLD
      .Retention = { 1u, 1u },
#endif /* defined(TEST_RX_HOLD) */
#else
    { .Layout = { 8u, 7u, 1u, COM_NORMAL },
      .Retention = TEST_RX_LAST,
#endif /* defined(TEST_MIXED) */
      .SignalProcessing = COM_DEFERRED }
};
const Com_SignalIdType Com_RxSignalRefs[COM_RX_SIGNAL_COUNT] = {
    0u, 5u, 6u, 7u, 1u, 2u, 4u, 3u
};
static const Com_ArrayConfigType tail = { .Length = 7u };
const Com_SignalConfigType Com_RxSignalConfigs[COM_RX_SIGNAL_COUNT] = {
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 504u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 8u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &tail },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 24u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR }
};
const Com_RxAckConfigType Com_RxAcks[COM_RX_SIGNAL_COUNT] = {
    [4] = { TRUE, 0u, 2u }, [3] = { TRUE, 0u, 3u }
};
const Com_RxPolicyType Com_RxPolicies[COM_RX_SIGNAL_COUNT] = {
    [5] = { .FirstTimeoutTicks = 2u,
            .TimeoutTicks = 4u,
            .Action = COM_RX_SUBSTITUTE,
            .SubstituteValue = 0xD5u,
            .TimeoutEvent = 65535u,
            .Notify = TRUE },
    [6] = { .TimeoutTicks = 2u,
            .HasUpdateBit = TRUE,
            .UpdateBitPosition = 16u,
            .Action = COM_RX_SUBSTITUTE,
            .SubstituteValue = 0xA7u },
    [7] = { .FirstTimeoutTicks = 0u,
            .TimeoutTicks = 6u,
            .Action = COM_RX_SUBSTITUTE,
            .SubstituteValue = 0xA8u,
            .TimeoutEvent = 1u }
};
const uint32 Com_TimeoutEventIds[COM_TIMEOUT_EVENT_COUNT] = { 1u, 65535u };

/* Only the borrowed route carries CAN_ID_32, in a separate slot space. */
static const Com_CanId32Type default_id = { { 0x23u, 1u, 0u, 0u } };
static const Com_MetaDataConfigType metadata = { 0u, &default_id };

const Com_TxIPduConfigType Com_TxIPdus[COM_TX_IPDU_COUNT] = {
#ifdef TEST_MIXED
    { .Layout = { 8u, 0u, 1u, COM_TP },
      .TpSlot = 1u,
#ifdef TEST_TX_HOLD
      .Retention = { 1u, 8u },
#endif /* defined(TEST_TX_HOLD) */
      .ClearUpdateBit = COM_CLEAR_ON_CONFIRMATION,
      .PduRId = TEST_TP_SOURCE },
    { .Layout = { 64u, 1u, 1u, COM_NORMAL },
      .Retention = { TEST_FIRST_SLOT, 4u },
#else
    { .Layout = { 8u, 0u, 1u, COM_NORMAL },
      .Retention = { 1u, 8u },
      .ClearUpdateBit = COM_CLEAR_ON_CONFIRMATION,
      .PduRId = 2u },
    { .Layout = { 64u, 1u, 1u, COM_NORMAL },
      .Retention = TEST_TX_LAST,
#endif /* defined(TEST_MIXED) */
      .MinimumDelayTicks = 3u,
      .ClearUpdateBit = COM_CLEAR_ON_TRANSMIT,
      .PduRId = 0u },
    { .Layout = { 8u, 2u, 1u, COM_NORMAL },
      .PduRId = 1u,
#ifdef TEST_MIXED
      .Retention = { TEST_SECOND_SLOT, 2u } }
#else
      .MetaData = &metadata }
#endif /* defined(TEST_MIXED) */
};
const Com_SignalIdType Com_TxSignalRefs[COM_TX_SIGNAL_COUNT] = { 8u, 9u, 10u };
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

/* The mixed profile gives the last delayed route to TP. */
#define PEER_RX_ROUTES 4u
_Static_assert(PEER_RX_ROUTES == COM_RX_IPDU_COUNT, "Expected four Rx I-PDUs");
static Copy copies[PEER_RX_ROUTES];
static _Alignas(8) uint8 input[PEER_RX_ROUTES][72];
static unsigned rx_acks[PEER_RX_ROUTES];
static boolean releasing[PEER_RX_ROUTES];

static const PduIdType owner[] = { 1u, 2u, 0u };
#define PEER_TX_ROUTES (sizeof(owner) / sizeof(owner[0]))
_Static_assert(PEER_TX_ROUTES == COM_TX_IPDU_COUNT, "Expected three Tx I-PDUs");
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
static unsigned prefailed;
static unsigned prepassed;
static unsigned zero_prefailed;
static unsigned zero_prepassed;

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

static void check_value(Com_SignalIdType id, uint8 expected)
{
    uint8 value = 0xFFu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(id, &value));
    TEST_ASSERT_EQUAL_UINT8(expected, value);
}

static void expire(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(0u, handle);
    check_value(5u, 0xD5u);
    ++expiries;
}

Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus)
{
    TEST_ASSERT_EQUAL(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_TRUE((EventId == 65535u) || (EventId == 1u));
    if (EventStatus == DEM_EVENT_STATUS_PREFAILED) {
        if (EventId == 1u) {
            ++zero_prefailed;
            check_value(7u, 0xA8u);
        } else {
            ++prefailed;
            TEST_ASSERT_EQUAL_UINT(expiries, prefailed);
        }
    } else {
        TEST_ASSERT_EQUAL_UINT8(DEM_EVENT_STATUS_PREPASSED, EventStatus);
        if (EventId == 1u) {
            ++zero_prepassed;
        } else {
            ++prepassed;
        }
    }
    return E_OK;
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
    prefailed = 0u;
    prepassed = 0u;
    zero_prefailed = 0u;
    zero_prepassed = 0u;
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
    if (id == 1u) {
        /* Distinguish the zero-first field from both neighbours. */
        input[id][3] = (uint8)(value ^ 0x80u);
    }
    const PduInfoType pdu = { input[id], NULL_PTR, length };
    Com_RxIndication(id, &pdu);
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

static void rx_ticks(unsigned count)
{
    for (unsigned i = 0u; i < count; ++i) {
        Com_MainFunctionRx_Host();
    }
}

/* Bytes 0 and 3 share a deadline. Byte 1 has an update bit and starts
 * its own timer on acceptance. The last byte has no deadline. */
static void test_rx_copy_deadline(void)
{
    receive(1u, 0x31u, 64u);
    rx_ticks(3u);
    check_value(6u, 0u);
    complete(1u, E_OK);
    check_value(5u, 0x31u);
    check_value(6u, 0x31u);
    TEST_ASSERT_EQUAL_UINT(1u, prepassed);
    TEST_ASSERT_EQUAL_UINT(0u, prefailed);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, prefailed);
    check_value(6u, 0x31u);
    receive(1u, 0x42u, 64u);
    for (unsigned i = 0u; i < 4u; ++i) {
        Com_MainFunctionRx_Host();
        check_value(6u, 0xA7u);
        TEST_ASSERT_EQUAL_UINT((i == 3u) ? 2u : 1u, prefailed);
    }
    complete(1u, E_OK);
    check_value(5u, 0xD5u);
    check_value(6u, 0xA7u);
    check_value(1u, 0x42u);
    TEST_ASSERT_EQUAL_UINT(1u, prepassed);
    TEST_ASSERT_EQUAL_UINT(2u, copies[1].Releases);
    receive(1u, 0x53u, 64u);
    rx_ticks(8u);
    complete(1u, E_OK);
    check_value(5u, 0xD5u);
    check_value(6u, 0x53u);
    check_value(1u, 0x53u);
    TEST_ASSERT_EQUAL_UINT(4u, prefailed);
    TEST_ASSERT_EQUAL_UINT(1u, prepassed);
    TEST_ASSERT_EQUAL_UINT(3u, copies[1].Releases);
    receive(1u, 0x64u, 64u);
    complete(1u, E_OK);
    check_value(5u, 0x64u);
    check_value(6u, 0x53u);
    TEST_ASSERT_EQUAL_UINT(2u, prepassed);
    TEST_ASSERT_EQUAL_UINT(4u, copies[1].Releases);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

static void test_rx_monitor_switch(void)
{
    Com_DisableReceptionDM(2u);
    receive(1u, 0x64u, 64u);
    Com_EnableReceptionDM(2u);
    complete(1u, E_OK);
    check_value(5u, 0x64u);
    TEST_ASSERT_EQUAL_UINT(0u, prepassed);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, prefailed);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, prefailed);
    receive(1u, 0x75u, 64u);
    Com_DisableReceptionDM(2u);
    Com_EnableReceptionDM(2u);
    complete(1u, E_OK);
    check_value(5u, 0x75u);
    TEST_ASSERT_EQUAL_UINT(0u, prepassed);
    TEST_ASSERT_EQUAL_UINT(2u, copies[1].Releases);
    Com_MainFunctionRx_Host();
    Com_MainFunctionRx_Host();
    check_value(6u, 0x75u);
    TEST_ASSERT_EQUAL_UINT(2u, prefailed);
    receive(1u, 0x86u, 64u);
    complete(1u, E_OK);
    check_value(5u, 0x86u);
    TEST_ASSERT_EQUAL_UINT(1u, prepassed);
    TEST_ASSERT_EQUAL_UINT(3u, copies[1].Releases);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

/* SWS_Com_00716. A monitoring restart cannot revoke a timeout that
 * already applied or extend it to a field still awaiting reception. */
static void test_rx_zero_first(void)
{
    Com_DisableReceptionDM(2u);
    receive(1u, 0x5Bu, 64u);
    Com_EnableReceptionDM(2u);
    rx_ticks(2u);
    check_value(7u, 0u);
    complete(1u, E_OK);
    check_value(5u, 0xD5u);
    check_value(7u, 0xDBu);
    TEST_ASSERT_EQUAL_UINT(1u, prefailed);

    receive(1u, 0x35u, 64u);
    Com_DisableReceptionDM(2u);
    Com_EnableReceptionDM(2u);
    rx_ticks(6u);
    check_value(7u, 0xDBu);
    complete(1u, E_OK);
    check_value(5u, 0xD5u);
    check_value(6u, 0x35u);
    check_value(7u, 0xB5u);
    TEST_ASSERT_EQUAL_UINT(3u, prefailed);
    TEST_ASSERT_EQUAL_UINT(0u, zero_prefailed);

    /* Both fields expire on tick four, before the next restart. */
    receive(1u, 0x47u, 64u);
    rx_ticks(4u);
    TEST_ASSERT_EQUAL_UINT(1u, zero_prefailed);
    Com_DisableReceptionDM(2u);
    Com_EnableReceptionDM(2u);
    rx_ticks(2u);
    complete(1u, E_OK);
    check_value(1u, 0x47u);
    check_value(5u, 0xD5u);
    check_value(7u, 0xA8u);
    TEST_ASSERT_EQUAL_UINT(5u, prefailed);
    TEST_ASSERT_EQUAL_UINT(1u, zero_prefailed);
    TEST_ASSERT_EQUAL_UINT(0u, prepassed);
    TEST_ASSERT_EQUAL_UINT(0u, zero_prepassed);
    TEST_ASSERT_EQUAL_UINT(3u, copies[1].Releases);

    receive(1u, 0x24u, 64u);
    complete(1u, E_OK);
    check_value(5u, 0x24u);
    check_value(7u, 0xA4u);
    TEST_ASSERT_EQUAL_UINT(1u, prepassed);
    TEST_ASSERT_EQUAL_UINT(1u, zero_prepassed);
    TEST_ASSERT_EQUAL_UINT(4u, copies[1].Releases);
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

int main(int argc, char **argv)
{
    if ((argc == 2) && (strcmp(argv[1], "com") == 0)) {
        static const Det_HookType hooks[] = { &host_det_print };
        static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        Det_Init(&config);
        Det_Start();
        Com_Init(NULL_PTR);
        return (Com_GetStatus() == COM_UNINIT) ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if ((argc != 1) && ((argc != 2) || (strcmp(argv[1], "mixed") != 0))) {
        return EXIT_FAILURE;
    }
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    /* These three cases exercise the retained route shared by both ECUs. */
    RUN_TEST(test_rx_copy_deadline);
    RUN_TEST(test_rx_monitor_switch);
    RUN_TEST(test_rx_zero_first);
    if (argc == 2) {
        return UNITY_END();
    }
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
