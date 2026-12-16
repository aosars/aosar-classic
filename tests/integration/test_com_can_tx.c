/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_can_tx.c
 * @brief Drive DIRECT signal updates through the complete host CAN stack.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "unity.h"

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };

void setUp(void)
{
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
}

static void trigger_command(uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &value));
}

static void test_initial_values_and_unchanged_trigger(void)
{
    const uint8 expected[] = { 0x01u, 0x00u, 0x7Eu };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    trigger_command(0x7Eu);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT16(CanIfConf_CanIfTxPduCfg_Command,
                             frame.SwPduHandle);
    TEST_ASSERT_EQUAL_UINT8(sizeof(expected), frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, frame.Data, sizeof(expected));
}

static void test_pending_fields_share_the_latest_triggered_image(void)
{
    const uint8 expected[] = { 0xA5u, 0x3Cu, 0x7Eu };
    const uint8 state = 5u;
    uint16 value = 0xFFFu;
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandState, &state));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));

    trigger_command(0x55u);
    trigger_command(0x7Eu);
    value = 0x3CAu;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandValue, &value));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    trigger_command(0x99u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, frame.Data, sizeof(expected));

    /* Confirmation of the old frame must not clear a fresh request. */
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x99u, frame.Data[2]);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

static void test_busy_and_bus_off_do_not_rearm_direct_mode(void)
{
    Aosar_HostCanFrameType frame;

    trigger_command(1u);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    trigger_command(2u);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(1u, frame.Data[2]);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));

    trigger_command(3u);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    trigger_command(4u);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(4u, frame.Data[2]);
}

static void test_reception_during_tx_offline_and_pending_write(void)
{
    uint8 data[4] = { 0x5Au };
    const host_can_frame status = { { 0x123u, 0u, CANIF_CONTROLLER_ID },
                                    HOST_CAN_STANDARD_DATA,
                                    4u,
                                    data,
                                    sizeof(data) };
    Aosar_HostCanFrameType frame;
    uint16 value = 0u;

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    TEST_ASSERT_TRUE(host_rx_resume());
    trigger_command(0x11u);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_TRUE(host_rx_inject(&status));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            host_rx_read(ComConf_ComSignal_StatusByte, &value));
    TEST_ASSERT_EQUAL_HEX16(0x5Au, value);

    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_TRUE(host_rx_resume());
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    trigger_command(0x22u);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    data[0] = 0xA5u;
    TEST_ASSERT_TRUE(host_rx_inject(&status));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            host_rx_read(ComConf_ComSignal_StatusByte, &value));
    TEST_ASSERT_EQUAL_HEX16(0xA5u, value);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x22u, frame.Data[2]);
}

#ifdef ComConf_ComSignal_LimitValue
static void test_big_endian_limit(void)
{
    const uint16 limit = 0x1234u;
    const uint8 expected[] = { 0x12u, 0x34u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_LimitValue, &limit));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x322u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(sizeof(expected), frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, frame.Data, sizeof(expected));
}
#endif /* defined(ComConf_ComSignal_LimitValue) */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_initial_values_and_unchanged_trigger);
    RUN_TEST(test_pending_fields_share_the_latest_triggered_image);
    RUN_TEST(test_busy_and_bus_off_do_not_rearm_direct_mode);
    RUN_TEST(test_reception_during_tx_offline_and_pending_write);
#ifdef ComConf_ComSignal_LimitValue
    RUN_TEST(test_big_endian_limit);
#endif /* defined(ComConf_ComSignal_LimitValue) */
    return UNITY_END();
}
