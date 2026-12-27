/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_n_times.c
 * @brief Exercise event repetitions and deadlines through the host CAN stack.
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
#include "tx_ack.h"
#include "unity.h"

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
static Aosar_HostCanFrameType frame;
static unsigned state_timeouts;
static unsigned byte_timeouts;
static unsigned fd_timeouts;
static boolean replace_stream;
static unsigned stop_errors;
static CbkHandleIdType stopped_handle;

void Com_HostTxError(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    ++stop_errors;
    stopped_handle = handle;
}

static void stream(uint8 length, uint8 value)
{
    uint8 bytes[63] = { value };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, bytes, length));
}

static void command_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    if (handle == 0u) {
        ++state_timeouts;
    } else {
        TEST_ASSERT_EQUAL_HEX16(0xFFFFu, handle);
        ++byte_timeouts;
        if (replace_stream) {
            stream(8u, 0x55u);
        }
    }
}

static void fd_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_HEX16(0x412u, handle);
    ++fd_timeouts;
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { command_timeout,
                                                             fd_timeout };

void setUp(void)
{
    tx_ack_reset();
    state_timeouts = byte_timeouts = fd_timeouts = 0u;
    replace_stream = FALSE;
    stop_errors = 0u;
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

/* NT-01. The alternate DIRECT selection sends once. The array commit
 * returns to the default selection and requires 256 confirmations. */
static void test_count_limits(void)
{
    uint8 page[COM_FD_PAGE_LENGTH] = { 0xA5u, 0x5Au };
    Com_SwitchIpduTxMode(ComConf_ComIPdu_FdPageTx, FALSE);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    idle(2u);

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx, page));
    for (unsigned i = 0u; i < 256u; ++i) {
        tx_ack_check(0u, 0u, 1u);
        expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &frame.Data[2], sizeof(page));
        if (i == 127u) {
            /* NT-17. Updating only padding preserves the 256 credits. */
            page[4] = 0xA5u;
            TEST_ASSERT_EQUAL_UINT8(
                E_OK, Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx,
                                               page));
        }
    }
    idle(2u);
    tx_ack_check(0u, 0u, 2u);
}

/* NT-01, NT-02. Only a group commit starts monitoring. An event starts
 * three ticks of MDT. Repetitions use two ticks when cyclic MDT is off. */
static void test_group_repetitions(void)
{
    const sint8 trim = 3;
    send_byte(ComConf_ComSignal_FdModeTx, 5u);
    idle(11u);
    TEST_ASSERT_EQUAL_UINT(0u, fd_timeouts);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_HEX8(5u, frame.Data[49]);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdTrim, &trim));
    idle(2u);
    /* Confirm T4 at T5. Reloading MDT moves the last frame to T8.
     * With cyclic MDT off the repetition period still gives T6. */
    tick();
    tick();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x422u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(3u, frame.Data[62]);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(2u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    tx_ack_check(0u, 0u, 0u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    tx_ack_check(0u, 1u, 0u);
    idle(10u);
    TEST_ASSERT_EQUAL_UINT(0u, fd_timeouts);
}

/* NT-02, NT-06. Two successful confirmations cannot cancel or extend
 * the original deadline. Expiry must also discard a delayed repetition. */
static void test_partial_success_timeout(void)
{
    send_byte(ComConf_ComSignal_FdByte, 1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    idle(2u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    idle(5u);
    TEST_ASSERT_EQUAL_UINT(0u, fd_timeouts);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, fd_timeouts);
    idle(10u);
    TEST_ASSERT_EQUAL_UINT(1u, fd_timeouts);
    tx_ack_check(0u, 0u, 0u);
}

/* A replacement immediately after T1 inherits three ticks of MDT.
 * The new window must accommodate T4, T7 and T10 (T9 with cyclic MDT off). */
static void test_inherited_delay(void)
{
    send_byte(ComConf_ComSignal_FdByte, 1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    send_byte(ComConf_ComSignal_FdByte, 2u);
    idle(2u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    idle(2u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    idle(1u);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(1u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    idle(3u);
    TEST_ASSERT_EQUAL_UINT(0u, fd_timeouts);
}

/* NT-03. A DIRECT event at T4 replaces the initial ten-tick window
 * with the regular eleven-tick window, even before its first attempt. */
static void test_direct_replacement(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    send_byte(ComConf_ComSignal_FdByte, 1u);
    idle(4u);
    send_byte(ComConf_ComSignal_FdByte, 2u);
    idle(10u);
    TEST_ASSERT_EQUAL_UINT(0u, fd_timeouts);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, fd_timeouts);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    idle(10u);
}

/* NT-03, NT-06. The MIXED replacement keeps T8. Both bindings fire
 * exactly once. The independent cyclic request is still due at T9. */
static void test_mixed_replacement(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    idle(3u);
    send_byte(ComConf_ComSignal_CommandByte, 2u);
    idle(4u);
    TEST_ASSERT_EQUAL_UINT(0u, state_timeouts + byte_timeouts);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, state_timeouts);
    TEST_ASSERT_EQUAL_UINT(1u, byte_timeouts);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[2]);
    idle(3u);
    TEST_ASSERT_EQUAL_UINT(2u, state_timeouts + byte_timeouts);
}

/* NT-04. The event at T1 and last repetition at T5 share cyclic slots. */
static void test_mixed_overlap(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    expect_frame(0x421u, 3u);
    idle(1u);
    expect_frame(0x421u, 3u);
    idle(1u);
    tx_ack_check(0u, 0u, 0u);
    expect_frame(0x421u, 3u);
    tx_ack_check(1u, 0u, 0u);
    idle(3u);
    expect_frame(0x421u, 3u);
    tx_ack_check(2u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT(0u, state_timeouts + byte_timeouts);
}

/* NT-10. The explicit send at T2 succeeds independently. The MIXED
 * event still requires T1, T3 and T5, including the merged cyclic slot. */
static void test_explicit_during_sequence(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    expect_frame(0x421u, 3u);
    tx_ack_check(0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(ComConf_ComIPdu_Command));
    expect_frame(0x421u, 3u);
    tx_ack_check(1u, 0u, 0u);
    expect_frame(0x421u, 3u);
    idle(1u);
    tx_ack_check(1u, 0u, 0u);
    expect_frame(0x421u, 3u);
    tx_ack_check(2u, 0u, 0u);
}

/* NT-04, NT-05. A second event replaces the rejected T2 event.
 * T1 remains a pure cycle. Its late success plus T3 and T5 finish
 * the replacement, so no extra repetition may escape at T7. */
static void test_pending_cycle(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    tick();
    send_byte(ComConf_ComSignal_CommandByte, 0x77u);
    tick();
    send_byte(ComConf_ComSignal_CommandByte, 0x88u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, frame.Data[2]);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0x88u, frame.Data[2]);
    idle(1u);
    expect_frame(0x421u, 3u);
    idle(3u);
    TEST_ASSERT_EQUAL_UINT(0u, state_timeouts + byte_timeouts);
}

/* T1 served both a cycle and the replaced event. Its late success must
 * leave all three transmissions of the new event due at T3, T5 and T7. */
static void test_replaced_merged_frame(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 0x77u);
    tick();
    tick();
    send_byte(ComConf_ComSignal_CommandByte, 0x88u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x77u, frame.Data[2]);
    for (unsigned i = 0u; i < 3u; ++i) {
        tx_ack_check(0u, 0u, 0u);
        expect_frame(0x421u, 3u);
        TEST_ASSERT_EQUAL_HEX8(0x88u, frame.Data[2]);
        idle(1u);
    }
    tx_ack_check(1u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT(0u, state_timeouts + byte_timeouts);
}

/* NT-05. Rejection and Bus-off leave both confirmations outstanding.
 * The two-tick cadence continues without a next-tick retry. */
static void test_failed_attempts(void)
{
    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    stream(8u, 0x66u);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    idle(1u);
    tick();
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    for (unsigned i = 0u; i < 2u; ++i) {
        idle(1u);
        expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 12u);
        TEST_ASSERT_EQUAL_HEX8(0x66u, frame.Data[1]);
        TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[9]);
    }
    idle(2u);
}

/* Both short frames are required despite the old 64-byte success. */
static void test_late_replaced_event(void)
{
    stream(63u, 1u);
    tick();
    stream(4u, 2u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 5u);
    idle(1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 5u);
    TEST_ASSERT_EQUAL_HEX8(2u, frame.Data[1]);
    idle(2u);
}

/* NT-11. T1 is a cycle. T2 and T4 supply two of the three event
 * successes. Hold the pure T5 cycle across the end of the sequence. */
static void hold_mixed_cycle(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    expect_frame(0x421u, 3u);
    tx_ack_check(1u, 0u, 0u);
    send_byte(ComConf_ComSignal_CommandByte, 0x77u);
    expect_frame(0x421u, 3u);
    idle(1u);
    expect_frame(0x421u, 3u);
    tick();
    tx_ack_check(1u, 0u, 0u);
}

static void confirm_mixed_cycle(unsigned acknowledgements)
{
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x421u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x77u, frame.Data[2]);
    tx_ack_check(acknowledgements, 0u, 0u);
}

static void test_cycle_after_switch(void)
{
    hold_mixed_cycle();
    Com_SwitchIpduTxMode(ComConf_ComIPdu_Command, FALSE);
    confirm_mixed_cycle(2u);
    idle(6u);
}

/* NT-11. A failed late cycle after the switch cannot acknowledge the
 * old image. Re-enable MIXED and confirm the next cycle once. */
static void test_failed_cycle_after_switch(void)
{
    hold_mixed_cycle();
    Com_SwitchIpduTxMode(ComConf_ComIPdu_Command, FALSE);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    tx_ack_check(1u, 0u, 0u);
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    Com_SwitchIpduTxMode(ComConf_ComIPdu_Command, TRUE);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0x77u, frame.Data[2]);
    tx_ack_check(2u, 0u, 0u);
}

static void test_cycle_after_timeout(void)
{
    hold_mixed_cycle();
    /* A busy mailbox rejects the remaining attempts through T8. */
    tick();
    tick();
    TEST_ASSERT_EQUAL_UINT(0u, state_timeouts + byte_timeouts);
    tick();
    TEST_ASSERT_EQUAL_UINT(1u, state_timeouts);
    TEST_ASSERT_EQUAL_UINT(1u, byte_timeouts);
    tx_ack_check(1u, 0u, 0u);
    confirm_mixed_cycle(2u);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
static void test_cycle_after_final_success(void)
{
    hold_mixed_cycle();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    tick();
    /* T6 earns the final credit. T5 can now only acknowledge itself. */
    tx_ack_check(2u, 0u, 0u);
    confirm_mixed_cycle(3u);
}

/* NT-08. A pure MIXED cycle at T1 can finish the event after two inline
 * successes at T2 and T4. One inline success alone leaves one still due. */
static void stop_after_cycle(boolean complete)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    tick();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    send_byte(ComConf_ComSignal_CommandByte, 0x77u);
    tick();
    if (complete) {
        tick();
        tick();
    }
    tx_ack_check(0u, 0u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    tx_ack_check(complete ? 1u : 0u, 0u, 0u);
    TEST_ASSERT_EQUAL_HEX32(0x421u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, frame.Data[2]);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(complete ? 0u : 1u, stop_errors);
    if (!complete) {
        TEST_ASSERT_EQUAL_UINT16(0u, stopped_handle);
    }
}

static void test_cycle_completes_sequence(void)
{
    stop_after_cycle(TRUE);
}

static void test_cycle_before_final_success(void)
{
    stop_after_cycle(FALSE);
}

/* NT-09. The FD frame from T1 stays pending. With cyclic MDT on, expiry
 * at T10 preempts the third inline success. With it off, T8 suffices. */
static void finish_inline_sequence(boolean stopFirst)
{
    send_byte(ComConf_ComSignal_FdByte, 0x48u);
    tick();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    for (unsigned i = 0u; i < 9u; ++i) {
        tick();
    }
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    const unsigned expired = 1u;
#else
    const unsigned expired = 0u;
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    TEST_ASSERT_EQUAL_UINT(expired, fd_timeouts);
    tx_ack_check(0u, 1u - expired, 0u);
    if (stopFirst) {
        Com_IpduGroupStop(vehicle);
        TEST_ASSERT_EQUAL_UINT(expired, stop_errors);
    }
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x422u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x48u, frame.Data[63]);
    tx_ack_check(0u, 1u - expired, 0u);
    if (!stopFirst) {
        Com_IpduGroupStop(vehicle);
    }
    TEST_ASSERT_EQUAL_UINT(expired, stop_errors);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    TEST_ASSERT_EQUAL_UINT16(3u, stopped_handle);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
}

static void test_inline_completes_sequence(void)
{
    finish_inline_sequence(TRUE);
}

static void test_late_sequence_result(void)
{
    finish_inline_sequence(FALSE);
}

/* Only one hardware frame remains after the inline success. */
static void test_inline_confirmation(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    stream(0u, 0u);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    idle(1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 1u);
    idle(2u);
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

/* Silence past expiry proves both stops retired the sequence and timer. */
static void test_switch_and_stop(void)
{
    const PduIdType id = ComConf_ComIPdu_FdData;
    send_byte(ComConf_ComSignal_FdByte, 1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    Com_SwitchIpduTxMode(id, FALSE);
    idle(11u);
    Com_SwitchIpduTxMode(id, TRUE);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    idle(2u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    idle(11u);
    TEST_ASSERT_EQUAL_UINT(0u, fd_timeouts);
}

/* An earlier I-PDU times out at T8. Its callback replaces the stream
 * repetition already frozen for T8. Only the new T9 and T11 frames remain. */
static void test_callback_replacement(void)
{
    replace_stream = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 1u);
    idle(5u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    stream(63u, 1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 64u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, byte_timeouts);
    Com_SwitchIpduTxMode(ComConf_ComIPdu_Command, FALSE);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 12u);
    TEST_ASSERT_EQUAL_HEX8(0x55u, frame.Data[1]);
    idle(1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 12u);
    idle(2u);
}

/* NT-12. The first write equals initialization. Only the cyclic frame
 * is due. Later equal writes must leave T2/T4/T5 and its credit intact. */
static void test_change_in_mixed(void)
{
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 0x7Eu);
    expect_frame(0x421u, 3u);
    tx_ack_check(1u, 0u, 0u);
    send_byte(ComConf_ComSignal_CommandByte, 0x56u);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0x56u, frame.Data[2]);
    send_byte(ComConf_ComSignal_CommandByte, 0x56u);
    idle(1u);
    expect_frame(0x421u, 3u);
    tx_ack_check(1u, 0u, 0u);
    expect_frame(0x421u, 3u);
    tx_ack_check(2u, 0u, 0u);
    idle(3u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(0u, stop_errors);
}

/* NT-13. A one-shot replaces the old MIXED sequence. Its stale event
 * result earns no credit. Writing the same 12-bit value triggers again. */
static void test_one_shot_replaces_event(void)
{
    const uint16 value = 0xABCu;
    send_byte(ComConf_ComSignal_CommandState, 2u);
    send_byte(ComConf_ComSignal_CommandByte, 0x39u);
    tick();
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[1]);
    tx_ack_check(0u, 0u, 0u);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0xC2u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0xABu, frame.Data[1]);
    tx_ack_check(1u, 0u, 0u);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    expect_frame(0x421u, 3u);
    tx_ack_check(2u, 0u, 0u);
    expect_frame(0x421u, 3u);
    tx_ack_check(3u, 0u, 0u);
    idle(3u);
}

/* NT-14. A confirmed one-shot is independent of a newer event even
 * when both requests use the same lower-layer handle. */
static void test_event_after_one_shot(void)
{
    const uint16 value = 2u;
    send_byte(ComConf_ComSignal_CommandState, 2u);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    tick();
    send_byte(ComConf_ComSignal_CommandByte, 0x79u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, frame.Data[2]);
    tx_ack_check(2u, 0u, 0u);
    for (unsigned i = 0u; i < 3u; ++i) {
        if (i != 0u) {
            idle(1u);
        }
        tx_ack_check(2u, 0u, 0u);
        expect_frame(0x421u, 3u);
        TEST_ASSERT_EQUAL_HEX8(0x79u, frame.Data[2]);
    }
    tx_ack_check(3u, 0u, 0u);
}

/* NT-15. One prefix byte precedes the tail. Determine the wire length
 * independently of Com and the CAN driver. Both attempts must preserve
 * the same committed data and clear any bytes beyond the actual tail. */
static void check_tail(const uint8 *bytes, uint32 length)
{
    static const uint8 sizes[] = { 1u,  2u,  3u,  4u,  5u,  6u,  7u, 8u,
                                   12u, 16u, 20u, 24u, 32u, 48u, 64u };
    const Com_SignalIdType id = ComConf_ComSignal_FdStreamTx;
    TEST_ASSERT_TRUE(length < 64u);
    unsigned slot = 0u;
    while (sizes[slot] <= length) {
        ++slot;
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, bytes, length));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_SendDynSignal(id, bytes, 64u));
    for (unsigned n = 0u; n < 2u; ++n) {
        if (n != 0u) {
            idle(1u);
        }
        expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, sizes[slot]);
        TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[0]);
        if (length != 0u) {
            TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, &frame.Data[1], length);
        }
        for (uint32 i = length + 1u; i < sizes[slot]; ++i) {
            TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[i]);
        }
        TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, bytes, length));
    }
    idle(3u);
}

/* Grow from zero to 63 and shrink to zero. At each nonempty length
 * change just the last byte, even if the FD DLC stays the same. */
static void test_dynamic_changes(void)
{
    uint8 bytes[64] = { 0xAAu };
    const Com_SignalIdType id = ComConf_ComSignal_FdStreamTx;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, bytes, 1u));
    idle(3u);
    for (uint32 step = 0u; step <= 126u; ++step) {
        const uint32 length = (step <= 63u) ? step : (126u - step);
        check_tail(bytes, length);
        if (length != 0u) {
            bytes[length - 1u] ^= 0x6Du;
            check_tail(bytes, length);
        }
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(id));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0xDEu, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0xADu, frame.Data[2]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(id));
    idle(1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 3u);
    idle(2u);
}

/* NT-16. The group leader is excluded from comparison. A staged change
 * reverted before commit cannot trigger. The last member still can. */
static void test_member_selection(void)
{
    const Com_SignalGroupIdType id = ComConf_ComSignalGroup_FdRecordTx;
    const uint16 count = 0xABCu;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdCountTx, &count));
    send_byte(ComConf_ComSignal_FdModeTx, 5u);
    send_byte(ComConf_ComSignal_FdModeTx, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(id));
    idle(3u);
    send_byte(ComConf_ComSignal_FdTagTx, 0x69u);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(id));
    for (unsigned i = 0u; i < 3u; ++i) {
        if (i != 0u) {
            /* The first event has MDT. With cyclic MDT off, the last
             * frame follows the two-tick repetition period alone. */
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
            idle(2u);
#else
            idle((i == 1u) ? 2u : 1u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
        }
        tx_ack_check(0u, 0u, 0u);
        expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
        TEST_ASSERT_EQUAL_HEX8(0xABu, frame.Data[1]);
        TEST_ASSERT_EQUAL_HEX8(0x69u, frame.Data[2]);
        TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(id));
    }
    idle(4u);
    tx_ack_check(0u, 1u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignalGroup(id));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_HEX8(0xEu, frame.Data[49]);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stop_errors);
    TEST_ASSERT_EQUAL_UINT16(1u, stopped_handle);
}

/* NT-17. Copy padding without triggering. A change to just the tag
 * (neither the leader nor the first wire byte) starts the sequence. */
static void test_serialized_changes(void)
{
    uint8 page[COM_FD_PAGE_LENGTH] = { 0x12u, 0x34u };
    const Com_SignalGroupIdType id = ComConf_ComSignalGroup_FdPageTx;
    page[4] = 0x5Au;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(id, page));
    idle(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSend(ComConf_ComIPdu_FdPageTx));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &frame.Data[2], sizeof(page));
    page[38] = 0xB8u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(id, page));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &frame.Data[2], sizeof(page));
    tx_ack_check(0u, 0u, 1u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stop_errors);
    TEST_ASSERT_EQUAL_UINT16(2u, stopped_handle);
}

/* NT-18. Compare fixed arrays and raw float bits without treating the
 * remaining repetitions of the replaced DIRECT event as new requests. */
static void test_direct_one_shot(void)
{
    uint8 block[7] = { 0u };
    const Com_SignalIdType id = ComConf_ComSignal_FdBlockTx;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(id, block));
    idle(2u);
    send_byte(ComConf_ComSignal_FdByte, 9u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    block[6] = 0xA3u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(id, block));
    idle(2u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(block, &frame.Data[50], sizeof(block));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(id, block));
    idle(6u);
    tx_ack_check(0u, 1u, 0u);
    const float32 negative_zero = -0.0F;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdSpeedTx, &negative_zero));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdSpeedTx, &negative_zero));
    idle(6u);
    tx_ack_check(0u, 2u, 0u);
}

/* NT-19. A stopped write changes the comparison baseline. A preserving
 * restart keeps it. Initialization restores the configured one-byte tail. */
static void test_change_after_restart(void)
{
    const uint8 value[] = { 0xAAu, 0x10u };
    const Com_SignalIdType id = ComConf_ComSignal_FdStreamTx;
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendDynSignal(id, value, sizeof(value)));
    Com_IpduGroupStart(vehicle, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, value, sizeof(value)));
    idle(3u);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, value, 1u));
    idle(3u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, value, sizeof(value)));
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 3u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(value, &frame.Data[1], sizeof(value));
    idle(1u);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, 3u);
    idle(3u);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_change_in_mixed);
    RUN_TEST(test_one_shot_replaces_event);
    RUN_TEST(test_event_after_one_shot);
    RUN_TEST(test_dynamic_changes);
    RUN_TEST(test_member_selection);
    RUN_TEST(test_serialized_changes);
    RUN_TEST(test_direct_one_shot);
    RUN_TEST(test_change_after_restart);
    RUN_TEST(test_count_limits);
    RUN_TEST(test_group_repetitions);
    RUN_TEST(test_partial_success_timeout);
    RUN_TEST(test_inherited_delay);
    RUN_TEST(test_direct_replacement);
    RUN_TEST(test_mixed_replacement);
    RUN_TEST(test_mixed_overlap);
    RUN_TEST(test_explicit_during_sequence);
    RUN_TEST(test_pending_cycle);
    RUN_TEST(test_replaced_merged_frame);
    RUN_TEST(test_failed_attempts);
    RUN_TEST(test_late_replaced_event);
    RUN_TEST(test_cycle_after_switch);
    RUN_TEST(test_failed_cycle_after_switch);
    RUN_TEST(test_cycle_after_timeout);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_cycle_after_final_success);
    RUN_TEST(test_cycle_completes_sequence);
    RUN_TEST(test_cycle_before_final_success);
    RUN_TEST(test_inline_completes_sequence);
    RUN_TEST(test_late_sequence_result);
    RUN_TEST(test_inline_confirmation);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    RUN_TEST(test_switch_and_stop);
    RUN_TEST(test_callback_replacement);
    return UNITY_END();
}
