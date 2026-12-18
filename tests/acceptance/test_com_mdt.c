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

static void timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_HEX16(0x412u, handle);
    ++timeouts;
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { timeout, timeout };

void setUp(void)
{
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_confirmation_and_latest_image);
    RUN_TEST(test_late_confirmation);
    RUN_TEST(test_cyclic_phase);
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
