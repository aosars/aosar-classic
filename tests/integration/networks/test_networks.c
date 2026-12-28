/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_networks.c
 * @brief Exercise native controller ownership through the serial CAN driver.
 */

#include "Aosar_HostCan.h"
#include "BswM_CanSM.h"
#include "Can.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "CanSM.h"
#include "CanSM_Cfg.h"
#include "CanSM_NetworkConfig.h"
#include "Can_Cfg.h"
#include "Can_GeneralTypes.h"
#include "ComM.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR_CanIf.h"
#include "Rte_ComM_Type.h"
#include "SchM_CanSM.h"
#include "Std_Types.h"
#include "host_det.h"
#include "unity.h"

#include <string.h>

/* Public IDs, state slots, network order and confirmation IDs differ. */
const uint8 CanIf_ControllerIds[CANIF_CONTROLLER_COUNT] = { 0u, 9u };
const uint8 CanIf_HohControllers[CANIF_HRH_COUNT + CANIF_HTH_COUNT] = { 0u, 9u,
                                                                        9u,
                                                                        0u };
const uint32 CanIf_RxPduCount = CANIF_RX_PDU_COUNT;
const CanIf_RxPduConfigType CanIf_RxPdus[CANIF_RX_PDU_COUNT] = {
    { .Hrh = 0u, .CanId = 0x123u, .MinLength = 1u, .LSduRId = 1u },
    { .Hrh = 1u, .CanId = 0x123u, .MinLength = 1u, .LSduRId = 0u }
};
const CanIf_TxPduConfigType CanIf_TxPdus[CANIF_TX_PDU_COUNT] = {
    { .Hth = 2u,
      .CanId = AOSAR_CAN_FD_FLAG | 0x321u,
      .Length = 12u,
      .ConfirmationId = 1u },
    { .Hth = 3u, .CanId = 0x321u, .Length = 8u, .ConfirmationId = 0u }
};

const uint8 CanSM_ControllerIds[CANSM_CONTROLLER_COUNT] = { 9u, 0u };
const CanSM_NetworkConfigType CanSM_NetworkConfigs[CANSM_NETWORK_COUNT] = {
#ifdef TEST_GROUPED
    { .Handle = 7u,
      .ControllerCount = 2u,
      .BorCounterL1ToL2 = 2u,
      .BorTimeL1Ms = 21u,
      .BorTimeL2Ms = 47u,
      .BorTxConfirmationPolling = TRUE }
#else
    { .Handle = 3u,
      .ControllerCount = 1u,
      .BorCounterL1ToL2 = 2u,
      .BorTimeL1Ms = 40u,
      .BorTimeL2Ms = 90u,
      .BorTxConfirmationPolling = TRUE },
    { .Handle = 7u,
      .ControllerCount = 1u,
      .BorCounterL1ToL2 = 2u,
      .BorTimeL1Ms = 21u,
      .BorTimeL2Ms = 47u,
      .BorTimeTxEnsuredMs = 31u }
#endif /* defined(TEST_GROUPED) */
};

static unsigned received[2];
static unsigned confirmed[2];
static unsigned failed[2];
static unsigned faults;
static NetworkHandleType fault_network;
static boolean probe_silent;
static unsigned silent_calls;
static uint8 data[9] = { 0x42u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 0x9Au };

void LSduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_LESS_THAN_UINT32(2u, RxPduId);
    TEST_ASSERT_EQUAL_UINT8(0x42u, PduInfoPtr->SduDataPtr[0]);
    ++received[RxPduId];
}

void LSduR_CanIfTxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    TEST_ASSERT_LESS_THAN_UINT32(2u, TxPduId);
    if (result == E_OK) {
        ++confirmed[TxPduId];
    } else {
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, result);
        ++failed[TxPduId];
    }
}

static Std_ReturnType send_frame(PduIdType id);
static void check_gate(uint8 controller, CanIf_PduModeType expected);

void BswM_CanSM_CurrentState(NetworkHandleType Network,
                             CanSM_BswMCurrentStateType CurrentState)
{
    if (probe_silent && (CurrentState == CANSM_BSWM_SILENT_COMMUNICATION)) {
        /* SWS_CanSM_00434: BswM runs before CanIf closes the gates. */
        ++silent_calls;
        TEST_ASSERT_EQUAL_UINT8(CanSM_NetworkConfigs[0].Handle, Network);
        check_gate(9u, CANIF_ONLINE);
        check_gate(0u, CANIF_ONLINE);
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, send_frame(0u));
#ifdef TEST_GROUPED
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, send_frame(1u));
#else
        TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
#endif /* defined(TEST_GROUPED) */
    }
    if (CurrentState == CANSM_BSWM_BUS_OFF) {
        fault_network = Network;
        ++faults;
    }
}

static void check_mode(NetworkHandleType network, ComM_ModeType expected)
{
    ComM_ModeType actual;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_GetCurrentComMode(network, &actual));
    TEST_ASSERT_EQUAL_UINT8(expected, actual);
}

void ComM_CanSM_ModeIndication(NetworkHandleType Channel, ComM_ModeType ComMode)
{
    check_mode(Channel, ComMode);
    if (probe_silent && (ComMode == COMM_SILENT_COMMUNICATION)) {
        /* SWS_CanSM_00541, SWS_CanSM_00538: the gates are now closed. */
        TEST_ASSERT_EQUAL_UINT(1u, silent_calls);
        TEST_ASSERT_EQUAL_UINT8(CanSM_NetworkConfigs[0].Handle, Channel);
        check_gate(9u, CANIF_TX_OFFLINE);
#ifdef TEST_GROUPED
        check_gate(0u, CANIF_TX_OFFLINE);
#else
        check_gate(0u, CANIF_ONLINE);
#endif /* defined(TEST_GROUPED) */
        ++silent_calls;
    }
}

static void request_all(ComM_ModeType mode)
{
    for (uint32 i = 0u; i < CANSM_NETWORK_COUNT; ++i) {
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, CanSM_RequestComMode(CanSM_NetworkConfigs[i].Handle, mode));
    }
    CanSM_MainFunction();
    for (uint32 i = 0u; i < CANSM_NETWORK_COUNT; ++i) {
        check_mode(CanSM_NetworkConfigs[i].Handle, mode);
    }
}

void setUp(void)
{
    (void)memset(received, 0, sizeof(received));
    (void)memset(confirmed, 0, sizeof(confirmed));
    (void)memset(failed, 0, sizeof(failed));
    faults = 0u;
    probe_silent = FALSE;
    silent_calls = 0u;
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    CanSM_Init(NULL_PTR);
    CanSM_MainFunction();
    request_all(COMM_FULL_COMMUNICATION);
}

void tearDown(void)
{
    request_all(COMM_NO_COMMUNICATION);
    CanSM_DeInit();
    CanIf_DeInit();
    Can_DeInit();
}

static void receive(uint8 controller, Can_HwHandleType hrh)
{
    const Can_HwType mailbox = { 0x123u, hrh, controller };
    const PduInfoType pdu = { data, NULL_PTR, 1u };
    CanIf_RxIndication(&mailbox, &pdu);
}

static Std_ReturnType send_frame(PduIdType id)
{
    const PduInfoType pdu = { data, NULL_PTR, (id == 0u) ? 9u : 8u };
    return CanIf_Transmit(id, &pdu);
}

static void check_gate(uint8 controller, CanIf_PduModeType expected)
{
    CanIf_PduModeType actual;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_GetPduMode(controller, &actual));
    TEST_ASSERT_EQUAL_INT(expected, actual);
}

static void test_owner(void)
{
    receive(0u, 0u);
    receive(9u, 1u);
#if (CANIF_DEV_ERROR_DETECT) == STD_OFF
    receive(0u, 1u);
    receive(9u, 0u);
    receive(1u, 1u);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_SetBaudrate(1u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_SetPduMode(1u, CANIF_OFFLINE));
#endif /* (CANIF_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT(1u, received[0]);
    TEST_ASSERT_EQUAL_UINT(1u, received[1]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(9u, CANIF_OFFLINE));
    receive(0u, 0u);
    receive(9u, 1u);
    TEST_ASSERT_EQUAL_UINT(1u, received[0]);
    TEST_ASSERT_EQUAL_UINT(2u, received[1]);
    check_gate(0u, CANIF_ONLINE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(9u, CANIF_ONLINE));
}

static void test_mailboxes(void)
{
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetBaudrate(9u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_FALSE(Aosar_HostCanCompleteController(1u, &frame));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT16(1u, frame.SwPduHandle);
    TEST_ASSERT_EQUAL_UINT16(0u, frame.BaudRateConfigID);
    TEST_ASSERT_EQUAL_HEX32(0x321u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Length);
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[0]);
    TEST_ASSERT_EQUAL_UINT(0u, confirmed[1]);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_RX_NOTIFICATION,
                          CanIf_GetTxConfirmationState(0u));
    TEST_ASSERT_EQUAL_INT(CANIF_NO_NOTIFICATION,
                          CanIf_GetTxConfirmationState(9u));
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT16(0u, frame.SwPduHandle);
    TEST_ASSERT_EQUAL_UINT16(1u, frame.BaudRateConfigID);
    TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x321u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(12u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, frame.Data, 9u);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &frame.Data[9], 3u);
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[1]);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(9u, CANIF_TX_OFFLINE_ACTIVE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_FALSE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT(2u, confirmed[1]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(9u, CANIF_ONLINE));
}

static void test_bus_off(void)
{
    Aosar_HostCanFrameType frame;
    const NetworkHandleType affected = CanSM_NetworkConfigs[0].Handle;
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(9u));
    TEST_ASSERT_EQUAL_UINT(1u, failed[1]);
    TEST_ASSERT_EQUAL_UINT(0u, failed[0]);
    TEST_ASSERT_FALSE(Aosar_HostCanCompleteController(9u, &frame));
    CanIf_TxConfirmation(0u);
    TEST_ASSERT_EQUAL_UINT(0u, confirmed[1]);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, faults);
    TEST_ASSERT_EQUAL_UINT8(affected, fault_network);
    check_mode(affected, COMM_SILENT_COMMUNICATION);
    check_gate(9u, CANIF_TX_OFFLINE);
#ifdef TEST_GROUPED
    const unsigned ticks = 3u;
    TEST_ASSERT_EQUAL_UINT(1u, failed[0]);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    check_gate(0u, CANIF_TX_OFFLINE);
#else
    const unsigned ticks = 4u;
    check_mode(7u, COMM_FULL_COMMUNICATION);
    check_gate(0u, CANIF_ONLINE);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[0]);
    TEST_ASSERT_EQUAL_UINT(0u, failed[0]);
#endif /* defined(TEST_GROUPED) */
    for (unsigned i = 1u; i < ticks; ++i) {
        CanSM_MainFunction();
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, send_frame(0u));
        check_mode(affected, COMM_SILENT_COMMUNICATION);
    }
    CanSM_MainFunction();
    check_mode(affected, COMM_FULL_COMMUNICATION);
    check_gate(0u, CANIF_ONLINE);
    check_gate(9u, CANIF_ONLINE);
    TEST_ASSERT_EQUAL_INT(CANIF_NO_NOTIFICATION,
                          CanIf_GetTxConfirmationState(9u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[1]);
    TEST_ASSERT_EQUAL_UINT(1u, failed[1]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    CanSM_MainFunction();
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(9u));
    TEST_ASSERT_EQUAL_INT(CANIF_NO_NOTIFICATION,
                          CanIf_GetTxConfirmationState(9u));
    TEST_ASSERT_EQUAL_INT(CANIF_TX_RX_NOTIFICATION,
                          CanIf_GetTxConfirmationState(0u));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, faults);
    TEST_ASSERT_EQUAL_UINT8(affected, fault_network);
#ifdef TEST_GROUPED
    TEST_ASSERT_EQUAL_INT(CANIF_NO_NOTIFICATION,
                          CanIf_GetTxConfirmationState(0u));
#else
    TEST_ASSERT_EQUAL_INT(CANIF_TX_RX_NOTIFICATION,
                          CanIf_GetTxConfirmationState(0u));
#endif /* defined(TEST_GROUPED) */
    for (unsigned i = 0u; i < ticks; ++i) {
        CanSM_MainFunction();
    }
    check_mode(affected, COMM_FULL_COMMUNICATION);
}

/* A queued baud change is visible only after the network leaves
 * BUS_OFF_CHECK. One member's success is insufficient for a group. */
static void test_polling(void)
{
    Aosar_HostCanFrameType frame;
    const NetworkHandleType network = CanSM_NetworkConfigs[0].Handle;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetBaudrate(network, 1u));
#ifdef TEST_GROUPED
    /* Confirm the first controller in network order before its peer. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    CanSM_MainFunction();
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
#else
    /* An unrelated network cannot release this network's baud change. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    CanSM_MainFunction();
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
#endif /* defined(TEST_GROUPED) */
    TEST_ASSERT_EQUAL_UINT16(0u, frame.BaudRateConfigID);
    CanSM_MainFunction();
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT16(1u, frame.BaudRateConfigID);
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
#ifdef TEST_GROUPED
    TEST_ASSERT_EQUAL_UINT16(1u, frame.BaudRateConfigID);
#else
    TEST_ASSERT_EQUAL_UINT16(0u, frame.BaudRateConfigID);
#endif /* defined(TEST_GROUPED) */
}

static void test_cancel_drain(void)
{
    const NetworkHandleType affected = CanSM_NetworkConfigs[0].Handle;
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanSM_RequestComMode(affected, COMM_SILENT_COMMUNICATION));
    CanSM_MainFunction();
#ifdef TEST_GROUPED
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, send_frame(1u));
#else
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
#endif /* defined(TEST_GROUPED) */
    request_all(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT(2u, confirmed[1]);
}

/* Fault on the second controller in CanSM order during a voluntary drain.
 * The three-tick recovery budget survives the replacement Full request. */
static void test_fault_during_drain(void)
{
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanSM_RequestComMode(7u, COMM_SILENT_COMMUNICATION));
    CanSM_MainFunction();
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(0u));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, faults);
    TEST_ASSERT_EQUAL_UINT8(7u, fault_network);
    check_mode(7u, COMM_SILENT_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(1u, failed[0]);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
#ifdef TEST_GROUPED
    TEST_ASSERT_EQUAL_UINT(1u, failed[1]);
    TEST_ASSERT_FALSE(Aosar_HostCanCompleteController(9u, &frame));
#else
    check_mode(3u, COMM_FULL_COMMUNICATION);
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[1]);
    TEST_ASSERT_EQUAL_UINT(0u, failed[1]);
#endif /* defined(TEST_GROUPED) */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(7u, COMM_FULL_COMMUNICATION));
    for (unsigned i = 0u; i < 2u; ++i) {
        CanSM_MainFunction();
        check_mode(7u, COMM_SILENT_COMMUNICATION);
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, send_frame(1u));
    }
    CanSM_MainFunction();
    check_mode(7u, COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[0]);
}

static void test_silent_callback(void)
{
    Aosar_HostCanFrameType frame;
    const NetworkHandleType network = CanSM_NetworkConfigs[0].Handle;
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanSM_RequestComMode(network, COMM_SILENT_COMMUNICATION));
    probe_silent = TRUE;
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, silent_calls);
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    CanSM_MainFunction();
    probe_silent = FALSE;
    TEST_ASSERT_EQUAL_UINT(2u, silent_calls);
    check_mode(network, COMM_SILENT_COMMUNICATION);
    TEST_ASSERT_FALSE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[1]);
    TEST_ASSERT_EQUAL_UINT(0u, failed[1]);
#ifdef TEST_GROUPED
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(0u, confirmed[0]);
#else
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[0]);
#endif /* defined(TEST_GROUPED) */
    TEST_ASSERT_EQUAL_UINT(0u, failed[0]);
    request_all(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT(2u, confirmed[1]);
}

static void test_drain(void)
{
    Aosar_HostCanFrameType frame;
    const NetworkHandleType affected = CanSM_NetworkConfigs[0].Handle;
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanSM_RequestComMode(affected, COMM_SILENT_COMMUNICATION));
    CanSM_MainFunction();
    check_mode(affected, COMM_FULL_COMMUNICATION);
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[1]);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, send_frame(0u));
    CanSM_MainFunction();
#ifdef TEST_GROUPED
    check_mode(affected, COMM_FULL_COMMUNICATION);
    /* An empty mailbox must stay blocked while its peer is draining. */
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, send_frame(0u));
#else
    check_mode(affected, COMM_SILENT_COMMUNICATION);
    check_mode(7u, COMM_FULL_COMMUNICATION);
#endif /* defined(TEST_GROUPED) */
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmed[0]);
    CanSM_MainFunction();
    check_mode(affected, COMM_SILENT_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanSM_RequestComMode(affected, COMM_NO_COMMUNICATION));
    CanSM_MainFunction();
    check_gate(9u, CANIF_OFFLINE);
#ifndef TEST_GROUPED
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(1u));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(2u, confirmed[0]);
#endif /* !defined(TEST_GROUPED) */
    request_all(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, send_frame(0u));
    TEST_ASSERT_TRUE(Aosar_HostCanCompleteController(9u, &frame));
}

int main(int argc, char **argv)
{
    if (argc == 2) {
        static const Det_HookType hooks[] = { &host_det_print };
        static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        Det_Init(&config);
        Det_Start();
        setUp();
        if (strcmp(argv[1], "rate") == 0) {
            /* With DET enabled no result should reach the caller. */
            if (CanIf_SetBaudrate(1u, 1u) == E_OK) {
                return 2;
            }
        } else if (strcmp(argv[1], "owner") == 0) {
            receive(0u, 1u);
        } else if (strcmp(argv[1], "unknown") == 0) {
            receive(1u, 1u);
        } else {
            /* An unknown case must never satisfy the expected Det stop. */
        }
        return 1;
    }
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_owner);
    RUN_TEST(test_mailboxes);
    RUN_TEST(test_bus_off);
    RUN_TEST(test_polling);
    RUN_TEST(test_drain);
    RUN_TEST(test_cancel_drain);
    RUN_TEST(test_silent_callback);
    RUN_TEST(test_fault_during_drain);
    return UNITY_END();
}
