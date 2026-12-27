/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_tx_modes.c
 * @brief Exercise mode selection through the classic CAN and CAN FD routes.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_schm.h"
#include "unity.h"

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
static unsigned timeouts;
static Aosar_HostCanFrameType frame;

static void observe_timeout(CbkHandleIdType handle)
{
    (void)handle;
    ++timeouts;
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { observe_timeout,
                                                             observe_timeout };

void setUp(void)
{
    timeouts = 0u;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

/* A zero expected length denotes an idle mailbox on this host. */
static void tick(uint8 length)
{
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    if (length == 0u) {
        TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    } else {
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT8(length, frame.Length);
    }
}

static boolean valid_timing(const Com_TxIPduConfigType *ipdu)
{
    uint32 timeoutTicks = 0u;
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };
    return Com_ValidateTxIPdu(ipdu, assigned, &timeoutTicks);
}

static void test_repetition_parameters(void)
{
    Com_TxIPduConfigType command = Com_TxIPdus[ComConf_ComIPdu_Command];
    Com_TxModeConfigType alternate = { .Mode = COM_DIRECT };
    command.ModeFalse = &alternate;
    command.MinimumDelayTicks = 3u;
    command.ModeTrue.NumberOfRepetitions = 255u;
    TEST_ASSERT_FALSE(valid_timing(&command));
    command.ModeTrue.RepetitionPeriodTicks = 1u;
    /* A tight deadline is a warning, even for 256 required confirmations. */
    TEST_ASSERT_TRUE(valid_timing(&command));
    alternate.RepetitionPeriodTicks = 2u;
    TEST_ASSERT_FALSE(valid_timing(&command));
    alternate.NumberOfRepetitions = 1u;
    TEST_ASSERT_TRUE(valid_timing(&command));
    alternate.Mode = COM_NONE;
    TEST_ASSERT_FALSE(valid_timing(&command));
    alternate.Mode = COM_PERIODIC;
    alternate.PeriodTicks = 2u;
    TEST_ASSERT_FALSE(valid_timing(&command));
}

/* NT-07 covers standalone, dynamic and serialized group update bits. */
static void test_fd_repetitions_exclude_update_bits(void)
{
    const PduIdType ids[] = { ComConf_ComIPdu_FdData,
                              ComConf_ComIPdu_FdStreamTx,
                              ComConf_ComIPdu_FdPageTx };
    const Com_TxModeConfigType repeated = { .Mode = COM_DIRECT,
                                            .RepetitionPeriodTicks = 1u,
                                            .NumberOfRepetitions = 1u };
    for (unsigned i = 0u; i < sizeof(ids) / sizeof(ids[0]); ++i) {
        Com_TxIPduConfigType fd = Com_TxIPdus[ids[i]];
        fd.MinimumDelayTicks = 1u;
        TEST_ASSERT_TRUE(valid_timing(&fd));
        fd.ModeFalse = &repeated;
        TEST_ASSERT_FALSE(valid_timing(&fd));
        fd.ModeFalse = Com_TxIPdus[ids[i]].ModeFalse;
        fd.ModeTrue = repeated;
        TEST_ASSERT_FALSE(valid_timing(&fd));
    }
}

static void test_mixed_requests(void)
{
    const uint8 off = 1u;
    const uint8 on = 2u;
    const uint8 byte = 0xA5u;
    const Com_SignalIdType state = ComConf_ComSignal_CommandState;
    const Com_SignalIdType trigger = ComConf_ComSignal_CommandByte;
    uint8 data[3];
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };

    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(trigger, &byte));
    tick(0u);
    /* NONE still accepts writes and external pulls. */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerTransmit(ComConf_ComIPdu_Command, &pdu));
    TEST_ASSERT_EQUAL_HEX8(byte, data[2]);

    /* PENDING switches to MIXED immediately, regardless of offset. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(state, &on));
    tick(3u);
    TEST_ASSERT_EQUAL_HEX8(on, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(trigger, &off));
    tick(3u);
    tick(0u);
    tick(3u);
    tick(0u);
    tick(0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(trigger, &byte));
    tick(3u);
    TEST_ASSERT_EQUAL_HEX8(byte, frame.Data[2]);
    tick(0u);

    /* A switch to NONE also revokes a pending event. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(trigger, &on));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(state, &off));
    tick(0u);
    tick(0u);
}

static void test_explicit_and_restart(void)
{
    const PduIdType id = ComConf_ComIPdu_Command;
    const uint8 on = 2u;
    const uint8 byte = 0xE7u;
    Com_IpduGroupStart(vehicle, TRUE);
    Com_SwitchIpduTxMode(id, TRUE);
    tick(0u);
    Com_SwitchIpduTxMode(id, TRUE);
    tick(3u);
    /* Even an unfiltered write restores the current selection. */
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &byte));
    tick(0u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal(ComConf_ComSignal_CommandState, &on));
    Com_IpduGroupStart(vehicle, FALSE);
    tick(0u);
    tick(3u);
    TEST_ASSERT_EQUAL_HEX8(byte, frame.Data[2]);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    tick(0u);
    tick(0u);
    tick(0u);
}

static void test_explicit_direct(void)
{
    const PduIdType id = ComConf_ComIPdu_FdData;
    const uint8 byte = 0xA5u;
    Com_SwitchIpduTxMode(id, TRUE);
    tick(0u);
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &byte));
    tick(0u);
    Com_SwitchIpduTxMode(id, TRUE);
    tick(64u);
    TEST_ASSERT_EQUAL_HEX8(byte, frame.Data[63]);
    Com_SwitchIpduTxMode(id, TRUE);
    tick(0u);
}

static void test_silent_mode_cancels_monitoring(void)
{
    const uint8 on = 2u;
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandState, &on));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    Com_SwitchIpduTxMode(ComConf_ComIPdu_Command, FALSE);
    /* Leave the accepted frame unconfirmed beyond the first timeout. */
    for (unsigned i = 0u; i < 6u; ++i) {
        TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    }
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

static void test_shadow_and_signed_condition(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecordTx;
    const Com_SignalIdType mode = ComConf_ComSignal_FdModeTx;
    const Com_SignalIdType trim = ComConf_ComSignal_FdTrim;
    const sint8 negative = -1;
    const sint8 zero = 0;
    const uint8 on = 3u;
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(mode, &on));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &on));
    tick(0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(group));
    tick(64u);
    TEST_ASSERT_EQUAL_HEX8(on, frame.Data[49]);
    TEST_ASSERT_EQUAL_HEX8(on, frame.Data[63]);

    /* The trim filter tests bit 7 of SINT8, above its seven packed bits.
     * It keeps DIRECT selected when the invalid group clears the other TMC. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(trim, &negative));
    tick(0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignalGroup(group));
    tick(64u);
    TEST_ASSERT_EQUAL_HEX8(0x0Eu, frame.Data[49]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(trim, &zero));
    tick(0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(trim, &negative));
    tick(64u);
}

static void test_serialized_periodic(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdPageTx;
    uint8 page[COM_FD_PAGE_LENGTH] = { 0x12u, 0x34u };
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(group, page));
    tick(0u);
    page[1] = 0x35u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(group, page));
    tick(64u);
    page[0] = 0x88u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(group, page));
    tick(0u);
    tick(0u);
    tick(64u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &frame.Data[2], sizeof(page));
    /* Padding changes alone cannot keep the old-value condition true. */
    page[3] = 0xFFu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(group, page));
    tick(0u);
    tick(0u);
    tick(0u);
}

static void test_dynamic_sampling(void)
{
    const Com_SignalIdType id = ComConf_ComSignal_FdStreamTx;
    uint8 bytes[63] = { [62] = 0xBCu };
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, bytes, 0u));
    tick(0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, bytes, sizeof(bytes)));
    tick(64u);
    TEST_ASSERT_EQUAL_HEX8(0xBCu, frame.Data[63]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, bytes, 0u));
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, bytes, 0u));
    tick(0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(id, bytes, 0u));
    tick(1u);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_repetition_parameters);
    RUN_TEST(test_fd_repetitions_exclude_update_bits);
    RUN_TEST(test_mixed_requests);
    RUN_TEST(test_explicit_and_restart);
    RUN_TEST(test_explicit_direct);
    RUN_TEST(test_silent_mode_cancels_monitoring);
    RUN_TEST(test_shadow_and_signed_condition);
    RUN_TEST(test_serialized_periodic);
    RUN_TEST(test_dynamic_sampling);
    return UNITY_END();
}
