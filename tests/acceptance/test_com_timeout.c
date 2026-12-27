/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_timeout.c
 * @brief Verify TX-08 through the host mailbox and Com user notifications.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Com.h"
#include "Com_Cfg.h"
#ifdef ComConf_ComSignal_FdByte
#include "Can_GeneralTypes.h"
#endif /* defined(ComConf_ComSignal_FdByte) */
#include "ComStack_Types.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_schm.h"
#include "unity.h"

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static unsigned state_timeouts;
static unsigned byte_timeouts;
static unsigned other_timeouts;
static enum { NO_TRIGGER, SAME_IPDU, OTHER_IPDU } retrigger;

static void request_command(uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &value));
}

static void request_other(void)
{
#ifdef ComConf_ComSignal_FdByte
    const uint8 value = 0xA5u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &value));
#else
    const uint16 value = 0x1234u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_LimitValue, &value));
#endif /* defined(ComConf_ComSignal_FdByte) */
}

static void check_other_frame(const Aosar_HostCanFrameType *frame)
{
#ifdef ComConf_ComSignal_FdByte
    TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x422u, frame->CanId);
    TEST_ASSERT_EQUAL_UINT8(64u, frame->Length);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, frame->Data[63]);
#else
    TEST_ASSERT_EQUAL_HEX32(0x322u, frame->CanId);
    TEST_ASSERT_EQUAL_UINT8(2u, frame->Length);
    TEST_ASSERT_EQUAL_HEX8(0x12u, frame->Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x34u, frame->Data[1]);
#endif /* defined(ComConf_ComSignal_FdByte) */
}

static void command_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    if (handle == 0u) {
        ++state_timeouts;
    } else {
        TEST_ASSERT_EQUAL_HEX16(0xFFFFu, handle);
        ++byte_timeouts;
        if (retrigger == SAME_IPDU) {
            Aosar_HostCanFrameType frame;

            TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
            TEST_ASSERT_FALSE(host_rx_resume());
            TEST_ASSERT_FALSE(host_comm_teardown());
            TEST_ASSERT_FALSE(host_comm_tick(Com_MainFunctionTx_Host));
            request_command(0x33u);
        } else if (retrigger == OTHER_IPDU) {
            uint8 data[4] = { 0x5Au };
            const host_can_frame rx = { { 0x123u, 0u, CANIF_CONTROLLER_ID },
                                        HOST_CAN_STANDARD_DATA,
                                        4u,
                                        data,
                                        sizeof(data) };

            /* Ingress is open. Only the active tick blocks this injection. */
            TEST_ASSERT_FALSE(host_rx_inject(&rx));
            TEST_ASSERT_FALSE(host_comm_bus_off());
            request_other();
        }
    }
}

static void other_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_HEX16(0x412u, handle);
    ++other_timeouts;
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { command_timeout,
                                                             other_timeout };

void setUp(void)
{
    state_timeouts = 0u;
    byte_timeouts = 0u;
    other_timeouts = 0u;
    retrigger = NO_TRIGGER;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    TEST_ASSERT_TRUE(host_comm_start());
#ifdef ComConf_ComIPduGroup_VehicleTx
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
#endif /* defined(ComConf_ComIPduGroup_VehicleTx) */
    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

static void advance(unsigned ticks, unsigned commands, unsigned others)
{
    for (unsigned i = 0u; i < ticks; ++i) {
        TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    }
    TEST_ASSERT_EQUAL_UINT(commands, state_timeouts);
    TEST_ASSERT_EQUAL_UINT(commands, byte_timeouts);
    TEST_ASSERT_EQUAL_UINT(others, other_timeouts);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
static void test_simulated_confirmations_stop_both_deadlines(void)
{
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    request_command(1u);
    request_other();
    advance(7u, 0u, 0u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

static void test_rejection_and_reactivation(void)
{
    const uint8 value = 2u;
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandState, &value));
    advance(6u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    request_command(1u);
    advance(5u, 0u, 0u); /* T0 through T4 */
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    request_command(2u);
    advance(1u, 1u, 0u); /* T5 expires before the second submission. */
    advance(2u, 1u, 0u);
    advance(1u, 2u, 0u);
    advance(6u, 2u, 0u);

    request_command(3u);
    advance(2u, 2u, 0u);
    Com_DeInit();
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    Com_Init(NULL_PTR);
#ifdef ComConf_ComIPduGroup_VehicleTx
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
#endif /* defined(ComConf_ComIPduGroup_VehicleTx) */
    request_command(4u);
    advance(5u, 2u, 0u);
    advance(1u, 3u, 0u);
}

static void test_success_then_failed_confirmation(void)
{
    Aosar_HostCanFrameType frame;

    request_command(1u);
    advance(5u, 0u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    advance(5u, 0u, 0u);
    request_command(2u);
    /* Fail at T1 so restarting on recovery would miss the T3 deadline. */
    advance(2u, 0u, 0u);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    advance(1u, 0u, 0u);
    advance(1u, 1u, 0u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

/* SWS_Com_00445. Command's PENDING signal and FdData's shadow group
 * have the shortest interval, independently of the triggering write. */
static void test_shortest_tx_window(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    request_command(1u);
    request_other();
    advance(5u, 0u, 0u);
    advance(1u, 1u, 1u);
    request_command(2u);
    request_other();
    advance(3u, 1u, 1u);
    advance(1u, 2u, 2u);
#ifdef ComConf_ComIPduGroup_VehicleTx
    /* A preserving restart reopens the first window, then reuses the
     * same group minimum even if only FdByte triggered the request. */
    Com_IpduGroupStop(ComConf_ComIPduGroup_VehicleTx);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, FALSE);
    request_other();
    advance(5u, 2u, 2u);
    advance(1u, 2u, 3u);
    request_other();
    advance(3u, 2u, 3u);
    advance(1u, 2u, 4u);
#endif /* defined(ComConf_ComIPduGroup_VehicleTx) */
}

static void test_shared_mailbox_and_late_success(void)
{
    Aosar_HostCanFrameType frame;

    request_other();
    advance(1u, 0u, 0u); /* T0 occupies the mailbox. */
    request_command(1u);
    advance(2u, 0u, 0u);
    request_command(2u);
    advance(2u, 0u, 0u);
    advance(1u, 0u, 1u); /* T5 */
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    check_other_frame(&frame);
    advance(1u, 1u, 1u); /* T6, independent of the other confirmation. */
    advance(5u, 1u, 1u);
}

static void test_old_success_stops_new_timer(void)
{
    Aosar_HostCanFrameType frame;

    request_command(1u);
    advance(5u, 0u, 0u);
    request_command(2u);
    advance(1u, 1u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(1u, frame.Data[2]);
    advance(4u, 1u, 0u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

/* The callback updates the selected frame before dispatch. Its newly
 * triggered request remains due on the following tick. */
static void test_callback_updates_data_and_defers_request(void)
{
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    request_command(0x11u);
    advance(5u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    retrigger = SAME_IPDU;
    request_command(0x22u);
    advance(1u, 1u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x33u, frame.Data[2]);
    advance(1u, 1u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x33u, frame.Data[2]);
}

static void test_callback_defers_the_other_ipdu(void)
{
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    request_command(0x11u);
    advance(5u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_TRUE(host_rx_resume());
    retrigger = OTHER_IPDU;
    advance(1u, 1u, 0u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    advance(1u, 1u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    check_other_frame(&frame);
    advance(5u, 1u, 0u);
}

int main(void)
{
    UNITY_BEGIN();
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_simulated_confirmations_stop_both_deadlines);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    RUN_TEST(test_rejection_and_reactivation);
    RUN_TEST(test_success_then_failed_confirmation);
    RUN_TEST(test_shortest_tx_window);
    RUN_TEST(test_shared_mailbox_and_late_success);
    RUN_TEST(test_old_success_stops_new_timer);
    RUN_TEST(test_callback_updates_data_and_defers_request);
    RUN_TEST(test_callback_defers_the_other_ipdu);
    return UNITY_END();
}
