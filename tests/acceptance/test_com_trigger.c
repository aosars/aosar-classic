/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_trigger.c
 * @brief Check explicit I-PDU sends through the serial CAN mailbox.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "PduR_Cfg.h"
#include "PduR_Com.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_schm.h"
#include "tx_ack.h"
#include "unity.h"

#ifdef TEST_DEV_ERROR_DETECT
#include "Det.h"
#include "com_fixture.h"
#endif /* defined(TEST_DEV_ERROR_DETECT) */

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#if (COM_RX_CALLOUT_COUNT) > 0
/* CAL-03. The rx-missing stop test requires empty stderr. Flush before
 * Det terminates the process so a premature hook cannot pass unnoticed. */
static boolean unexpected_rx(PduIdType id, const PduInfoType *pdu)
{
    (void)id;
    (void)pdu;
    (void)fputs("Unexpected Rx callout", stderr);
    (void)fflush(stderr);
    return FALSE;
}

const Com_RxIpduCalloutType Com_RxIpduCallouts[] = { &unexpected_rx };
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */

static const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
static const PduIdType command = ComConf_ComIPdu_Command;
static const PduIdType data = ComConf_ComIPdu_FdData;
static const PduIdType stream = ComConf_ComIPdu_FdStreamTx;
static const PduIdType page = ComConf_ComIPdu_FdPageTx;

/* The serial fixture borrows the device until teardown. Each setup resets
 * the counters. Inspect the frame only after a successful completion. */
static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static Aosar_HostCanFrameType frame;
static unsigned successes;
static unsigned failures;
static unsigned timeouts;

/* Each tick allows one attempt. Save its logical bytes before routing,
 * including rejected images. Only the first length bytes are valid. */
static boolean attempted;
static PduIdType route;
static PduLengthType length;
static uint8 submitted[64];
#if (COM_META_DATA_SUPPORT) == STD_ON
/* Each setup clears the callback actions. One queues a new trigger, the
 * other commits a shorter payload and ID while a batch is being dispatched. */
static boolean replace_stream;
static boolean update_stream;
/* Four platform-order bytes, valid only on Command and FdStream attempts. */
static uint8 submitted_id[4];
/* The timeout replaces the stream data after selection but before dispatch. */
static const uint8 timeout_payload[4] = { 0xA7u, 0x6Cu, 0x43u, 0x51u };
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
static Std_ReturnType result;

/* The serial fixture resets the hook before each case. Record only
 * values copied during the call, never the descriptor or its pointers. */
static struct
{
    unsigned calls;      /**< Service entries and dispatches since setup. */
    PduIdType id;        /**< Last local Com handle. */
    PduLengthType bytes; /**< Last logical payload length in bytes. */
    uint8 first;         /**< Original byte zero, before any edit. */
    uint8 second;        /**< Original byte one when present. */
    boolean veto;        /**< Reject until cleared. */
    boolean edit;    /**< Toggle the first packed byte for this call only. */
    boolean replace; /**< Start a new FdData sequence on the next dispatch. */
    boolean event;   /**< Trigger CommandByte once from a MIXED dispatch. */
    boolean unexpected; /**< Fail the DET stop check if a hook runs. */
    boolean resume;     /**< Return to MIXED after switching to NONE. */
    boolean silence;    /**< Switch Command to NONE during this dispatch. */
    boolean queuePair;  /**< Queue Command and FdPage once at dispatch. */
    boolean writePage;  /**< Update the later page, then veto Command. */
#if (COM_META_DATA_SUPPORT) == STD_ON
    uint8 streamId[4]; /**< Last FdStream CAN_ID_32 before CanIf masking. */
#endif                 /* (COM_META_DATA_SUPPORT) == STD_ON */
} hook;

/* Both hooks borrow a private, nonempty image on these test routes. */
static boolean expected_tx_image(const PduInfoType *pdu)
{
    if (hook.unexpected) {
        /* CAL-03. The stop harness checks stderr even if DET terminates. */
        (void)fputs("Unexpected Tx callout", stderr);
        (void)fflush(stderr);
        return FALSE;
    }
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_TRUE((pdu->SduLength > 0u) && (pdu->SduLength <= 64u));
    return TRUE;
}

static boolean tx_callout(PduIdType id, PduInfoType *pdu)
{
    if (!expected_tx_image(pdu)) {
        return FALSE;
    }
    ++hook.calls;
    hook.id = id;
    hook.bytes = pdu->SduLength;
#if (COM_META_DATA_SUPPORT) == STD_ON
    if (id == stream) {
        TEST_ASSERT_NOT_NULL(pdu->MetaDataPtr);
        (void)memcpy(hook.streamId, pdu->MetaDataPtr, sizeof(hook.streamId));
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    hook.first = pdu->SduDataPtr[0];
    if (hook.bytes > 1u) {
        hook.second = pdu->SduDataPtr[1];
    }
    if (hook.edit) {
        pdu->SduDataPtr[0] ^= 0x80u;
    }
    if (hook.replace && (id == data)) {
        const uint8 value = 0x33u;
        hook.replace = FALSE;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_FdByte, &value));
    }
    if (hook.silence && (id == command)) {
        const uint8 state = 1u;
        hook.silence = FALSE;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_CommandState, &state));
    }
    if (hook.resume && (id == command)) {
        const uint8 mixed = 2u;
        hook.resume = FALSE;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_CommandState, &mixed));
    }
    if (hook.event && (id == command)) {
        const uint8 value = 0x66u;
        hook.event = FALSE;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &value));
    }
    if (hook.queuePair && (id == command)) {
        /* CAL-23 deliberately nests this test hook to exercise same-PDU
         * scheduling. Clear the flag first to limit depth to two. Exclude
         * this test-only path from ECU bindings (MISRA C:2025 R17.2). */
        hook.queuePair = FALSE;
#if (COM_META_DATA_SUPPORT) == STD_ON
        const uint8 temporary[] = { 0x56u, 3u, 0u, 0u };
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_TriggerIPDUSendWithMetaData(command, temporary));
#else
        TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(command));
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
        TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(page));
        return FALSE;
    }
    if (hook.writePage && (id == command)) {
        const uint8 value = 0x83u;
        hook.writePage = FALSE;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_FdPageSeqTx, &value));
        return FALSE;
    }
    return !hook.veto;
}

/* Reset before each case. Keep observations only, never borrowed pointers. */
static struct
{
    unsigned calls;      /**< Pull invocations since setup. */
    PduIdType id;        /**< Last local Com handle. */
    PduLengthType bytes; /**< Logical length before any FD padding. */
    boolean edit;        /**< Toggle the last byte of the private image. */
    boolean commit;      /**< Commit the staged record on the next pull. */
#if (COM_META_DATA_SUPPORT) == STD_ON
    uint8 address[4]; /**< Committed CAN_ID_32 on metadata routes. */
#endif                /* (COM_META_DATA_SUPPORT) == STD_ON */
} pull;

static boolean pull_callout(PduIdType id, PduInfoType *pdu)
{
    if (!expected_tx_image(pdu)) {
        return FALSE;
    }
    ++pull.calls;
    pull.id = id;
    pull.bytes = pdu->SduLength;
#if (COM_META_DATA_SUPPORT) == STD_ON
    if ((id == command) || (id == stream)) {
        TEST_ASSERT_NOT_NULL(pdu->MetaDataPtr);
        (void)memcpy(pull.address, pdu->MetaDataPtr, sizeof(pull.address));
    } else {
        TEST_ASSERT_NULL(pdu->MetaDataPtr);
    }
#else
    TEST_ASSERT_NULL(pdu->MetaDataPtr);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    if (pull.edit) {
        pdu->SduDataPtr[pull.bytes - 1u] ^= 0x80u;
    }
    if (pull.commit) {
        pull.commit = FALSE;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    }
    return FALSE;
}

const Com_TxIpduCalloutType Com_TxIpduCallouts[] = { &tx_callout,
                                                     &pull_callout };

/**
 * @brief Observe one submission and forward it to the real route.
 * @param[in] id PduR source handle.
 * @param[in] pdu Non-null Com snapshot borrowed for this synchronous call.
 *                SduLength counts readable payload bytes.
 * @retval E_OK The route accepted the request.
 * @retval E_NOT_OK The route rejected the request.
 */
Std_ReturnType trace_trigger_transmit(PduIdType id, const PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_FALSE(attempted);
    attempted = TRUE;
    route = id;
    length = pdu->SduLength;
    TEST_ASSERT_TRUE(length <= sizeof(submitted));
    for (PduLengthType i = 0u; i < length; ++i) {
        submitted[i] = pdu->SduDataPtr[i];
    }
#if (COM_META_DATA_SUPPORT) == STD_ON
    if ((id == PduRConf_PduRSrcPdu_Command) ||
        (id == PduRConf_PduRSrcPdu_FdStream)) {
        TEST_ASSERT_NOT_NULL(pdu->MetaDataPtr);
        for (unsigned i = 0u; i < sizeof(submitted_id); ++i) {
            submitted_id[i] = pdu->MetaDataPtr[i];
        }
    } else {
        TEST_ASSERT_NULL(pdu->MetaDataPtr);
    }
#else
    TEST_ASSERT_NULL(pdu->MetaDataPtr);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    result = PduR_ComTransmit(id, pdu);
    return result;
}

/**
 * @brief Deliver the counted confirmation to the renamed Com implementation.
 * @param[in] id Com transmit handle forwarded by PduR.
 * @param[in] status Completion result for an inline or hardware frame.
 */
void confirm_trigger_transmit(PduIdType id, Std_ReturnType status);

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType status)
{
    if (status == E_OK) {
        ++successes;
    } else {
        ++failures;
    }
    confirm_trigger_transmit(TxPduId, status);
}

static void trigger(PduIdType id)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
}

static void timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_HEX16(0x412u, handle);
    ++timeouts;
    if (hook.veto) {
        /* CAL-18 observes expiry without requesting another transmission. */
        return;
    }
#if (COM_META_DATA_SUPPORT) == STD_ON
    if (update_stream) {
        const uint8 next[4] = { 0x73u, 0u, 0u, 0u };
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx,
                                                timeout_payload,
                                                sizeof(timeout_payload), next));
        return;
    }
    if (replace_stream) {
        const uint8 next[4] = { 0x75u, 0u, 0u, 0u };
        TEST_ASSERT_EQUAL_UINT8(E_OK,
                                Com_TriggerIPDUSendWithMetaData(stream, next));
        return;
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    trigger(data);
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { timeout, timeout };

static void set_mode(CanIf_PduModeType mode)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, mode));
}

void setUp(void)
{
    tx_ack_reset();
    memset(&hook, 0, sizeof(hook));
    memset(&pull, 0, sizeof(pull));
    successes = 0u;
    failures = 0u;
    timeouts = 0u;
#if (COM_META_DATA_SUPPORT) == STD_ON
    replace_stream = FALSE;
    update_stream = FALSE;
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    TEST_ASSERT_TRUE(host_comm_start());
    Com_IpduGroupStart(vehicle, TRUE);
    set_mode(CANIF_ONLINE);
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

static void tick(void)
{
    attempted = FALSE;
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
}

static void idle(unsigned ticks)
{
    for (unsigned i = 0u; i < ticks; ++i) {
        tick();
        TEST_ASSERT_FALSE(attempted);
    }
}

static void attempt(PduIdType id, PduLengthType bytes, Std_ReturnType expected)
{
    tick();
    TEST_ASSERT_TRUE(attempted);
    TEST_ASSERT_EQUAL_UINT16(id, route);
    TEST_ASSERT_EQUAL_UINT32(bytes, length);
    TEST_ASSERT_EQUAL_UINT8(expected, result);
}

static void complete(Can_IdType id, uint8 bytes)
{
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(id, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(bytes, frame.Length);
}

static void expect_data(void)
{
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
}

static void expect_page(void)
{
    attempt(PduRConf_PduRSrcPdu_FdPage, 64u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
}

static void write_byte(Com_SignalIdType id, uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(id, &value));
}

static void write_stream(uint8 bytes, uint8 value)
{
    uint8 payload[63] = { 0u };
    payload[0] = value;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, payload, bytes));
}

/* A failed validation invalidates the scratch flags. Start each check
 * with a fresh set so a previous assignment cannot mask the result. */
static boolean valid_tx_binding(const Com_TxIPduConfigType *ipdu)
{
    uint32 timeoutTicks = 0u;
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };
    return Com_ValidateTxIPdu(ipdu, assigned, &timeoutTicks);
}

/* CAL-02. Bind either hook, both or neither. Check each index separately. */
static void test_callout_slot(void)
{
    Com_TxIPduConfigType ipdu = Com_TxIPdus[page];
    TEST_ASSERT_TRUE(valid_tx_binding(&ipdu));
    ipdu.CalloutSlot = 0u;
    TEST_ASSERT_TRUE(valid_tx_binding(&ipdu));
    ipdu.TriggerTransmitCalloutSlot = 0u;
    TEST_ASSERT_TRUE(valid_tx_binding(&ipdu));
    ipdu.CalloutSlot = (COM_TX_CALLOUT_COUNT) + 1u;
    TEST_ASSERT_FALSE(valid_tx_binding(&ipdu));
    ipdu.CalloutSlot = 1u;
    TEST_ASSERT_TRUE(valid_tx_binding(&ipdu));
    ipdu.TriggerTransmitCalloutSlot = (COM_TX_CALLOUT_COUNT) + 1u;
    TEST_ASSERT_FALSE(valid_tx_binding(&ipdu));
}

/* CAL-20/21. Page owns a three-tick MDT and clears its group bit on
 * a successful pull only. The Tx hook must never see the pull copy. */
static void test_pull_during_mdt(void)
{
    uint8 input[COM_FD_PAGE_LENGTH] = { 0u };
    uint8 out[66];
    uint8 callerId[4] = { 0xAAu, 0xBBu, 0xCCu, 0xDDu };
    PduInfoType pdu = { &out[1], callerId, 63u };
    memset(out, 0x5A, sizeof(out));
    input[COM_FD_PAGE_LENGTH - 1u] = 0x23u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx, input));
    trigger(page);
    expect_page();
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[1]);
    trigger(page);
    idle(1u);
    pull.edit = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(page, &pdu));
    TEST_ASSERT_EQUAL_UINT(1u, pull.calls);
    TEST_ASSERT_EQUAL_UINT16(page, pull.id);
    TEST_ASSERT_EQUAL_UINT32(64u, pull.bytes);
    TEST_ASSERT_EQUAL_PTR(&out[1], pdu.SduDataPtr);
    TEST_ASSERT_EQUAL_PTR(callerId, pdu.MetaDataPtr);
    TEST_ASSERT_EQUAL_UINT32(63u, pdu.SduLength);
    TEST_ASSERT_EACH_EQUAL_HEX8(0x5Au, out, sizeof(out));

    pdu.SduLength = 64u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(page, &pdu));
    TEST_ASSERT_EQUAL_UINT(2u, pull.calls);
    TEST_ASSERT_EQUAL_UINT32(64u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0x80u, out[2]);
    TEST_ASSERT_EQUAL_HEX8(0xA3u, out[64]);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, out[65]);
    TEST_ASSERT_EQUAL_UINT(3u, hook.calls);
    idle(1u);
    expect_page();
    TEST_ASSERT_EQUAL_UINT(4u, hook.calls);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x23u, frame.Data[63]);
}

/* CAL-03/22. Stopped and invalid requests skip both hooks. Committing
 * a different group's shadow from the pull produces an independent event. */
static void test_pull_group_commit(void)
{
    uint8 out[64] = { 0u };
    PduInfoType pdu = { out, NULL_PTR, sizeof(out) };
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(command, &pdu));
    Com_IpduGroupStart(vehicle, FALSE);
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(command, NULL_PTR));
    PduInfoType missing = { NULL_PTR, NULL_PTR, 0u };
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(command, &missing));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Com_TriggerTransmit(COM_TX_IPDU_COUNT, &pdu));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT(0u, pull.calls);
    TEST_ASSERT_EQUAL_UINT(0u, hook.calls);
    write_byte(ComConf_ComSignal_FdModeTx, 3u);
    pull.commit = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(command, &pdu));
    TEST_ASSERT_EQUAL_UINT32(3u, pdu.SduLength);
    TEST_ASSERT_EQUAL_UINT16(command, pull.id);
    TEST_ASSERT_EQUAL_UINT(1u, pull.calls);
    TEST_ASSERT_EQUAL_UINT(0u, hook.calls);
    /* FdData has a Tx hook but no pull binding. */
    pdu.SduLength = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(data, &pdu));
    TEST_ASSERT_EQUAL_UINT(1u, pull.calls);
    TEST_ASSERT_EQUAL_UINT(0u, hook.calls);
    expect_data();
    TEST_ASSERT_EQUAL_HEX8(3u, frame.Data[49] & 0x0Fu);
}

#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
/* CAL-22/23. Veto Command after queuing both services at T1. The
 * already selected page retry cannot consume the new page request.
 * Command is due at T2 and the page again after its MDT at T4. */
static void test_dispatch_triggers(void)
{
    set_mode(CANIF_TX_OFFLINE);
    trigger(page);
    attempt(PduRConf_PduRSrcPdu_FdPage, 64u, E_NOT_OK);
    set_mode(CANIF_ONLINE);
    trigger(command);
    hook.queuePair = TRUE;
    expect_page();
    TEST_ASSERT_EQUAL_UINT(7u, hook.calls);
    attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
#if (COM_META_DATA_SUPPORT) == STD_ON
    complete(0x356u, 3u);
#else
    complete(0x421u, 3u);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    idle(1u);
    expect_page();
    TEST_ASSERT_EQUAL_UINT(9u, hook.calls);
    TEST_ASSERT_EQUAL_UINT(0u, pull.calls);
    idle(3u);
}
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */

/* CAL-11/13. Entry edits never reach storage or dispatch. The pending
 * sequence byte lives outside the page group and is already packed. */
static void test_callout_image(void)
{
    write_byte(ComConf_ComSignal_FdPageSeqTx, 0x11u);
    hook.edit = TRUE;
    trigger(page);
    TEST_ASSERT_EQUAL_UINT(1u, hook.calls);
    expect_page();
    TEST_ASSERT_EQUAL_UINT16(page, hook.id);
    TEST_ASSERT_EQUAL_HEX8(0x11u, hook.first);
    TEST_ASSERT_EQUAL_HEX8(0x91u, frame.Data[0]);
    hook.edit = FALSE;
    trigger(page);
    idle(2u);
    TEST_ASSERT_EQUAL_UINT(3u, hook.calls);
    hook.veto = TRUE;
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(4u, hook.calls);
    TEST_ASSERT_EQUAL_UINT(1u, successes);
    hook.veto = FALSE;
    trigger(page);
    expect_page();
    TEST_ASSERT_EQUAL_UINT(6u, hook.calls);
    TEST_ASSERT_EQUAL_HEX8(0x11u, frame.Data[0]);
}

/* CAL-12. A veto leaves the update bit set and the mailbox empty.
 * Only a successful submission clears the bit. Padding belongs to CanIf. */
static void test_callout_update_bit(void)
{
    const PduIdType routeId = PduRConf_PduRSrcPdu_FdStream;
    write_stream(8u, 0xA5u);
    trigger(stream);
    hook.veto = TRUE;
    idle(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(0u, successes);
    TEST_ASSERT_EQUAL_UINT32(9u, hook.bytes);
    TEST_ASSERT_EQUAL_HEX8(0x80u, hook.first);
    hook.veto = FALSE;
    trigger(stream);
    attempt(routeId, 9u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x423u, 12u);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &frame.Data[9], 3u);
    trigger(stream);
    attempt(routeId, 9u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x423u, 12u);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[0]);
}

/* CAL-14. A hook may invalidate the last mode source. A coalesced
 * explicit request survives with the original packed image. */
static void test_callout_mode(void)
{
    write_byte(ComConf_ComSignal_CommandState, 2u);
    hook.silence = TRUE;
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, hook.calls);
    write_byte(ComConf_ComSignal_CommandState, 2u);
    trigger(command);
    hook.silence = TRUE;
    attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
    complete(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[0] & 0x0Fu);
    idle(8u);
}

/* The new Command event repeats every two ticks. Check the next
 * opportunity too, before the next independent cycle becomes due. */
static void expect_command_frames(unsigned remaining)
{
    for (unsigned i = 0u; i < remaining; ++i) {
        attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
        complete(0x421u, 3u);
        TEST_ASSERT_EQUAL_HEX8(0x66u, frame.Data[2]);
        idle(1u);
    }
    idle(1u);
}

/* CAL-14/19. A pure T0 cycle counts toward the event raised by its
 * hook. A cycle merged with an old event belongs to that old event.
 * The first frame with the new value always goes out at T1. */
static void expect_mixed_event(unsigned remaining, boolean inlineResult,
                               unsigned explicitAck)
{
    hook.event = TRUE;
    attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
    TEST_ASSERT_NOT_EQUAL(0x66u, submitted[2]);
    if (inlineResult) {
        TEST_ASSERT_EQUAL_UINT(1u, successes);
        set_mode(CANIF_ONLINE);
    } else {
        TEST_ASSERT_EQUAL_UINT(0u, successes);
        complete(0x421u, 3u);
    }
    tx_ack_check(explicitAck, 0u, 0u);
    expect_command_frames(remaining);
    tx_ack_check(explicitAck + 1u, 0u, 0u);
}

static void test_callout_cycle_credit(void)
{
    write_byte(ComConf_ComSignal_CommandState, 2u);
    expect_mixed_event(2u, FALSE, 0u);
}

/* NONE revokes the frozen cycle. Returning to MIXED in the same hook
 * cannot make the surviving explicit request count as a cycle again. */
static void test_callout_revoked_cycle(void)
{
    write_byte(ComConf_ComSignal_CommandState, 2u);
    trigger(command);
    hook.silence = TRUE;
    hook.resume = TRUE;
    expect_mixed_event(3u, FALSE, 1u);
}

static void test_callout_merged_credit(void)
{
    write_byte(ComConf_ComSignal_CommandState, 2u);
    write_byte(ComConf_ComSignal_CommandByte, 0x11u);
    expect_mixed_event(3u, FALSE, 0u);
}

/* CAL-15/19. Keep the T0 hardware write pending through the T5 veto.
 * The late success and the T10/T15 opportunities supply exactly N+1. */
static void test_callout_sequence(void)
{
    write_byte(ComConf_ComSignal_FdByte, 1u);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    idle(4u);
    hook.veto = TRUE;
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(2u, hook.calls);
    complete(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    hook.veto = FALSE;
    idle(4u);
    expect_data();
    idle(4u);
    expect_data();
    idle(6u);
    TEST_ASSERT_EQUAL_UINT(4u, hook.calls);
    TEST_ASSERT_EQUAL_UINT(3u, successes);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

/* CAL-19. Bus-off fails the first frame. No immediate retry is due,
 * and the three remaining slots must all succeed before expiry at T17. */
static void test_callout_bus_off(void)
{
    write_byte(ComConf_ComSignal_FdByte, 1u);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT(1u, failures);
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    set_mode(CANIF_ONLINE);
    for (unsigned i = 0u; i < 3u; ++i) {
        idle(4u);
        expect_data();
    }
    idle(2u);
    TEST_ASSERT_EQUAL_UINT(4u, hook.calls);
    TEST_ASSERT_EQUAL_UINT(3u, successes);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

/* CAL-18. Veto alone starts no ordinary deadline. A DIRECT sequence
 * already armed by the write expires once after 17 ticks. */
static void test_callout_deadline(void)
{
    trigger(data);
    hook.veto = TRUE;
    idle(18u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    TEST_ASSERT_EQUAL_UINT(2u, hook.calls);
    write_byte(ComConf_ComSignal_FdByte, 1u);
    idle(16u);
    TEST_ASSERT_EQUAL_UINT(6u, hook.calls);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    idle(17u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    TEST_ASSERT_EQUAL_UINT(6u, hook.calls);
}

/* The old image may still go out, but all three confirmations for
 * the new value must follow on the five-tick repetition grid. */
static void expect_replacement(void)
{
    hook.replace = TRUE;
    expect_data();
    TEST_ASSERT_EQUAL_HEX8(0x11u, frame.Data[63]);
    for (unsigned i = 0u; i < 3u; ++i) {
        expect_data();
        TEST_ASSERT_EQUAL_HEX8(0x33u, frame.Data[63]);
        idle(4u);
    }
}

/* Replacing a frozen N-Times event leaves only the independent trigger.
 * Its confirmation must not reduce the replacement's three credits. */
static void test_callout_replacement(void)
{
    write_byte(ComConf_ComSignal_FdByte, 0x11u);
    trigger(data);
    expect_replacement();
    idle(2u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
/* CAL-14/19. A T1 retry survives NONE and re-entry to MIXED. Its
 * confirmation must not count toward a new event, regardless of order. */
static void retry_after_mode_change(boolean confirmFirst)
{
    write_byte(ComConf_ComSignal_CommandState, 2u);
    write_byte(ComConf_ComSignal_CommandByte, 0x11u);
    set_mode(CANIF_TX_OFFLINE);
    attempt(PduRConf_PduRSrcPdu_Command, 3u, E_NOT_OK);
    set_mode(CANIF_ONLINE);
    hook.silence = TRUE;
    hook.resume = TRUE;
    attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
    TEST_ASSERT_EQUAL_HEX8(0x11u, submitted[2]);
    if (confirmFirst) {
        complete(0x421u, 3u);
    }
    write_byte(ComConf_ComSignal_CommandByte, 0x66u);
    if (!confirmFirst) {
        complete(0x421u, 3u);
    }
    /* T2 merges a cycle. T4 and T6 must both carry the new byte. */
    expect_command_frames(3u);
}

static void test_retry_before_event(void)
{
    retry_after_mode_change(TRUE);
}

static void test_retry_after_event(void)
{
    retry_after_mode_change(FALSE);
}

/* CAL-16. The rejected payload is replaced before retry. A veto ends
 * that retry and leaves the current update bit for the next trigger. */
static void test_callout_retry(void)
{
    write_stream(63u, 0x53u);
    trigger(stream);
    set_mode(CANIF_TX_OFFLINE);
    attempt(PduRConf_PduRSrcPdu_FdStream, 64u, E_NOT_OK);
    write_stream(4u, 0x75u);
    set_mode(CANIF_ONLINE);
    hook.veto = TRUE;
    idle(3u);
    TEST_ASSERT_EQUAL_UINT(3u, hook.calls);
    TEST_ASSERT_EQUAL_UINT32(5u, hook.bytes);
    TEST_ASSERT_EQUAL_HEX8(0x75u, hook.second);
    hook.veto = FALSE;
    trigger(stream);
    attempt(PduRConf_PduRSrcPdu_FdStream, 5u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x423u, 5u);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[0]);
}

/* A rejected event still owns a retry after replacement. Its success
 * cannot serve the new event queued by the hook for the following tick. */
static void test_callout_retry_credit(void)
{
    write_byte(ComConf_ComSignal_FdByte, 0x11u);
    set_mode(CANIF_TX_OFFLINE);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
    set_mode(CANIF_ONLINE);
    expect_replacement();
    TEST_ASSERT_EQUAL_UINT(4u, successes);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */

/* Command vetoes its own dispatch after writing the already selected page.
 * Both a first attempt and a retry must see that write in this tick. */
static void test_callout_later_dispatch(void)
{
    write_byte(ComConf_ComSignal_FdPageSeqTx, 0x11u);
    trigger(page);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    set_mode(CANIF_TX_OFFLINE);
    attempt(PduRConf_PduRSrcPdu_FdPage, 64u, E_NOT_OK);
    set_mode(CANIF_ONLINE);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    trigger(command);
    hook.writePage = TRUE;
    expect_page();
    TEST_ASSERT_EQUAL_HEX8(0x83u, frame.Data[0]);
}

/* TRG-02, TRG-03. A stopped request cannot survive restart. DIRECT N=2
 * sends the committed value once and leaves the new group shadow private. */
static void test_committed_image(void)
{
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerIPDUSend(data));
    TEST_ASSERT_EQUAL_UINT(0u, hook.calls);
    Com_IpduGroupStart(vehicle, FALSE);
    /* The second reference is pending. Commit its value without triggering.
     * The selected last member then sends both values in one snapshot. */
    write_byte(ComConf_ComSignal_FdTagTx, 0x4Au);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    idle(3u);
    uint8 image[64] = { 0u };
    PduInfoType pdu = { image, NULL_PTR, sizeof(image) };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(data, &pdu));
    TEST_ASSERT_EQUAL_UINT32(sizeof(image), pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0x4Au, image[2]);
    TEST_ASSERT_EQUAL_HEX8(0u, image[49]);
    write_byte(ComConf_ComSignal_FdModeTx, 3u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    expect_data();
    TEST_ASSERT_EQUAL_HEX8(0x4Au, frame.Data[2]);
    TEST_ASSERT_EQUAL_HEX8(3u, frame.Data[49]);
    idle(4u);
    expect_data();
    idle(4u);
    expect_data();
    write_byte(ComConf_ComSignal_FdModeTx, 4u);
    trigger(data);
    expect_data();
    TEST_ASSERT_EQUAL_HEX8(3u, frame.Data[49] & 0x0Fu);
    idle(11u);
}

/* TRG-04. The explicit send at T4 leaves the T10 slot unchanged. */
static void test_periodic_phase(void)
{
    Com_SwitchIpduTxMode(page, FALSE);
    expect_page();
    idle(3u);
    trigger(page);
    expect_page();
    idle(5u);
    expect_page();
}

/* TRG-08. Only cyclic MDT determines whether T0 blocks T1. The first
 * explicit send always delays the next one by three ticks. */
static void test_periodic_delay(void)
{
    Com_SwitchIpduTxMode(page, FALSE);
    expect_page();
    trigger(page);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(2u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_page();
    trigger(page);
    idle(2u);
    expect_page();
}

/* TRG-05. The T0 cycle, event and trigger earn one credit. With the next
 * cycle at T8, only repeats can produce T2 and T4. T6 must stay idle. */
static void test_mixed_credit(void)
{
    write_byte(ComConf_ComSignal_CommandState, 2u);
    write_byte(ComConf_ComSignal_CommandByte, 0x5Au);
    trigger(command);
    TEST_ASSERT_EQUAL_UINT(1u, hook.calls);
    for (unsigned i = 0u; i < 3u; ++i) {
        attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
        /* CAL-14. T0 merges the event, cycle and explicit request. */
        TEST_ASSERT_EQUAL_UINT(i + 2u, hook.calls);
        TEST_ASSERT_EQUAL_UINT16(command, hook.id);
        complete(0x421u, 3u);
        TEST_ASSERT_EQUAL_HEX8(0x5Au, frame.Data[2]);
        idle(1u);
    }
    TEST_ASSERT_EQUAL_UINT(3u, successes);
    idle(1u);
}

/* TRG-06. NONE with an alternative accepts explicit work but cannot
 * start monitoring, even when confirmation arrives after the deadline. */
static void test_silent_alternative(void)
{
    Com_SwitchIpduTxMode(data, FALSE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    idle(18u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    complete(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
}

/* TRG-07. Requests at T1 and T2 merge. Sample bytes only at T3. */
static void test_delayed_image(void)
{
    trigger(page);
    expect_page();
    trigger(page);
    idle(1u);
    trigger(page);
    idle(1u);
    write_byte(ComConf_ComSignal_FdPageSeqTx, 0x83u);
    expect_page();
    TEST_ASSERT_EQUAL_HEX8(0x83u, frame.Data[0]);
    idle(3u);
}

/* TRG-09. A separate success at T2 neither spends repetition credit
 * nor shifts the T5 and T10 deadlines. */
static void test_direct_credit(void)
{
    write_byte(ComConf_ComSignal_FdByte, 1u);
    expect_data();
    idle(1u);
    trigger(data);
    expect_data();
    idle(2u);
    expect_data();
    idle(4u);
    expect_data();
    idle(17u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

/* TRG-09, TRG-13. The event arms monitoring before T0, so the 17th tick
 * is T16. A separate success at T2 must not move that deadline. */
static void test_direct_deadline(void)
{
    write_byte(ComConf_ComSignal_FdByte, 1u);
    expect_data();
    idle(1u);
    trigger(data);
    expect_data();
    set_mode(CANIF_TX_OFFLINE);
    for (unsigned i = 3u; i < 16u; ++i) {
        tick();
    }
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    set_mode(CANIF_ONLINE);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    expect_data();
}

/**
 * @brief TRG-09, TRG-13. A rejected trigger at T0 would expire at T17.
 * The first DIRECT event resets the timer before T10, moving expiry to T26.
 * @see SWS_Com_00739
 */
static void test_event_after_trigger(void)
{
    set_mode(CANIF_TX_OFFLINE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
    for (unsigned i = 1u; i < 10u; ++i) {
        tick();
    }
    write_byte(ComConf_ComSignal_FdByte, 1u);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
    for (unsigned i = 11u; i < 26u; ++i) {
        tick();
    }
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    set_mode(CANIF_ONLINE);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    expect_data();
}

/* TRG-08, TRG-10. With cyclic MDT off a retry still owns explicit MDT.
 * With Retry off even rejection starts MDT. */
static void test_rejected_delay(void)
{
    set_mode(CANIF_TX_OFFLINE);
    trigger(page);
    attempt(PduRConf_PduRSrcPdu_FdPage, 64u, E_NOT_OK);
    set_mode(CANIF_ONLINE);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    expect_page();
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    trigger(page);
    idle(2u);
    expect_page();
}

/* TRG-10. Hold the lower gate closed for two ticks. */
static void test_rejection(void)
{
    set_mode(CANIF_TX_OFFLINE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
    set_mode(CANIF_ONLINE);
    expect_data();
#else
    idle(1u);
    set_mode(CANIF_ONLINE);
    idle(1u);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    idle(5u);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
static void test_inline_cycle_credit(void)
{
    write_byte(ComConf_ComSignal_CommandState, 2u);
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    expect_mixed_event(2u, TRUE, 0u);
}

/* TRG-09, CAL-19. The inline explicit result cannot spend the hardware event's
 * credit. Complete that event separately and still require both repeats. */
static void test_inline_credit(void)
{
    write_byte(ComConf_ComSignal_FdByte, 1u);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, successes);
    tx_ack_check(0u, 1u, 0u);
    complete(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    set_mode(CANIF_ONLINE);
    idle(3u);
    expect_data();
    tx_ack_check(0u, 1u, 0u);
    idle(4u);
    expect_data();
    tx_ack_check(0u, 2u, 0u);
    idle(5u);
}

/* TRG-12. An inline success cannot consume the pending hardware frame. */
static void test_inline_then_bus_off(void)
{
    write_stream(4u, 0x66u);
    trigger(stream);
    attempt(PduRConf_PduRSrcPdu_FdStream, 5u, E_OK);
    TEST_ASSERT_EQUAL_UINT(0u, successes);
    /* CAL-19. A veto cannot replace the older hardware confirmation. */
    trigger(stream);
    hook.veto = TRUE;
    idle(1u);
    hook.veto = FALSE;
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    trigger(stream);
    attempt(PduRConf_PduRSrcPdu_FdStream, 5u, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, successes);
    TEST_ASSERT_EQUAL_UINT(0u, failures);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT(1u, failures);
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    set_mode(CANIF_ONLINE);
    idle(2u);
    TEST_ASSERT_EQUAL_UINT(1u, successes);
    TEST_ASSERT_EQUAL_UINT(1u, failures);
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

/* TRG-13. Rejection at T0 starts a 17-tick deadline. Expiry revokes the
 * old request before the timeout callback queues new work for T18. */
static void test_expiry(void)
{
    set_mode(CANIF_TX_OFFLINE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    for (unsigned i = 1u; i < 17u; ++i) {
        attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
    }
#else
    idle(16u);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    set_mode(CANIF_ONLINE);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    expect_data();
    idle(17u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
}

/* TRG-14, TRG-15. PENDING writes cannot schedule this DIRECT route.
 * A rejected 64-byte image retains its bit until the five-byte retry. */
static void test_dynamic_length(void)
{
    const PduIdType id = PduRConf_PduRSrcPdu_FdStream;
    const Can_IdType canId = AOSAR_CAN_FD_FLAG | 0x423u;
    uint8 bytes[64];
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
    write_stream(8u, 0x45u);
    /* CAL-24. The hook sees the logical bytes before CanIf padding. */
    pull.edit = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(stream, &pdu));
    TEST_ASSERT_EQUAL_UINT32(9u, pdu.SduLength);
    TEST_ASSERT_EQUAL_UINT32(9u, pull.bytes);
    TEST_ASSERT_EQUAL_HEX8(0x80u, bytes[8]);
    pull.edit = FALSE;
    pdu.SduLength = sizeof(bytes);
    trigger(stream);
    attempt(id, 9u, E_OK);
    complete(canId, 12u);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &frame.Data[9], 3u);
    trigger(stream);
    attempt(id, 9u, E_OK);
    complete(canId, 12u);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[0]);

    set_mode(CANIF_TX_OFFLINE);
    write_stream(63u, 0x67u);
    trigger(stream);
    attempt(id, 64u, E_NOT_OK);
    TEST_ASSERT_EQUAL_HEX8(0x80u, submitted[0]);
    TEST_ASSERT_EQUAL_HEX8(0x67u, submitted[1]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &submitted[2], 62u);
    const unsigned before = hook.calls;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(stream, &pdu));
    TEST_ASSERT_EQUAL_UINT(before, hook.calls);
    TEST_ASSERT_EQUAL_UINT32(64u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(submitted, bytes, sizeof(bytes));
    TEST_ASSERT_EQUAL_UINT32(64u, pull.bytes);
    write_stream(4u, 0x89u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(stream, &pdu));
    TEST_ASSERT_EQUAL_UINT32(5u, pdu.SduLength);
    TEST_ASSERT_EQUAL_UINT32(5u, pull.bytes);
    TEST_ASSERT_EQUAL_HEX8(0x89u, bytes[1]);
    set_mode(CANIF_ONLINE);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
    idle(1u);
    trigger(stream);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF */
    attempt(id, 5u, E_OK);
    complete(canId, 5u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(submitted, frame.Data, 5u);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x89u, frame.Data[1]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &frame.Data[2], 3u);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
/* TRG-16. The caller can reuse unaligned storage before the first tick.
 * Even invalid high bits are ignored by the FdStream ID mask. Rejection
 * retains the temporary selection while the payload shrinks on retry. */
static void test_metadata_retry(void)
{
    const PduIdType id = PduRConf_PduRSrcPdu_FdStream;
    const uint8 expected[4] = { 0xA5u, 0xFFu, 0xFFu, 0xFFu };
    _Alignas(uint32) uint8 storage[5] = { 0u, 0xA5u, 0xFFu, 0xFFu, 0xFFu };
    write_stream(63u, 0x51u);
    set_mode(CANIF_TX_OFFLINE);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_TriggerIPDUSendWithMetaData(stream, &storage[1]));
    storage[1] = 0x34u;
    attempt(id, 64u, E_NOT_OK);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, submitted_id, sizeof(expected));
    TEST_ASSERT_EQUAL_HEX8(0x51u, submitted[1]);
    write_stream(4u, 0x52u);
    set_mode(CANIF_ONLINE);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    attempt(id, 5u, E_OK);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, submitted_id, sizeof(expected));
    complete(AOSAR_CAN_FD_FLAG | 0x4A5u, 5u);
    TEST_ASSERT_EQUAL_HEX8(0x52u, frame.Data[1]);
#else
    idle(1u);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    trigger(stream);
    attempt(id, 5u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x423u, 5u);
}

/* CAL-20/24. A queued temporary ID affects only its own submission.
 * The pull sees the committed ID and leaves caller metadata untouched. */
static void test_pull_metadata(void)
{
    const uint8 permanent[4] = { 0x54u, 4u, 0u, 0x40u };
    const uint8 temporary[4] = { 0x77u, 4u, 0u, 0x40u };
    const uint8 payload[4] = { 1u, 2u, 3u, 4u };
    uint8 callerId[4] = { 0u };
    uint8 out[8] = { 0u };
    PduInfoType pdu = { out, callerId, sizeof(out) };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignalWithMetaData(
                                      ComConf_ComSignal_FdStreamTx, payload,
                                      sizeof(payload), permanent));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(stream, temporary));
    pull.edit = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(stream, &pdu));
    TEST_ASSERT_EQUAL_UINT32(5u, pdu.SduLength);
    TEST_ASSERT_EQUAL_UINT16(stream, pull.id);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(permanent, pull.address, sizeof(permanent));
    TEST_ASSERT_EQUAL_PTR(callerId, pdu.MetaDataPtr);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, callerId, sizeof(callerId));
    TEST_ASSERT_EQUAL_HEX8(0x84u, out[4]);
    TEST_ASSERT_EQUAL_UINT(1u, hook.calls);
    attempt(PduRConf_PduRSrcPdu_FdStream, 5u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x477u, 5u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(payload, &frame.Data[1], sizeof(payload));
    trigger(stream);
    attempt(PduRConf_PduRSrcPdu_FdStream, 5u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x454u, 5u);
    TEST_ASSERT_EQUAL_UINT(1u, pull.calls);
}

/* TRG-16. An invalid request leaves the last accepted selection intact.
 * Command takes all 32 bits, including FD. An ordinary MIXED event
 * must return to its configured Classical CAN default. */
static void test_metadata_selection(void)
{
    const PduIdType id = PduRConf_PduRSrcPdu_Command;
    const uint8 classic[4] = { 0x56u, 0x03u, 0u, 0u };
    const uint8 fd[4] = { 0x23u, 0x01u, 0u, 0x40u };
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Com_TriggerIPDUSendWithMetaData(command, classic));
    TEST_ASSERT_EQUAL_UINT(0u, hook.calls);
    Com_IpduGroupStart(vehicle, FALSE);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(command, classic));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSendWithMetaData(command, fd));
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Com_TriggerIPDUSendWithMetaData(command, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Com_TriggerIPDUSendWithMetaData(COM_TX_IPDU_COUNT, classic));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT(2u, hook.calls);
    attempt(id, 3u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x123u, 3u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(command, classic));
    trigger(command);
    attempt(id, 3u, E_OK);
    complete(0x421u, 3u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(command, classic));
    attempt(id, 3u, E_OK);
    complete(0x356u, 3u);
    write_byte(ComConf_ComSignal_CommandState, 2u);
    attempt(id, 3u, E_OK);
    complete(0x421u, 3u);
}

/* TRG-16. The T17 timeout queues another trigger after the temporary
 * ID is selected. The new ID belongs to T18 even if T17 is a retry. */
static void test_metadata_snapshot(void)
{
    const uint8 first[4] = { 0x64u, 0u, 0u, 0u };
    const PduIdType id = PduRConf_PduRSrcPdu_FdStream;
    replace_stream = TRUE;
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    idle(15u);
    write_stream(8u, 0x24u);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
    idle(1u);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(stream, first));
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    attempt(id, 9u, E_NOT_OK);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    /* Free the shared mailbox without confirming the monitored I-PDU. */
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    set_mode(CANIF_ONLINE);
    attempt(id, 9u, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    complete(AOSAR_CAN_FD_FLAG | 0x464u, 12u);
    attempt(id, 9u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x475u, 12u);
}

/* TRG-16. A fixed route consumes no metadata. An out-of-range standard
 * identifier on a full-ID route cannot be accepted or confirmed inline. */
static void test_metadata_format(void)
{
    const uint8 invalid[4] = { 0u, 0x08u, 0u, 0u };
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(data, invalid));
    expect_data();
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(command, invalid));
    attempt(PduRConf_PduRSrcPdu_Command, 3u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(1u, successes);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    set_mode(CANIF_ONLINE);
    trigger(command);
    attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
    complete(0x421u, 3u);
}

/* TRG-16. A temporary extended Classical CAN address overrides the
 * committed extended FD address for exactly one Command transmission. */
static void test_extended_metadata(void)
{
    const PduIdType routeId = PduRConf_PduRSrcPdu_Command;
    const uint8 persistent[] = { 0x34u, 0x12u, 0xDAu, 0xD8u };
    uint8 temporary[] = { 0x12u, 0x34u, 0xDAu, 0x98u };
    const uint16 value = 0xABCu;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalWithMetaData(ComConf_ComSignal_CommandValue, &value,
                                         persistent));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_TriggerIPDUSendWithMetaData(command, temporary));
    temporary[3] = 0u;
    attempt(routeId, 3u, E_OK);
    complete(0x98DA3412u, 3u);
    trigger(command);
    attempt(routeId, 3u, E_OK);
    complete(0xD8DA1234u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0xABu, frame.Data[1]);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    /* Simulated success still requires a legal ID. Bit 29 is reserved. */
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    trigger(command);
    attempt(routeId, 3u, E_OK);
    TEST_ASSERT_EQUAL_UINT(3u, successes);
    temporary[3] = 0xF8u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_TriggerIPDUSendWithMetaData(command, temporary));
    attempt(routeId, 3u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(3u, successes);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
}

/* META-05 through META-08. In NONE neither an ID change nor a PENDING
 * write queues a frame. All three signals share the committed selection. */
static void test_persistent_command(void)
{
    const PduIdType routeId = PduRConf_PduRSrcPdu_Command;
    const uint8 temporary[4] = { 0x31u, 0x03u, 0u, 0u };
    _Alignas(uint32) uint8 storage[5] = { 0u, 0x51u, 0x02u, 0u, 0x40u };
    uint16 value = 0xABCu;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalWithMetaData(ComConf_ComSignal_CommandValue, &value,
                                         &storage[1]));
    storage[1] = 0x52u;
    value = 0u;
    idle(1u);
    trigger(command);
    attempt(routeId, 3u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x251u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0xABu, frame.Data[1]);

    const uint8 state = 1u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalWithMetaData(ComConf_ComSignal_CommandState, &state,
                                         &storage[1]));
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    /* A rejected four-bit value cannot publish its accompanying ID. */
    const uint8 invalid = 0x10u;
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignalWithMetaData(ComConf_ComSignal_CommandState, &invalid,
                                   temporary));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    write_byte(ComConf_ComSignal_CommandByte, 0xA3u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_InvalidateSignal(ComConf_ComSignal_CommandValue));
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_TriggerIPDUSendWithMetaData(command, temporary));
    attempt(routeId, 3u, E_OK);
    complete(0x331u, 3u);
    trigger(command);
    attempt(routeId, 3u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x252u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0xFFu, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0xA3u, frame.Data[2]);

    /* META-25. Drop a queued override at the last stop. A preserving
     * restart retains the FD ID and byte. Initialization restores both
     * the Classical CAN default and the initial signal image. */
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_TriggerIPDUSendWithMetaData(command, temporary));
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    idle(1u);
    trigger(command);
    attempt(routeId, 3u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x252u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0xA3u, frame.Data[2]);

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_TriggerIPDUSendWithMetaData(command, temporary));
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Com_TriggerIPDUSendWithMetaData(command, temporary));
    Com_IpduGroupStart(vehicle, TRUE);
    idle(1u);
    trigger(command);
    attempt(routeId, 3u, E_OK);
    complete(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, frame.Data[2]);
}

/* META-10. Merge cycle, event and override at T0. Only the two independent
 * N-Times repetitions may send before T8, both with the persistent ID. */
static void test_persistent_repetitions(void)
{
    const uint8 item[4] = { 0x32u, 0x03u, 0u, 0u };
    const uint8 once[4] = { 0x33u, 0x03u, 0u, 0u };
    const uint8 byte = 0x57u;
    write_byte(ComConf_ComSignal_CommandState, 2u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK,
        Com_SendSignalWithMetaData(ComConf_ComSignal_CommandByte, &byte, item));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(command, once));
    for (unsigned i = 0u; i < 3u; ++i) {
        attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
        complete((i == 0u) ? 0x333u : 0x332u, 3u);
        TEST_ASSERT_EQUAL_HEX8(byte, frame.Data[2]);
        idle(1u);
    }
    idle(2u);
}

/* META-11. The entry hook sees the original selection before the timeout
 * notification. Only the temporary ID stays fixed through dispatch. */
static void trigger_stream(boolean temporary, uint8 persistent_id)
{
    const uint8 once[4] = { 0x72u, 0u, 0u, 0u };
    const uint8 expected[4] = { persistent_id, 0u, 0u, 0u };
    const unsigned before = hook.calls;
    if (temporary) {
        TEST_ASSERT_EQUAL_UINT8(E_OK,
                                Com_TriggerIPDUSendWithMetaData(stream, once));
    } else {
        trigger(stream);
    }
    TEST_ASSERT_EQUAL_UINT(before + 1u, hook.calls);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(temporary ? once : expected, hook.streamId,
                                 sizeof(expected));
}

/* Count dispatch separately from entry so a stale hook record cannot
 * pass. CanIf masks the ID and keeps the FD flag even at five bytes. */
static void expect_updated_stream(uint8 low_id)
{
    const uint8 expected[4] = { low_id, 0u, 0u, 0u };
    const unsigned before = hook.calls;
    attempt(PduRConf_PduRSrcPdu_FdStream, 5u, E_OK);
    TEST_ASSERT_EQUAL_UINT(before + 1u, hook.calls);
    TEST_ASSERT_EQUAL_UINT16(stream, hook.id);
    TEST_ASSERT_EQUAL_UINT32(5u, hook.bytes);
    TEST_ASSERT_EQUAL_HEX8(timeout_payload[0], hook.second);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, hook.streamId, sizeof(expected));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, submitted_id, sizeof(expected));
    complete(AOSAR_CAN_FD_FLAG | 0x400u | low_id, 5u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(timeout_payload, &frame.Data[1],
                                 sizeof(timeout_payload));
}

/* META-11. A second I-PDU expires at T17. Rejected work must sample
 * the callback's new data and length, keeping only an explicit override.
 * With Retry off the rejection is final and T17 stays idle. */
static void check_callback_retry(boolean temporary)
{
    const uint8 item[4] = { 0x71u, 0u, 0u, 0u };
    const uint8 payload[63] = { 0x85u };
    const PduIdType id = PduRConf_PduRSrcPdu_FdStream;
    update_stream = TRUE;
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    idle(15u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx,
                                            payload, sizeof(payload), item));
    trigger_stream(temporary, item[0]);
    attempt(id, 64u, E_NOT_OK);
    TEST_ASSERT_EQUAL_HEX8(temporary ? 0x72u : 0x71u, submitted_id[0]);
    TEST_ASSERT_EQUAL_HEX8(0x85u, submitted[1]);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    set_mode(CANIF_ONLINE);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    expect_updated_stream(temporary ? 0x72u : 0x73u);
#else
    idle(1u);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    trigger(stream);
    expect_updated_stream(0x73u);
}

static void test_persistent_retry(void)
{
    check_callback_retry(FALSE);
}

static void test_temporary_retry(void)
{
    check_callback_retry(TRUE);
}

/* META-11. The entry hook sees the original nine bytes. The T17 timeout
 * commits a shorter stream before its first dispatch. Only an explicit
 * override survives for that attempt, never for the next plain trigger. */
static void check_first_attempt(boolean temporary)
{
    const uint8 item[4] = { 0x61u, 0u, 0u, 0u };
    const uint8 payload[8] = { 0xA1u };
    const uint8 rejected[4] = { 0x62u, 0u, 0u, 0u };
    update_stream = TRUE;
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    idle(16u);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    set_mode(CANIF_ONLINE);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx,
                                            payload, sizeof(payload), item));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx,
                                                payload, 64u, rejected));
    trigger_stream(temporary, item[0]);
    TEST_ASSERT_EQUAL_UINT32(9u, hook.bytes);
    TEST_ASSERT_EQUAL_HEX8(0xA1u, hook.second);
    expect_updated_stream(temporary ? 0x72u : 0x73u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    trigger(stream);
    expect_updated_stream(0x73u);
}

static void test_persistent_snapshot(void)
{
    check_first_attempt(FALSE);
}

static void test_temporary_snapshot(void)
{
    check_first_attempt(TRUE);
}

/* META-04. Check public Rx and Tx rejections. Neither may
 * read caller bytes, take SchM, change a length or queue a transmission. */
static void test_metadata_access(void)
{
    uint8 bytes[64] = { 0xA5u };
    uint8 item[4] = { 0x5Au };
    uint32 capacity = sizeof(bytes);
    const size_t before = host_schm_entry_count();
    /* One prefix byte leaves 63 dynamic bytes in a full FD frame. */
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx,
                                                bytes, 64u, item));
#ifndef TEST_DEV_ERROR_DETECT
    const uint8 rejected = COM_SERVICE_NOT_AVAILABLE;
    TEST_ASSERT_EQUAL_UINT8(rejected, Com_ReceiveSignalWithMetaData(
                                          COM_RX_SIGNAL_COUNT, bytes, item));
    TEST_ASSERT_EQUAL_UINT8(
        rejected, Com_ReceiveSignalWithMetaData(ComConf_ComSignal_ExtGroupByte,
                                                bytes, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(
        rejected, Com_ReceiveDynSignalWithMetaData(ComConf_ComSignal_FdStream,
                                                   bytes, NULL_PTR, item));
    /* Fixed routes have no metadata output, even with a valid buffer. */
    TEST_ASSERT_EQUAL_UINT8(
        rejected, Com_ReceiveSignalWithMetaData(ComConf_ComSignal_WheelByte,
                                                bytes, item));
    TEST_ASSERT_EQUAL_UINT8(
        rejected, Com_ReceiveDynSignalWithMetaData(ComConf_ComSignal_FdStream,
                                                   bytes, &capacity, item));
    TEST_ASSERT_EQUAL_UINT8(rejected,
                            Com_ReceiveSignalGroupWithMetaData(
                                ComConf_ComSignalGroup_FdRecord, item));
    TEST_ASSERT_EQUAL_UINT8(rejected,
                            Com_ReceiveSignalGroupArrayWithMetaData(
                                ComConf_ComSignalGroup_FdPage, bytes, item));
    TEST_ASSERT_EQUAL_UINT8(
        rejected,
        Com_SendSignalWithMetaData(ComConf_ComSignal_FdByte, bytes, item));
    TEST_ASSERT_EQUAL_UINT8(
        rejected, Com_SendDynSignalWithMetaData(ComConf_ComSignal_CommandByte,
                                                bytes, 1u, item));
    TEST_ASSERT_EQUAL_UINT8(rejected,
                            Com_SendSignalGroupWithMetaData(
                                ComConf_ComSignalGroup_FdRecordTx, item));
    TEST_ASSERT_EQUAL_UINT8(rejected,
                            Com_SendSignalGroupArrayWithMetaData(
                                ComConf_ComSignalGroup_FdPageTx, bytes, item));
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    TEST_ASSERT_EQUAL_UINT32(sizeof(bytes), capacity);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, bytes[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &bytes[1], sizeof(bytes) - 1u);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, item[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &item[1], sizeof(item) - 1u);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    idle(1u);
}

#ifdef TEST_DEV_ERROR_DETECT
/* TRG-16 and META-04. The caller starts Det before testing Com. */
static int metadata_stop(const char *mode)
{
    uint8 value[4] = { 0u };
    uint8 output[4] = { 0u };
    if (strcmp(mode, "metadata-uninit") == 0) {
        (void)Com_TriggerIPDUSendWithMetaData(command, value);
        return 1;
    }
    if (strcmp(mode, "rx-uninit") == 0) {
        (void)Com_ReceiveSignalWithMetaData(0u, NULL_PTR, NULL_PTR);
        return 1;
    }
    if (strcmp(mode, "tx-uninit") == 0) {
        (void)Com_SendSignalWithMetaData(0u, NULL_PTR, NULL_PTR);
        return 1;
    }
    Com_Init(NULL_PTR);
    if (strcmp(mode, "metadata-id") == 0) {
        (void)Com_TriggerIPDUSendWithMetaData(COM_TX_IPDU_COUNT, value);
    } else if (strcmp(mode, "metadata-null") == 0) {
        (void)Com_TriggerIPDUSendWithMetaData(command, NULL_PTR);
    } else if (strcmp(mode, "rx-id") == 0) {
        (void)Com_ReceiveSignalWithMetaData(COM_RX_SIGNAL_COUNT, output, value);
    } else if (strcmp(mode, "rx-fixed") == 0) {
        (void)Com_ReceiveSignalWithMetaData(ComConf_ComSignal_WheelByte, output,
                                            value);
    } else if (strcmp(mode, "rx-null") == 0) {
        (void)Com_ReceiveSignalWithMetaData(ComConf_ComSignal_ExtGroupByte,
                                            output, NULL_PTR);
    } else if (strcmp(mode, "rx-missing") == 0) {
        const PduInfoType missing = { value, NULL_PTR, 1u };
        Com_RxIndication(ComConf_ComIPdu_ExtGroupIPdu, &missing);
    } else if (strcmp(mode, "rx-length") == 0) {
        (void)Com_ReceiveDynSignalWithMetaData(ComConf_ComSignal_FdStream,
                                               output, NULL_PTR, value);
    } else if (strcmp(mode, "rx-group") == 0) {
        (void)Com_ReceiveSignalGroupWithMetaData(ComConf_ComSignalGroup_FdPage,
                                                 value);
    } else if (strcmp(mode, "rx-array") == 0) {
        (void)Com_ReceiveSignalGroupArrayWithMetaData(
            ComConf_ComSignalGroup_FdPage, NULL_PTR, value);
    } else if (strcmp(mode, "tx-fixed") == 0) {
        (void)Com_SendSignalWithMetaData(ComConf_ComSignal_FdByte, value,
                                         value);
    } else if (strcmp(mode, "tx-null") == 0) {
        (void)Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx, value,
                                            1u, NULL_PTR);
    } else if (strcmp(mode, "tx-group") == 0) {
        (void)Com_SendSignalGroupWithMetaData(ComConf_ComSignalGroup_FdRecordTx,
                                              value);
    } else if (strcmp(mode, "tx-array") == 0) {
        (void)Com_SendSignalGroupArrayWithMetaData(
            ComConf_ComSignalGroup_FdRecordTx, value, value);
    } else {
        return 2;
    }
    return 1;
}
#endif /* defined(TEST_DEV_ERROR_DETECT) */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/* DIAG-02. Run identical invalid calls with and without development
 * detection. A return must leave caller storage and SchM untouched. */
static int service_case(const char *mode)
{
    static const uint8 expected[64] = { 0x5Au };
    uint8 output[sizeof(expected)];
    uint32 size = sizeof(output);
    (void)memcpy(output, expected, sizeof(output));
    Com_Init(NULL_PTR);
    if (Com_GetStatus() != COM_INIT) {
        return 1;
    }
    uint8 response = COM_SERVICE_NOT_AVAILABLE;
    if (strcmp(mode, "api-tx-dynamic") == 0) {
        response = Com_SendSignal(ComConf_ComSignal_FdStreamTx, output);
    } else if (strcmp(mode, "api-tx-fixed") == 0) {
        response = Com_SendDynSignal(ComConf_ComSignal_FdByte, output, 1u);
    } else if (strcmp(mode, "api-tx-null") == 0) {
        response =
            Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, NULL_PTR, 0u);
    } else if (strcmp(mode, "api-rx-dynamic") == 0) {
        response = Com_ReceiveSignal(ComConf_ComSignal_FdStream, output);
    } else if (strcmp(mode, "api-rx-fixed") == 0) {
        response =
            Com_ReceiveDynSignal(ComConf_ComSignal_WheelByte, output, &size);
    } else if (strcmp(mode, "api-rx-length") == 0) {
        response =
            Com_ReceiveDynSignal(ComConf_ComSignal_FdStream, output, NULL_PTR);
    } else if (strcmp(mode, "api-tx-array") == 0) {
        response =
            Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx, NULL_PTR);
    } else if (strcmp(mode, "api-rx-array") == 0) {
        response = Com_ReceiveSignalGroupArray(ComConf_ComSignalGroup_FdPage,
                                               NULL_PTR);
    } else if (strcmp(mode, "api-mode") == 0) {
        Com_SwitchIpduTxMode(COM_TX_IPDU_COUNT, FALSE);
    } else {
        return 2;
    }
    if ((response != COM_SERVICE_NOT_AVAILABLE) ||
        (memcmp(output, expected, sizeof(output)) != 0) ||
        (size != sizeof(output)) || (host_schm_entry_count() != 0u) ||
        (Com_GetStatus() != COM_INIT)) {
        return 1;
    }
    return (puts("rejected") < 0) ? 1 : 0;
}

#ifdef TEST_DEV_ERROR_DETECT
/* CAL-03. Pull diagnostics run with or without metadata. The stop hook
 * reports only outside SchM. Any return from an invalid call fails. */
static int trigger_stop(const char *mode)
{
    static const Det_HookType hooks[] = { &observe_stop };
    const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    uint8 output[3] = { 0u };
    PduInfoType pdu = { output, NULL_PTR, sizeof(output) };
    hook.unexpected = TRUE;
    Det_Init(&config);
    Det_Start();
    if (strncmp(mode, "api-", 4u) == 0) {
        return service_case(mode);
    }
    if (strncmp(mode, "pull-", 5u) != 0) {
#if (COM_META_DATA_SUPPORT) == STD_ON
        return metadata_stop(mode);
#else
        return 77; /* Only the metadata suite accepts this skip code. */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    }
    if (strcmp(mode, "pull-uninit") == 0) {
        (void)Com_TriggerTransmit(command, &pdu);
        return 1;
    }
    Com_Init(NULL_PTR);
    if (strcmp(mode, "pull-id") == 0) {
        (void)Com_TriggerTransmit(COM_TX_IPDU_COUNT, &pdu);
    } else if (strcmp(mode, "pull-data") == 0) {
        pdu.SduDataPtr = NULL_PTR;
        (void)Com_TriggerTransmit(command, &pdu);
    } else if (strcmp(mode, "pull-null") == 0) {
        (void)Com_TriggerTransmit(command, NULL_PTR);
    } else {
        return 2;
    }
    return 1;
}
#endif /* defined(TEST_DEV_ERROR_DETECT) */

/* DIAG-03. The mailbox owns a real frame. DET stops before entering
 * SchM. With DET off every malformed result leaves the frame pending. */
static void reject_confirmations(PduIdType id)
{
#ifdef TEST_DEV_ERROR_DETECT
    static const Det_HookType hooks[] = { &observe_stop };
    const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
    Det_Init(&config);
    Det_Start();
    confirm_trigger_transmit(id, (id == command) ? 2u : 0xFFu);
    TEST_FAIL_MESSAGE("Invalid confirmation returned with DET on");
#else
    const size_t before = host_schm_entry_count();
    for (unsigned value = 2u; value <= 255u; ++value) {
        confirm_trigger_transmit(id, (Std_ReturnType)value);
    }
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    tx_ack_check(0u, 0u, 0u);
#endif /* defined(TEST_DEV_ERROR_DETECT) */
}

static void test_pending_can(void)
{
    trigger(command);
    attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
    reject_confirmations(command);
    complete(0x421u, 3u);
    tx_ack_check(1u, 0u, 0u);
}

static void test_pending_fd(void)
{
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    reject_confirmations(data);
    complete(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    tx_ack_check(0u, 1u, 0u);
}

int main(int argc, char **argv)
{
#ifdef TEST_DEV_ERROR_DETECT
    if (argc == 2) {
        if (strcmp(argv[1], "pending-can") == 0) {
            UNITY_BEGIN();
            RUN_TEST(test_pending_can);
            return UNITY_END();
        }
        if (strcmp(argv[1], "pending-fd") == 0) {
            UNITY_BEGIN();
            RUN_TEST(test_pending_fd);
            return UNITY_END();
        }
        return trigger_stop(argv[1]);
    }
#else
    if (argc == 2) {
        return service_case(argv[1]);
    }
    /* Reject before reading caller storage or entering the Tx area. */
    uint8 output[3] = { 0u };
    PduInfoType pdu = { output, NULL_PTR, sizeof(output) };
    if ((Com_TriggerTransmit(command, &pdu) != E_NOT_OK) ||
        (pull.calls != 0u) || (hook.calls != 0u) ||
        (host_schm_entry_count() != 0u)) {
        return 1;
    }
#if (COM_META_DATA_SUPPORT) == STD_ON
    const uint8 value[4] = { 0u };
    if ((Com_TriggerIPDUSendWithMetaData(command, value) != E_NOT_OK) ||
        (Com_ReceiveSignalWithMetaData(0u, NULL_PTR, NULL_PTR) !=
         COM_SERVICE_NOT_AVAILABLE) ||
        (Com_SendSignalWithMetaData(0u, NULL_PTR, NULL_PTR) !=
         COM_SERVICE_NOT_AVAILABLE) ||
        (host_schm_entry_count() != 0u)) {
        return 1;
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#endif /* defined(TEST_DEV_ERROR_DETECT) */
    UNITY_BEGIN();
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_pending_can);
    RUN_TEST(test_pending_fd);
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    RUN_TEST(test_callout_slot);
    RUN_TEST(test_pull_during_mdt);
    RUN_TEST(test_pull_group_commit);
    RUN_TEST(test_callout_image);
    RUN_TEST(test_callout_update_bit);
    RUN_TEST(test_callout_mode);
    RUN_TEST(test_callout_cycle_credit);
    RUN_TEST(test_callout_revoked_cycle);
    RUN_TEST(test_callout_merged_credit);
    RUN_TEST(test_callout_sequence);
    RUN_TEST(test_callout_bus_off);
    RUN_TEST(test_callout_deadline);
    RUN_TEST(test_callout_replacement);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    RUN_TEST(test_retry_before_event);
    RUN_TEST(test_retry_after_event);
    RUN_TEST(test_callout_retry);
    RUN_TEST(test_callout_retry_credit);
    RUN_TEST(test_dispatch_triggers);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    RUN_TEST(test_callout_later_dispatch);
    RUN_TEST(test_committed_image);
    RUN_TEST(test_periodic_phase);
    RUN_TEST(test_periodic_delay);
    RUN_TEST(test_mixed_credit);
    RUN_TEST(test_silent_alternative);
    RUN_TEST(test_delayed_image);
    RUN_TEST(test_direct_credit);
    RUN_TEST(test_direct_deadline);
    RUN_TEST(test_event_after_trigger);
    RUN_TEST(test_rejected_delay);
    RUN_TEST(test_rejection);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_inline_cycle_credit);
    RUN_TEST(test_inline_credit);
    RUN_TEST(test_inline_then_bus_off);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    RUN_TEST(test_expiry);
    RUN_TEST(test_dynamic_length);
#if (COM_META_DATA_SUPPORT) == STD_ON
    RUN_TEST(test_metadata_access);
    RUN_TEST(test_extended_metadata);
    RUN_TEST(test_persistent_command);
    RUN_TEST(test_persistent_repetitions);
    RUN_TEST(test_persistent_retry);
    RUN_TEST(test_temporary_retry);
    RUN_TEST(test_persistent_snapshot);
    RUN_TEST(test_temporary_snapshot);
    RUN_TEST(test_metadata_retry);
    RUN_TEST(test_pull_metadata);
    RUN_TEST(test_metadata_selection);
    RUN_TEST(test_metadata_snapshot);
    RUN_TEST(test_metadata_format);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    return UNITY_END();
}
