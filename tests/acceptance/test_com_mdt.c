/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_mdt.c
 * @brief Check Com minimum delay through the host CAN mailbox.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_schm.h"
#include "unity.h"

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
static Aosar_HostCanFrameType frame;
static unsigned timeouts;

/* Serial fixture, reset before each test. Count only FdPage attempts. */
static unsigned page_calls;

static boolean mdt_callout(PduIdType id, PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    if (id == ComConf_ComIPdu_FdPageTx) {
        TEST_ASSERT_EQUAL_UINT32(64u, pdu->SduLength);
        ++page_calls;
    }
    return TRUE;
}

/* Commit at most once, outside TxIPdu, from the FdData pull itself. */
static boolean commit_record;

static boolean mdt_pull(PduIdType id, PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_FdData, id);
    TEST_ASSERT_EQUAL_UINT32(64u, pdu->SduLength);
    if (commit_record) {
        commit_record = FALSE;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    }
    return FALSE;
}

const Com_TxIpduCalloutType Com_TxIpduCallouts[] = { &mdt_callout, &mdt_pull };

static void timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_HEX16(0x412u, handle);
    ++timeouts;
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { timeout, timeout };

void setUp(void)
{
    commit_record = FALSE;
    page_calls = 0u;
    timeouts = 0u;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    TEST_ASSERT_TRUE(host_comm_start());
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

static void tick(void)
{
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
}

static void idle(unsigned ticks)
{
    for (unsigned i = 0u; i < ticks; ++i) {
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

/* MDT-02, MDT-03 and MDT-07. T1 confirmation moves expiry to T4.
 * Pulling the pending image at T2 must leave that deadline unchanged. */
static void test_confirmation_and_latest_image(void)
{
    uint8 data[64];
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    stream(63u, 1u);
    tick();
    tick();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    stream(4u, 2u);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_TriggerTransmit(ComConf_ComIPdu_FdStreamTx, &pdu));
    TEST_ASSERT_EQUAL_UINT32(5u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(2u, data[1]);
    stream(63u, 3u);
    stream(8u, 4u);
    idle(1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 12u);
    TEST_ASSERT_EQUAL_HEX8(4u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[9]);
    idle(3u);
}

/* MDT-04. Complete at the exact expiry boundary. */
static void test_late_confirmation(void)
{
    stream(0u, 0u);
    for (unsigned i = 0u; i < 4u; ++i) {
        tick();
    }
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    stream(4u, 5u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 5u);
}

/* MDT-05. A MIXED event at T8 moves the T10 frame to T12 only. */
static void test_cyclic_phase(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    expect_frame(0x421u, 3u);
    idle(7u);
    send_byte(ComConf_ComSignal_CommandByte, 8u);
    expect_frame(0x421u, 3u);
    idle(3u);
    expect_frame(0x421u, 3u);
    idle(7u);
    expect_frame(0x421u, 3u);

    /* A purely cyclic MIXED submission starts MDT only when enabled. */
    send_byte(ComConf_ComSignal_CommandByte, 21u);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(3u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_frame(0x421u, 3u);
}

/* CAL-14. Enter PERIODIC with idle MDT. With cyclic MDT enabled,
 * the next DIRECT opportunity waits for the first period's MDT. */
static void test_callout_modes(void)
{
    const PduIdType id = ComConf_ComIPdu_FdPageTx;
    Com_SwitchIpduTxMode(id, FALSE);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    TEST_ASSERT_EQUAL_UINT(1u, page_calls);
    Com_SwitchIpduTxMode(id, TRUE);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(3u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    idle(4u);
    TEST_ASSERT_EQUAL_UINT(2u, page_calls);
    Com_SwitchIpduTxMode(id, FALSE);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    TEST_ASSERT_EQUAL_UINT(3u, page_calls);
}

#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/* PULL-17. FdData clears on confirmation, not on either pull. */
static void test_confirm_bit(void)
{
    uint8 bytes[64];
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
    const PduIdType id = CanIfConf_CanIfTxPduCfg_FdData;
    send_byte(ComConf_ComSignal_FdByte, 0x41u);
    tick();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_TriggerTransmit(id, &pdu));
    TEST_ASSERT_EQUAL_HEX8(0x80u, bytes[62]);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_TriggerTransmit(id, &pdu));
    TEST_ASSERT_EQUAL_HEX8(0x80u, bytes[62]);
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(ComConf_ComIPdu_FdData));
    idle(4u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[62]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_TriggerTransmit(id, &pdu));
    TEST_ASSERT_EQUAL_HEX8(0u, bytes[62]);
}
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

/* MDT-06 and MDT-07. DIRECT holds the first PERIODIC request until T4.
 * Its three-tick phase starts there. Only cyclic MDT delays T7 to T8. */
static void test_first_cycle_and_mode_change(void)
{
    const uint8 page[COM_FD_PAGE_LENGTH] = { 0x12u, 0x34u };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx, page));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    idle(1u);
    Com_SwitchIpduTxMode(ComConf_ComIPdu_FdPageTx, FALSE);
    idle(2u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    idle(2u);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(1u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
/* A merged event still starts MDT with cyclic supervision disabled. */
static void test_inline_confirmation(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    send_byte(ComConf_ComSignal_CommandByte, 2u);
    idle(3u);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[2]);
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
/* An event frame remains eligible after the T3 request is rejected.
 * Its T4 confirmation moves the next FD transmission from T6 to T7. */
static void test_event_before_rejection(void)
{
    stream(63u, 1u);
    tick();
    tick();
    tick();
    stream(8u, 2u);
    tick();
    stream(4u, 3u);
    tick();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    idle(2u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 5u);
    TEST_ASSERT_EQUAL_HEX8(3u, frame.Data[1]);
}

#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF
/* MDT-06. Keep the T0 cyclic frame in hardware across a T1 event.
 * Its T2 confirmation must not extend the event's four-tick delay. */
static void check_pending_cycle(CanIf_PduModeType mode)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    tick();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, mode));
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    tick();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    send_byte(ComConf_ComSignal_CommandByte, 2u);
    tick();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, frame.Data[2]);
    idle(2u);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[2]);
}

static void test_cycle_before_rejection(void)
{
    check_pending_cycle(CANIF_ONLINE);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
static void test_cycle_before_inline_confirmation(void)
{
    check_pending_cycle(CANIF_TX_OFFLINE_ACTIVE);
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF */
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF */

static void test_rejected_attempt(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    stream(1u, 1u);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    stream(1u, 2u);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
    idle(2u);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF */
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 2u);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[1]);
}

/* MDT-08. The five-tick deadline releases a seven-tick delay. */
static void test_deadline_release(void)
{
    TEST_ASSERT_TRUE(host_rx_stop());
    send_byte(ComConf_ComSignal_FdByte, 1u);
    tick();
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    send_byte(ComConf_ComSignal_FdByte, 2u);
    idle(4u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[63]);
    idle(7u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
}

static void test_last_group_stop(void)
{
    const Com_IpduGroupIdType other = ComConf_ComIPduGroup_DiagnosticTx;
    send_byte(ComConf_ComSignal_FdByte, 1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    Com_IpduGroupStart(other, TRUE);
    send_byte(ComConf_ComSignal_FdByte, 2u);
    Com_IpduGroupStop(vehicle);
    idle(1u);
    Com_IpduGroupStop(other);
    Com_IpduGroupStart(vehicle, FALSE);
    idle(1u);
    send_byte(ComConf_ComSignal_FdByte, 3u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_HEX8(3u, frame.Data[63]);
    idle(7u);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
/* META-09. A later trigger replaces a temporary ID during MDT. A plain
 * trigger samples the persistent ID even if it changes before dispatch. */
static void test_delayed_metadata(void)
{
    const PduIdType id = ComConf_ComIPdu_FdStreamTx;
    const uint8 first[4] = { 0x51u, 0u, 0u, 0u };
    const uint8 second[4] = { 0x52u, 0u, 0u, 0u };
    const uint8 payload = 0x54u;
    stream(1u, 1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSendWithMetaData(id, first));
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSendWithMetaData(id, second));
    idle(1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x452u, 2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSendWithMetaData(id, second));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx,
                                            &payload, 1u, first));
    idle(1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x451u, 2u);
    TEST_ASSERT_EQUAL_HEX8(payload, frame.Data[1]);
}

/* META-12. Leave a temporary frame pending past the five-tick deadline.
 * Neither expiry nor the eventual failure may replace the committed ID. */
static void test_metadata_recovery(void)
{
    const uint8 item[4] = { 0x66u, 0u, 0u, 0u };
    const uint8 once[4] = { 0x67u, 0u, 0u, 0u };
    const uint8 byte = 0x62u;
    const PduIdType id = ComConf_ComIPdu_FdData;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalWithMetaData(
                                      ComConf_ComSignal_FdByte, &byte, item));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSendWithMetaData(id, once));
    for (unsigned i = 0u; i < 6u; ++i) {
        tick();
    }
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSendWithMetaData(id, once));
    idle(7u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x466u, 64u);
    TEST_ASSERT_EQUAL_HEX8(byte, frame.Data[63]);
}

/* META-13/14. No staged value reaches a cycle. Restart without
 * initialization to release MDT but preserve both committed values. */
static void test_shadow_metadata(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecordTx;
    const Com_SignalIdType mode = ComConf_ComSignal_FdModeTx;
    const uint8 item[4] = { 0x63u, 0u, 0u, 0u };
    const uint8 next[4] = { 0x64u, 0u, 0u, 0u };
    const uint8 explicitId[4] = { 0x6Au, 0u, 0u, 0u };
    const uint16 count = 0x225u;
    const uint8 value = 3u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK,
        Com_SendSignalWithMetaData(ComConf_ComSignal_FdCountTx, &count, item));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignalWithMetaData(mode, &value, next));
    Com_SwitchIpduTxMode(ComConf_ComIPdu_FdData, FALSE);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[49]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(group));
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(ComConf_ComIPdu_FdData));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x464u, 64u);
    TEST_ASSERT_EQUAL_HEX8(value, frame.Data[49]);
    TEST_ASSERT_EQUAL_HEX8(0x22u, frame.Data[1]);

    /* Explicit group ID wins and the next plain commit cannot resurrect
     * the staged ID. A fresh stage is consumed by group invalidation. */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignalWithMetaData(mode, &value, item));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignalGroupWithMetaData(group, explicitId));
    idle(6u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x46Au, 64u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(group));
    idle(6u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x46Au, 64u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignalWithMetaData(mode, &value, item));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignalGroup(group));
    idle(6u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x463u, 64u);
    TEST_ASSERT_EQUAL_HEX8(0x0Eu, frame.Data[49]);
    /* A later standalone write must survive the next plain group commit. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalWithMetaData(
                                      ComConf_ComSignal_FdByte, &value, next));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(group));
    idle(6u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x464u, 64u);
}

#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/* PULL-19. A pull-time group commit changes neither the bytes nor the
 * identifier of the active write. Its own event waits for the seven ticks. */
static void test_pull_commit(void)
{
    const uint8 item[4] = { 0x65u, 0u, 0u, 0u };
    const uint8 value = 4u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK,
        Com_SendSignalWithMetaData(ComConf_ComSignal_FdModeTx, &value, item));
    commit_record = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(ComConf_ComIPdu_FdData));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_FALSE(commit_record);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[49]);
    idle(6u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x465u, 64u);
    TEST_ASSERT_EQUAL_HEX8(value, frame.Data[49]);
}
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

/* A preserving start keeps stopped writes and staged IDs. Only the first
 * initializing owner resets them, alongside the payload and shadow. */
static void test_stopped_metadata(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecordTx;
    const Com_SignalIdType mode = ComConf_ComSignal_FdModeTx;
    const uint8 item[4] = { 0x65u, 0u, 0u, 0u };
    const uint8 value = 4u;
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignalWithMetaData(mode, &value, item));
    Com_IpduGroupStart(vehicle, FALSE);
    Com_IpduGroupStart(ComConf_ComIPduGroup_DiagnosticTx, TRUE);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(group));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x465u, 64u);
    TEST_ASSERT_EQUAL_HEX8(value, frame.Data[49]);
    Com_IpduGroupStop(ComConf_ComIPduGroup_DiagnosticTx);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignalWithMetaData(mode, &value, item));
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(group));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[49]);
}

/* META-16 Tx. Include padding and the last byte of the 64-byte FD frame.
 * Neither a shadow call nor an individual member may replace the array. */
static void test_array_metadata(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdPageTx;
    const uint8 item[4] = { 0x68u, 0u, 0u, 0u };
    uint8 bytes[COM_FD_PAGE_LENGTH] = { 0x31u, 0x21u };
    bytes[3] = 0x5Au;
    bytes[COM_FD_PAGE_LENGTH - 1u] = 0x6Bu;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroupArrayWithMetaData(group, bytes, item));
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    const uint8 other[4] = { 0x69u, 0u, 0u, 0u };
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignalGroupWithMetaData(group, other));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignalWithMetaData(
                                ComConf_ComSignal_FdPageFlagsTx, bytes, other));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    bytes[3] = 0u;
    expect_frame(AOSAR_CAN_FD_FLAG | 0x468u, 64u);
    bytes[3] = 0x5Au;
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, &frame.Data[2], sizeof(bytes));
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

int main(void)
{
    UNITY_BEGIN();
#if (COM_META_DATA_SUPPORT) == STD_ON
    RUN_TEST(test_delayed_metadata);
    RUN_TEST(test_metadata_recovery);
    RUN_TEST(test_shadow_metadata);
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    RUN_TEST(test_pull_commit);
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
    RUN_TEST(test_stopped_metadata);
    RUN_TEST(test_array_metadata);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    RUN_TEST(test_confirm_bit);
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
    RUN_TEST(test_confirmation_and_latest_image);
    RUN_TEST(test_late_confirmation);
    RUN_TEST(test_cyclic_phase);
    RUN_TEST(test_callout_modes);
    RUN_TEST(test_first_cycle_and_mode_change);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_inline_confirmation);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
    RUN_TEST(test_event_before_rejection);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF
    RUN_TEST(test_cycle_before_rejection);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_cycle_before_inline_confirmation);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF */
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF */
    RUN_TEST(test_rejected_attempt);
    RUN_TEST(test_deadline_release);
    RUN_TEST(test_last_group_stop);
    return UNITY_END();
}
