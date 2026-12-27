/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_retry.c
 * @brief Observe synchronous rejections and confirmations on one CAN mailbox.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "Dem.h"
#include "PduR_Cfg.h"
#include "PduR_Com.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_schm.h"
#include "tx_ack.h"
#include "unity.h"

/* Each serial test attaches the same device and resets the timeout count.
 * Read frame only after a successful mailbox completion. */
static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
static const Can_IdType data_id = AOSAR_CAN_FD_FLAG | 0x422u;
static const Can_IdType stream_id = AOSAR_CAN_FD_FLAG | 0x423u;
static Aosar_HostCanFrameType frame;
static unsigned timeouts;
static unsigned reports;
static Dem_EventIdType last_event;
static Dem_EventStatusType last_status;
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
/* Set for one inline FD report, consumed before restarting the group. */
static boolean restart_on_pass;
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

/* Fail the first Command event. Both users must already have run, and
 * the second binding must still be visited in signal reference order. */
Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_TRUE((EventStatus == DEM_EVENT_STATUS_PREPASSED) ||
                     (EventStatus == DEM_EVENT_STATUS_PREFAILED));
    if (EventId == 50u) {
        if (EventStatus == DEM_EVENT_STATUS_PREFAILED) {
            TEST_ASSERT_TRUE(timeouts >= 2u);
        }
    } else if (EventId == 49u) {
        TEST_ASSERT_EQUAL_UINT16(50u, last_event);
        TEST_ASSERT_EQUAL_UINT8(EventStatus, last_status);
    } else {
        TEST_ASSERT_TRUE((EventId == 47u) || (EventId == 48u));
    }
    last_event = EventId;
    last_status = EventStatus;
    ++reports;
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    if (restart_on_pass && (EventId == 48u) &&
        (EventStatus == DEM_EVENT_STATUS_PREPASSED)) {
        restart_on_pass = FALSE;
        Com_IpduGroupStop(vehicle);
        Com_IpduGroupStart(vehicle, TRUE);
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    }
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    return (EventId == 50u) ? E_NOT_OK : E_OK;
}

static void check_report(unsigned count, Dem_EventIdType event,
                         Dem_EventStatusType status)
{
    TEST_ASSERT_EQUAL_UINT(count, reports);
    TEST_ASSERT_EQUAL_UINT16(event, last_event);
    TEST_ASSERT_EQUAL_UINT8(status, last_status);
}

/* One observation per local PduR handle, cleared before each Tx tick. */
static boolean attempted[PDUR_TX_ROUTE_COUNT];
static Std_ReturnType result[PDUR_TX_ROUTE_COUNT];

/* Serial probe for Command. Each setup restores pass-through and
 * resets the counter. Never retain borrowed payload storage. */
static unsigned command_calls;
static boolean veto_command;
static boolean edit_command;
static boolean replace_command;
#if (COM_META_DATA_SUPPORT) == STD_ON
static uint8 command_id[4];
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

static boolean retry_callout(PduIdType id, PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    if (id != ComConf_ComIPdu_Command) {
        return TRUE;
    }
    ++command_calls;
    TEST_ASSERT_EQUAL_UINT32(3u, pdu->SduLength);
#if (COM_META_DATA_SUPPORT) == STD_ON
    TEST_ASSERT_NOT_NULL(pdu->MetaDataPtr);
    for (unsigned i = 0u; i < sizeof(command_id); ++i) {
        command_id[i] = pdu->MetaDataPtr[i];
    }
#else
    TEST_ASSERT_NULL(pdu->MetaDataPtr);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    if (edit_command) {
        pdu->SduDataPtr[2] ^= 0x80u;
    }
    if (replace_command) {
        const uint16 value = 0xABCu;
        replace_command = FALSE;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    }
    return !veto_command;
}

const Com_TxIpduCalloutType Com_TxIpduCallouts[] = { &retry_callout };

/** @brief Observe the Retry target's calls while using the real route. */
Std_ReturnType trace_retry_transmit(PduIdType id, const PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_TRUE(id < (PDUR_TX_ROUTE_COUNT));
    TEST_ASSERT_FALSE(attempted[id]);
    attempted[id] = TRUE;
    result[id] = PduR_ComTransmit(id, pdu);
    return result[id];
}

static void expect_attempt(PduIdType id, Std_ReturnType expected)
{
    TEST_ASSERT_TRUE(attempted[id]);
    TEST_ASSERT_EQUAL_UINT8(expected, result[id]);
}

static void command_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    ++timeouts;
    if (handle == 0u) {
        const uint8 value = 0x55u;
        Com_SwitchIpduTxMode(ComConf_ComIPdu_Command, FALSE);
        Com_SwitchIpduTxMode(ComConf_ComIPdu_FdData, FALSE);
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_FdByte, &value));
    }
}

static void fd_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_HEX16(0x412u, handle);
    ++timeouts;
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { command_timeout,
                                                             fd_timeout };

static void set_mode(CanIf_PduModeType mode)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, mode));
}

void setUp(void)
{
    tx_ack_reset();
    command_calls = 0u;
    veto_command = FALSE;
    edit_command = FALSE;
    replace_command = FALSE;
    timeouts = 0u;
    reports = 0u;
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    restart_on_pass = FALSE;
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    last_event = 0u;
    last_status = 0u;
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
    for (unsigned i = 0u; i < (PDUR_TX_ROUTE_COUNT); ++i) {
        attempted[i] = FALSE;
    }
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
}

static void idle(unsigned count)
{
    for (unsigned i = 0u; i < count; ++i) {
        tick();
        TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    }
}

static void expect_frame(Can_IdType id, uint8 length)
{
    tick();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(id, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(length, frame.Length);
}

static void send_byte(Com_SignalIdType id, uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(id, &value));
}

static void stream(uint8 length, uint8 value)
{
    uint8 bytes[63] = { value };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, bytes, length));
}

#if (COM_META_DATA_SUPPORT) == STD_ON
/* CAL-17. Command starts in NONE with a three-tick MDT. The default
 * persistent ID is A. B belongs only to the accepted explicit request. */
static const uint8 temporary_id[4] = { 0x31u, 0x03u, 0u, 0u };

static void queue_command_pair(boolean veto_second)
{
    const PduIdType id = ComConf_ComIPdu_Command;
    const uint8 persistent[4] = { 0x21u, 0x04u, 0u, 0u };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    expect_frame(0x421u, 3u);
    command_calls = 0u;
    edit_command = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(persistent, command_id, 4u);
    veto_command = veto_second;
    TEST_ASSERT_EQUAL_UINT8(veto_second ? E_NOT_OK : E_OK,
                            Com_TriggerIPDUSendWithMetaData(id, temporary_id));
    veto_command = FALSE;
    TEST_ASSERT_EQUAL_HEX8_ARRAY(temporary_id, command_id, 4u);
    idle(2u);
    TEST_ASSERT_EQUAL_UINT(2u, command_calls);
}

static void test_callout_selection(void)
{
    queue_command_pair(FALSE);
    expect_frame(0x331u, 3u);
    TEST_ASSERT_EQUAL_UINT(3u, command_calls);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(temporary_id, command_id, 4u);
    TEST_ASSERT_EQUAL_HEX8(0xFEu, frame.Data[2]);
}

static void test_callout_entry_veto(void)
{
    queue_command_pair(TRUE);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_UINT(3u, command_calls);
    TEST_ASSERT_EQUAL_HEX8(0xFEu, frame.Data[2]);
}

static void test_callout_stop(void)
{
    queue_command_pair(FALSE);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    idle(4u);
    TEST_ASSERT_EQUAL_UINT(2u, command_calls);
}

static void test_callout_dispatch_veto(void)
{
    queue_command_pair(FALSE);
    veto_command = TRUE;
    idle(1u);
    TEST_ASSERT_FALSE(attempted[PduRConf_PduRSrcPdu_Command]);
    TEST_ASSERT_EQUAL_UINT(3u, command_calls);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(temporary_id, command_id, 4u);
    veto_command = FALSE;
    edit_command = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(ComConf_ComIPdu_Command));
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, frame.Data[2]);
}

static void test_callout_rejection(void)
{
    queue_command_pair(FALSE);
    set_mode(CANIF_TX_OFFLINE);
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_Command, E_NOT_OK);
    set_mode(CANIF_ONLINE);
    expect_frame(0x331u, 3u);
    TEST_ASSERT_EQUAL_UINT(4u, command_calls);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(temporary_id, command_id, 4u);
    TEST_ASSERT_EQUAL_HEX8(0xFEu, frame.Data[2]);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/* RET-02, RET-03, INT-05. Reject three images, then accept the latest
 * without a new write. Only acceptance starts the three-tick event MDT. */
static void test_latest_image(void)
{
    set_mode(CANIF_TX_OFFLINE);
    stream(63u, 1u);
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_FdStream, E_NOT_OK);
    stream(8u, 2u);
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_FdStream, E_NOT_OK);
    stream(4u, 3u);
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_FdStream, E_NOT_OK);
    set_mode(CANIF_ONLINE);
    expect_frame(stream_id, 5u);
    expect_attempt(PduRConf_PduRSrcPdu_FdStream, E_OK);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(3u, frame.Data[1]);
    uint8 data[64];
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_TriggerTransmit(ComConf_ComIPdu_FdStreamTx, &pdu));
    TEST_ASSERT_EQUAL_UINT32(5u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0u, data[0]);
    stream(8u, 4u);
    idle(2u);
    expect_frame(stream_id, 12u);
    TEST_ASSERT_EQUAL_HEX8(4u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[9]);
    idle(3u);
}

/* RET-04. Reject T0 and T1. The T2 retry must not shift T5 or T10. */
static void test_repetition_grid(void)
{
    set_mode(CANIF_TX_OFFLINE);
    send_byte(ComConf_ComSignal_FdByte, 1u);
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_FdData, E_NOT_OK);
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_FdData, E_NOT_OK);
    /* A PENDING update changes the retry payload without another event. */
    const sint8 trim = 3;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdTrim, &trim));
    set_mode(CANIF_ONLINE);
    expect_frame(data_id, 64u);
    expect_attempt(PduRConf_PduRSrcPdu_FdData, E_OK);
    TEST_ASSERT_EQUAL_HEX8(3u, frame.Data[62]);
    idle(2u);
    expect_frame(data_id, 64u);
    idle(4u);
    tx_ack_check(0u, 0u, 0u);
    expect_frame(data_id, 64u);
    tx_ack_check(0u, 1u, 0u);
    idle(7u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

/* RET-05. Restore the bus exactly at expiry. Neither the outstanding
 * retry nor a repetition may escape. A new event still gets a window. */
static void test_expiry(void)
{
    set_mode(CANIF_TX_OFFLINE);
    send_byte(ComConf_ComSignal_FdByte, 1u);
    idle(16u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    set_mode(CANIF_ONLINE);
    idle(1u);
    TEST_ASSERT_FALSE(attempted[PduRConf_PduRSrcPdu_FdData]);
    idle(5u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    send_byte(ComConf_ComSignal_FdByte, 2u);
    expect_frame(data_id, 64u);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[63]);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
/* TRG-16. The last selection under MDT survives a switch to NONE.
 * Stopping the final owner cancels both the request and its override. */
static void test_delayed_metadata(void)
{
    const PduIdType id = ComConf_ComIPdu_Command;
    uint8 value[4] = { 0x41u, 0x03u, 0u, 0u };
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSendWithMetaData(id, value));
    Com_SwitchIpduTxMode(id, FALSE);
    idle(1u);
    value[0] = 0x42u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSendWithMetaData(id, value));
    value[0] = 0x43u;
    idle(1u);
    expect_frame(0x342u, 3u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSendWithMetaData(id, value));
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    idle(3u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    expect_frame(0x421u, 3u);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/* TRG-11. The explicit request survives DIRECT to NONE and one owner
 * stopping during MDT. Stopping the last owner revokes the next one. */
static void test_explicit_ownership(void)
{
    const PduIdType id = ComConf_ComIPdu_FdData;
    const Com_IpduGroupIdType other = ComConf_ComIPduGroup_DiagnosticTx;
    Com_IpduGroupStart(other, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    expect_frame(data_id, 64u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    Com_SwitchIpduTxMode(id, FALSE);
    Com_IpduGroupStop(vehicle);
    idle(2u);
    expect_frame(data_id, 64u);
    tx_ack_check(0u, 2u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    idle(1u);
    Com_IpduGroupStop(other);
    Com_IpduGroupStart(vehicle, FALSE);
    idle(5u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

/* RET-06. NONE suspends monitoring even while a retry outlives the
 * original deadline. The final owner can still cancel it. */
static void test_silent_retry(void)
{
    const PduIdType id = ComConf_ComIPdu_FdData;
    const Com_IpduGroupIdType other = ComConf_ComIPduGroup_DiagnosticTx;
    set_mode(CANIF_TX_OFFLINE);
    send_byte(ComConf_ComSignal_FdByte, 1u);
    idle(1u);
    Com_SwitchIpduTxMode(id, FALSE);
    Com_IpduGroupStart(other, FALSE);
    Com_IpduGroupStop(vehicle);
    idle(18u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    set_mode(CANIF_ONLINE);
    expect_frame(data_id, 64u);
    tx_ack_check(0u, 0u, 0u);
    idle(5u);
    Com_SwitchIpduTxMode(id, TRUE);
    set_mode(CANIF_TX_OFFLINE);
    idle(1u);
    Com_IpduGroupStop(other);
    Com_IpduGroupStart(vehicle, FALSE);
    set_mode(CANIF_ONLINE);
    idle(18u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

/* RET-06. Retry the rejected T6 repetition after switching to NONE.
 * T1 and the retry cannot complete the retired three-send event. */
static void test_retired_repetition(void)
{
    send_byte(ComConf_ComSignal_FdByte, 1u);
    expect_frame(data_id, 64u);
    idle(4u);
    set_mode(CANIF_TX_OFFLINE);
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_FdData, E_NOT_OK);
    Com_SwitchIpduTxMode(ComConf_ComIPdu_FdData, FALSE);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_FdData, E_OK);
#else
    set_mode(CANIF_ONLINE);
    expect_frame(data_id, 64u);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    tx_ack_check(0u, 0u, 0u);
    idle(5u);
}

/* RET-06. Replacing an N-Times event and then entering NONE cancels the
 * fresh event. The rejected submission still owes one updated retry. */
static void check_replacement(Com_SignalIdType signal, PduIdType id,
                              Can_IdType can_id, uint8 length)
{
    set_mode(CANIF_TX_OFFLINE);
    send_byte(signal, 1u);
    idle(1u);
    send_byte(signal, 2u);
    Com_SwitchIpduTxMode(id, FALSE);
    set_mode(CANIF_ONLINE);
    expect_frame(can_id, length);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[length - 1u]);
    tx_ack_check(0u, 0u, 0u);
    idle(18u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

static void test_direct_replacement(void)
{
    check_replacement(ComConf_ComSignal_FdByte, ComConf_ComIPdu_FdData, data_id,
                      64u);
}

static void test_mixed_replacement(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    check_replacement(ComConf_ComSignal_CommandByte, ComConf_ComIPdu_Command,
                      0x421u, 3u);
}

/* RET-06. A rejected cyclic slot survives the switch from MIXED to NONE.
 * The mode change cancels the subsequent periodic slots. */
static void test_cyclic_retry_in_none(void)
{
    set_mode(CANIF_TX_OFFLINE);
    send_byte(ComConf_ComSignal_CommandState, 2u);
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_Command, E_NOT_OK);
    Com_SwitchIpduTxMode(ComConf_ComIPdu_Command, FALSE);
    set_mode(CANIF_ONLINE);
    expect_frame(0x421u, 3u);
    expect_attempt(PduRConf_PduRSrcPdu_Command, E_OK);
    tx_ack_check(1u, 0u, 0u);
    idle(4u);
}

/* INT-01. T1 confirmation blocks the T2 repetition until the T4 cycle.
 * Reject their shared slot. T5 serves both, without moving T6 or T8. */
static void test_mixed_collision(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    tick();
    tick();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    set_mode(CANIF_TX_OFFLINE);
    idle(3u);
    set_mode(CANIF_ONLINE);
    expect_frame(0x421u, 3u);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(2u);
#else
    expect_frame(0x421u, 3u);
    idle(1u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_frame(0x421u, 3u);
    idle(3u);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
/* INT-02. A synchronous Dem callback restarts VehicleTx. The new FD
 * group commit must run at T2 without inheriting the old three-tick MDT. */
static void test_inline_dem_restart(void)
{
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    restart_on_pass = TRUE;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    idle(1u);
    TEST_ASSERT_FALSE(restart_on_pass);
    check_report(1u, 48u, DEM_EVENT_STATUS_PREPASSED);
    tx_ack_check(0u, 1u, 0u);
    set_mode(CANIF_ONLINE);
    expect_frame(data_id, 64u);
    check_report(2u, 48u, DEM_EVENT_STATUS_PREPASSED);
    tx_ack_check(0u, 2u, 0u);
}

/* INT-02. Inline confirmation of the final retry retires the sequence
 * before the route returns. No further retry or timeout is due. */
static void test_inline_retry(void)
{
    send_byte(ComConf_ComSignal_FdByte, 1u);
    expect_frame(data_id, 64u);
    idle(4u);
    expect_frame(data_id, 64u);
    set_mode(CANIF_TX_OFFLINE);
    idle(5u);
    tx_ack_check(0u, 0u, 0u);
    check_report(2u, 48u, DEM_EVENT_STATUS_PREPASSED);
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    idle(1u);
    tx_ack_check(0u, 1u, 0u);
    check_report(3u, 48u, DEM_EVENT_STATUS_PREPASSED);
    set_mode(CANIF_ONLINE);
    idle(17u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

/* INT-03. A retried pure cycle still counts after event replacement.
 * Just two further successes complete the new event. */
static void test_late_cycle(void)
{
    set_mode(CANIF_TX_OFFLINE);
    send_byte(ComConf_ComSignal_CommandState, 2u);
    idle(1u);
    set_mode(CANIF_ONLINE);
    tick();
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    send_byte(ComConf_ComSignal_CommandByte, 2u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(2u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[2]);
    idle(2u);
    expect_frame(0x421u, 3u);
    idle(2u);
}

/* INT-04, INT-05. One mailbox forces the nine-byte stream to retry.
 * Bus-off fails a later 64-byte write. That failure must not retry. */
static void test_mailbox_and_bus_off(void)
{
    TEST_ASSERT_TRUE(host_rx_stop());
    send_byte(ComConf_ComSignal_FdByte, 1u);
    stream(8u, 2u);
    expect_frame(data_id, 64u);
    expect_frame(stream_id, 12u);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[9]);
    Com_SwitchIpduTxMode(ComConf_ComIPdu_FdData, FALSE);
    stream(63u, 3u);
    idle(2u);
    tick();
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    set_mode(CANIF_ONLINE);
    idle(6u);
}

/* A T15 repetition is rejected while the last required confirmation
 * is still outstanding. Its retry must retire with the sequence. */
static void test_final_confirmation(void)
{
    send_byte(ComConf_ComSignal_FdByte, 1u);
    expect_frame(data_id, 64u);
    idle(4u);
    expect_frame(data_id, 64u);
    idle(4u);
    tick();
    for (unsigned i = 0u; i < 5u; ++i) {
        tick();
    }
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    idle(6u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

/* At T12 Command expires. Its callback switches FdData through NONE
 * and commits a new DIRECT event. The retry owed from T11 carries the
 * new data at T12 and earns the first of three credits. */
static void test_callback_replacement(void)
{
    set_mode(CANIF_TX_OFFLINE);
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    idle(10u);
    send_byte(ComConf_ComSignal_FdByte, 1u);
    idle(1u);
    set_mode(CANIF_ONLINE);
    for (unsigned i = 0u; i < 3u; ++i) {
        expect_frame(data_id, 64u);
        expect_attempt(PduRConf_PduRSrcPdu_FdData, E_OK);
        TEST_ASSERT_EQUAL_HEX8(0x55u, frame.Data[63]);
        idle(4u);
    }
    TEST_ASSERT_EQUAL_UINT(2u, timeouts);
}

/* RET-07. Even an unchanged group commit replaces an N-Times event.
 * The rejected single request keeps its own result through a mode change. */
static void test_single_group_retry(void)
{
    const Com_SignalGroupIdType id = ComConf_ComSignalGroup_FdRecordTx;
    send_byte(ComConf_ComSignal_FdByte, 0x39u);
    expect_frame(data_id, 64u);
    set_mode(CANIF_TX_OFFLINE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(id));
    idle(3u);
    expect_attempt(PduRConf_PduRSrcPdu_FdData, E_NOT_OK);
    Com_SwitchIpduTxMode(ComConf_ComIPdu_FdData, FALSE);
    set_mode(CANIF_ONLINE);
    expect_frame(data_id, 64u);
    TEST_ASSERT_EQUAL_HEX8(0x39u, frame.Data[63]);
    tx_ack_check(0u, 1u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(id));
    idle(2u);
    expect_frame(data_id, 64u);
    tx_ack_check(0u, 2u, 0u);
    idle(6u);
}

/* RET-08. A change triggers once despite N=1. Changing padding alone
 * or invalidating the same member twice cannot trigger another frame. */
static void test_page_update(void)
{
    uint8 page[COM_FD_PAGE_LENGTH] = { 0x12u, 0x34u };
    const Com_SignalGroupIdType id = ComConf_ComSignalGroup_FdPageTx;
    page[12] = 0x9Au;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(id, page));
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSend(ComConf_ComIPdu_FdPageTx));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &frame.Data[2], sizeof(page));
    page[1] = 0x43u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(id, page));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &frame.Data[2], sizeof(page));
    idle(3u);
    tx_ack_check(0u, 0u, 2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignalGroup(id));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    TEST_ASSERT_EQUAL_HEX8(0xFEu, frame.Data[63]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignalGroup(id));
    idle(3u);
    tx_ack_check(0u, 0u, 3u);
}

/* RET-09. An unchanged dynamic write sets the update bit even though
 * only a later explicit request sends the new image. */
static void test_unchanged_update_bit(void)
{
    stream(1u, 0xAAu);
    idle(4u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSend(ComConf_ComIPdu_FdStreamTx));
    expect_frame(stream_id, 2u);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0xAAu, frame.Data[1]);
    idle(3u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSend(ComConf_ComIPdu_FdStreamTx));
    expect_frame(stream_id, 2u);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[0]);
}

/* RET-10. Only an independent explicit source can acknowledge the old
 * MIXED image. The dispatch hook's replacement waits for its own slot. */
static void expect_replacement(boolean explicitSend)
{
    tx_ack_check(explicitSend ? 1u : 0u, 0u, 0u);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(2u);
#else
    idle(explicitSend ? 2u : 0u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0xC2u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0xABu, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x39u, frame.Data[2]);
    tx_ack_check(explicitSend ? 2u : 1u, 0u, 0u);
}

static void replace_in_hook(boolean explicitSend)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 0x39u);
    if (explicitSend) {
        TEST_ASSERT_EQUAL_UINT8(E_OK,
                                Com_TriggerIPDUSend(ComConf_ComIPdu_Command));
    }
    replace_command = TRUE;
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x39u, frame.Data[2]);
    expect_replacement(explicitSend);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
/* RET-10. An inline success during submission still belongs to the old event. */
static void test_inline_replacement(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 0x39u);
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    replace_command = TRUE;
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_Command, E_OK);
    set_mode(CANIF_ONLINE);
    expect_replacement(FALSE);
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

static void test_replaced_cycle(void)
{
    replace_in_hook(FALSE);
}

static void test_replaced_cycle_with_explicit(void)
{
    replace_in_hook(TRUE);
}

/* RET-11. A hook can queue a new single send but cannot retire a
 * sampled single as if it belonged to an unfinished N-Times event.
 * Start with a merged cycle or wait for T4 between the T1/T5 cycles. */
static void check_sampled_single(boolean merged)
{
    const uint16 value = 0x123u;
    const unsigned expected = merged ? 1u : 2u;
    send_byte(ComConf_ComSignal_CommandState, 2u);
    if (!merged) {
        expect_frame(0x421u, 3u);
        idle(2u);
    }
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    replace_command = TRUE;
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0x32u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x12u, frame.Data[1]);
    tx_ack_check(expected, 0u, 0u);
    idle(2u);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0xC2u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0xABu, frame.Data[1]);
    tx_ack_check(expected + 1u, 0u, 0u);
}

static void test_single_with_cycle(void)
{
    check_sampled_single(TRUE);
}

static void test_single_between_cycles(void)
{
    check_sampled_single(FALSE);
}

/* RET-12. Veto the first single and every cycle through T13. No PduR
 * attempt can start the twelve-tick window. Then accept the same value. */
static void test_single_veto(void)
{
    const uint16 value = 0x123u;
    veto_command = TRUE;
    send_byte(ComConf_ComSignal_CommandState, 2u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    idle(13u);
    TEST_ASSERT_EQUAL_UINT(4u, command_calls);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    tx_ack_check(0u, 0u, 0u);
    veto_command = FALSE;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    expect_frame(0x421u, 3u);
    tx_ack_check(1u, 0u, 0u);
}

/* RET-13. DIRECT, N=1. The one-tick first interval permits an attempt
 * at T1. It cancels the rejected retry at T2. Recover on a new change. */
static void test_single_first_window(void)
{
    const Com_SignalGroupIdType id = ComConf_ComSignalGroup_FdPageTx;
    uint8 page[COM_FD_PAGE_LENGTH] = { 0x12u, 0x43u };
    set_mode(CANIF_TX_OFFLINE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(id, page));
    idle(1u);
    expect_attempt(PduRConf_PduRSrcPdu_FdPage, E_NOT_OK);
    set_mode(CANIF_ONLINE);
    idle(1u);
    TEST_ASSERT_FALSE(attempted[PduRConf_PduRSrcPdu_FdPage]);
    check_report(1u, 47u, DEM_EVENT_STATUS_PREFAILED);
    tx_ack_check(0u, 0u, 0u);
    page[1] = 0x56u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(id, page));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &frame.Data[2], sizeof(page));
    idle(3u);
    tx_ack_check(0u, 0u, 1u);
    check_report(2u, 47u, DEM_EVENT_STATUS_PREPASSED);
}

/* RET-14. A first single starts at T1 and expires at T18. When a
 * DIRECT window is already running, the T4 write resets it to T21. */
static void check_direct_window(boolean running)
{
    const Com_SignalGroupIdType id = ComConf_ComSignalGroup_FdRecordTx;
    const PduIdType route = PduRConf_PduRSrcPdu_FdData;
    set_mode(CANIF_TX_OFFLINE);
    if (running) {
        send_byte(ComConf_ComSignal_FdByte, 1u);
        idle(4u);
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(id));
    idle(running ? 16u : 17u);
    TEST_ASSERT_EQUAL_UINT(0u, reports);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    expect_attempt(route, E_NOT_OK);
    set_mode(CANIF_ONLINE);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    check_report(1u, 48u, DEM_EVENT_STATUS_PREFAILED);
    TEST_ASSERT_FALSE(attempted[route]);
    tx_ack_check(0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(id));
    expect_frame(data_id, 64u);
    tx_ack_check(0u, 1u, 0u);
    check_report(2u, 48u, DEM_EVENT_STATUS_PREPASSED);
}

static void test_idle_direct_window(void)
{
    check_direct_window(FALSE);
}

static void test_active_direct_window(void)
{
    check_direct_window(TRUE);
}

/* RET-15. Replacing the event at T4 keeps the MIXED deadline at T12.
 * Both monitored signals time out before another Command attempt. */
static void test_active_mixed_window(void)
{
    const uint16 value = 0xABCu;
    set_mode(CANIF_TX_OFFLINE);
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 0xA5u);
    idle(4u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    idle(7u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    expect_attempt(PduRConf_PduRSrcPdu_Command, E_NOT_OK);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(2u, timeouts);
    check_report(2u, 49u, DEM_EVENT_STATUS_PREFAILED);
    TEST_ASSERT_FALSE(attempted[PduRConf_PduRSrcPdu_Command]);
}

/* RET-16. The old frame fails after replacement. Recovery sends the
 * single request once with the newly committed value. */
static void test_late_replaced_failure(void)
{
    const uint16 value = 0xABCu;
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 0xA5u);
    tick();
    expect_attempt(PduRConf_PduRSrcPdu_Command, E_OK);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    TEST_ASSERT_TRUE(host_comm_bus_off());
    tx_ack_check(0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT(0u, reports);
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    set_mode(CANIF_ONLINE);
    idle(2u);
    expect_frame(0x421u, 3u);
    check_report(2u, 49u, DEM_EVENT_STATUS_PREPASSED);
    TEST_ASSERT_EQUAL_HEX8(0xC2u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0xABu, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, frame.Data[2]);
    tx_ack_check(1u, 0u, 0u);

    /* T4 consumed the single. Only the cycles at T7 and T9 or T10 remain. */
    idle(2u);
    tx_ack_check(1u, 0u, 0u);
    expect_frame(0x421u, 3u);
    tx_ack_check(2u, 0u, 0u);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(2u);
#else
    idle(1u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_frame(0x421u, 3u);
    tx_ack_check(3u, 0u, 0u);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_single_with_cycle);
    RUN_TEST(test_single_between_cycles);
    RUN_TEST(test_single_veto);
    RUN_TEST(test_single_first_window);
    RUN_TEST(test_idle_direct_window);
    RUN_TEST(test_active_direct_window);
    RUN_TEST(test_active_mixed_window);
    RUN_TEST(test_late_replaced_failure);
    RUN_TEST(test_replaced_cycle);
    RUN_TEST(test_replaced_cycle_with_explicit);
    RUN_TEST(test_single_group_retry);
    RUN_TEST(test_page_update);
    RUN_TEST(test_unchanged_update_bit);
    RUN_TEST(test_latest_image);
    RUN_TEST(test_repetition_grid);
    RUN_TEST(test_expiry);
#if (COM_META_DATA_SUPPORT) == STD_ON
    RUN_TEST(test_delayed_metadata);
    RUN_TEST(test_callout_selection);
    RUN_TEST(test_callout_entry_veto);
    RUN_TEST(test_callout_stop);
    RUN_TEST(test_callout_dispatch_veto);
    RUN_TEST(test_callout_rejection);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    RUN_TEST(test_explicit_ownership);
    RUN_TEST(test_silent_retry);
    RUN_TEST(test_retired_repetition);
    RUN_TEST(test_direct_replacement);
    RUN_TEST(test_mixed_replacement);
    RUN_TEST(test_cyclic_retry_in_none);
    RUN_TEST(test_mixed_collision);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_inline_retry);
    RUN_TEST(test_inline_dem_restart);
    RUN_TEST(test_inline_replacement);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    RUN_TEST(test_late_cycle);
    RUN_TEST(test_mailbox_and_bus_off);
    RUN_TEST(test_final_confirmation);
    RUN_TEST(test_callback_replacement);
    return UNITY_END();
}
