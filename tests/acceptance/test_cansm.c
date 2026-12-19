/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_cansm.c
 * @brief Exercise modes, wakeup and recovery on host CAN and CAN FD.
 */

#include "Aosar_HostCan.h"
#include "BswM_CanSM.h"
#include "Can.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanSM.h"
#include "CanSM_CanIf.h"
#include "CanSM_Cfg.h"
#if (CANSM_SET_BAUDRATE_API) == STD_ON
#include "Can_Cfg.h"
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "ComM.h"
#include "ComStack_Types.h"
#include "Com_Cfg.h"
#include "Det.h"
#include "LSduR.h"
#include "PduR.h"
#include "Rte_ComM_Type.h"
#include "SchM_CanSM.h"
#include "Std_Types.h"
#include "unity.h"

#ifdef CanIfConf_CanIfTxPduCfg_BodyNm
#include "CanNm.h"
#include "Nm.h"
#include "Nm_Cfg.h"
#include "OsekNm.h"
#include "SchM_CanNm.h"
#include "SchM_OsekNm.h"
#endif /* defined(CanIfConf_CanIfTxPduCfg_BodyNm) */

#ifdef CanIfConf_CanIfTxPduCfg_FdData
#define TEST_TX_ID     CanIfConf_CanIfTxPduCfg_FdData
#define TEST_TX_LENGTH 64u
#else
#define TEST_TX_ID     CanIfConf_CanIfTxPduCfg_Command
#define TEST_TX_LENGTH 3u
#endif /* defined(CanIfConf_CanIfTxPduCfg_FdData) */

/* Each trace is reset at the next request. Sample the PDU gate inside
 * callbacks so reversed actions cannot pass on the final state alone. */
static unsigned notifications;
static boolean recovering;
static CanIf_PduModeType full_mode;
#if (CANSM_SET_BAUDRATE_API) == STD_ON
static unsigned baud_events;
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */

static void check_channel(Can_ControllerStateType controller,
                          CanIf_PduModeType pdu)
{
    Can_ControllerStateType actual;
    CanIf_PduModeType gate;

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanIf_GetControllerMode(CANIF_CONTROLLER_ID, &actual));
    TEST_ASSERT_EQUAL_INT(controller, actual);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_GetPduMode(CANIF_CONTROLLER_ID, &gate));
    TEST_ASSERT_EQUAL_INT(pdu, gate);
}

static ComM_ModeType current(void)
{
    ComM_ModeType mode;

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanSM_GetCurrentComMode(CANSM_NETWORK_HANDLE, &mode));
    return mode;
}

void BswM_CanSM_CurrentState(NetworkHandleType Network,
                             CanSM_BswMCurrentStateType CurrentState)
{
    TEST_ASSERT_EQUAL_UINT8(CANSM_NETWORK_HANDLE, Network);
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    if (CurrentState == CANSM_BSWM_CHANGE_BAUDRATE) {
        TEST_ASSERT_EQUAL_UINT(0u, notifications);
        TEST_ASSERT_EQUAL_UINT(0u, baud_events);
        check_channel(CAN_CS_STARTED, full_mode);
        ++baud_events;
        return;
    }
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    if (recovering) {
        if (notifications == 0u) {
            TEST_ASSERT_EQUAL_INT(CANSM_BSWM_BUS_OFF, CurrentState);
            check_channel(CAN_CS_STOPPED, CANIF_TX_OFFLINE);
        } else {
            TEST_ASSERT_EQUAL_UINT(2u, notifications);
            TEST_ASSERT_EQUAL_INT(CANSM_BSWM_FULL_COMMUNICATION, CurrentState);
            check_channel(CAN_CS_STARTED, full_mode);
        }
    } else if (CurrentState == CANSM_BSWM_FULL_COMMUNICATION) {
        TEST_ASSERT_EQUAL_UINT(1u, notifications);
        check_channel(CAN_CS_STARTED, full_mode);
    } else {
        TEST_ASSERT_EQUAL_UINT(0u, notifications);
        if (CurrentState == CANSM_BSWM_SILENT_COMMUNICATION) {
            check_channel(CAN_CS_STARTED, current() == COMM_SILENT_COMMUNICATION
                                              ? CANIF_TX_OFFLINE
                                              : full_mode);
        } else {
            TEST_ASSERT_EQUAL_INT(CANSM_BSWM_NO_COMMUNICATION, CurrentState);
        }
    }
    ++notifications;
}

void ComM_CanSM_ModeIndication(NetworkHandleType Channel, ComM_ModeType ComMode)
{
    TEST_ASSERT_EQUAL_UINT8(CANSM_NETWORK_HANDLE, Channel);
    TEST_ASSERT_EQUAL_UINT8(ComMode, current());
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    if (ComMode == COMM_NO_COMMUNICATION && notifications == 0u) {
        TEST_ASSERT_EQUAL_UINT(1u, baud_events);
        check_channel(CAN_CS_STOPPED, CANIF_TX_OFFLINE);
        ++baud_events;
        return;
    }
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    if (recovering) {
        if (notifications == 1u) {
            TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, ComMode);
            check_channel(CAN_CS_STOPPED, CANIF_TX_OFFLINE);
        } else {
            TEST_ASSERT_EQUAL_UINT(3u, notifications);
            TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, ComMode);
            check_channel(CAN_CS_STARTED, full_mode);
        }
        ++notifications;
        return;
    }
    TEST_ASSERT_EQUAL_UINT(ComMode == COMM_FULL_COMMUNICATION ? 0u : 1u,
                           notifications);
    if (ComMode == COMM_NO_COMMUNICATION) {
        check_channel(CAN_CS_SLEEP, CANIF_OFFLINE);
    } else {
        check_channel(CAN_CS_STARTED, ComMode == COMM_FULL_COMMUNICATION
                                          ? full_mode
                                          : CANIF_TX_OFFLINE);
    }
    ++notifications;
}

void setUp(void)
{
    recovering = FALSE;
    full_mode = CANIF_ONLINE;
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    baud_events = 0u;
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    notifications = 0u;
    Com_Init(NULL_PTR);
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    CanSM_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK,
        CanSM_RequestComMode(CANSM_NETWORK_HANDLE, COMM_FULL_COMMUNICATION));
    TEST_ASSERT_EQUAL_UINT(0u, notifications);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, notifications);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, current());
    check_channel(CAN_CS_SLEEP, CANIF_OFFLINE);
}

void tearDown(void)
{
    CanSM_DeInit();
#if (CANSM_DEV_ERROR_DETECT) == STD_OFF
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanSM_SetBaudrate(CANSM_NETWORK_HANDLE, 0u));
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanSM_SetEcuPassive(TRUE));
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    ComM_ModeType mode = COMM_FULL_COMMUNICATION;
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, CanSM_GetCurrentComMode(CANSM_NETWORK_HANDLE, &mode));
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, mode);
#endif /* (CANSM_DEV_ERROR_DETECT) == STD_OFF */
    CanIf_DeInit();
    Can_DeInit();
    Com_DeInit();
}

static void change_to(ComM_ModeType mode)
{
    const ComM_ModeType before = current();
    recovering = FALSE;
    notifications = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(CANSM_NETWORK_HANDLE, mode));
    TEST_ASSERT_EQUAL_UINT8(before, current());
    TEST_ASSERT_EQUAL_UINT(0u, notifications);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(mode, current());
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
}

static void test_full_silent_and_shutdown(void)
{
    uint8 data[64] = { 0x5Au };
    const Can_HwType mailbox = { 0x123u, 0u, CANIF_CONTROLLER_ID };
    const PduInfoType rx = { data, NULL_PTR, 4u };
    const PduInfoType tx = { data, NULL_PTR, TEST_TX_LENGTH };
    Aosar_HostCanFrameType frame;
    uint8 value = 0u;

    change_to(COMM_FULL_COMMUNICATION);
#if (CANSM_DEV_ERROR_DETECT) == STD_OFF
    CanSM_DeInit();
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, current());
#endif /* (CANSM_DEV_ERROR_DETECT) == STD_OFF */
    change_to(COMM_SILENT_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    CanIf_RxIndication(&mailbox, &rx);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_StatusByte, &value));
    TEST_ASSERT_EQUAL_HEX8(data[0], value);

    change_to(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(tx.SduLength, frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, frame.Data, frame.Length);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    change_to(COMM_NO_COMMUNICATION);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    change_to(COMM_FULL_COMMUNICATION);
    change_to(COMM_SILENT_COMMUNICATION);
    change_to(COMM_NO_COMMUNICATION);
}

static void test_wakeup_from_no(void)
{
    uint8 bytes[TEST_TX_LENGTH] = { 0x5Au };
    const PduInfoType tx = { bytes, NULL_PTR, sizeof(bytes) };
    Aosar_HostCanFrameType frame;
    uint8 status = 0u;
    uint8 data[4] = { 0xA5u };
    const Can_HwType mailbox = { 0x123u, 0u, CANIF_CONTROLLER_ID };
    const PduInfoType rx = { data, NULL_PTR, sizeof(data) };

    /* An EcuM abort without a ComM request must not fabricate a No. */
    notifications = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_StartWakeupSource(CANSM_NETWORK_HANDLE));
    check_channel(CAN_CS_SLEEP, CANIF_OFFLINE);
    CanSM_MainFunction();
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_StopWakeupSource(CANSM_NETWORK_HANDLE));
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
    CanSM_MainFunction();
    check_channel(CAN_CS_SLEEP, CANIF_OFFLINE);
    TEST_ASSERT_EQUAL_UINT(0u, notifications);

    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_StartWakeupSource(CANSM_NETWORK_HANDLE));
    CanSM_MainFunction();
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(CANIF_CONTROLLER_ID));
    check_channel(CAN_CS_STOPPED, CANIF_TX_OFFLINE);
    CanSM_MainFunction();
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
    CanIf_RxIndication(&mailbox, &rx);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_StatusByte, &status));
    TEST_ASSERT_EQUAL_HEX8(data[0], status);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, current());
    TEST_ASSERT_EQUAL_UINT(0u, notifications);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));

    change_to(COMM_FULL_COMMUNICATION);
    /* Valid triggers outside their source states must not linger. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_StopWakeupSource(CANSM_NETWORK_HANDLE));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_StartWakeupSource(CANSM_NETWORK_HANDLE));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(sizeof(bytes), frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, frame.Data, frame.Length);
    change_to(COMM_NO_COMMUNICATION);
    check_channel(CAN_CS_SLEEP, CANIF_OFFLINE);
}

static void test_wakeup_during_initial_shutdown(void)
{
    CanSM_DeInit();
#if (CANSM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanSM_StartWakeupSource(CANSM_NETWORK_HANDLE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanSM_StopWakeupSource(CANSM_NETWORK_HANDLE));
#endif /* (CANSM_DEV_ERROR_DETECT) == STD_OFF */
    CanSM_Init(NULL_PTR);
    notifications = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_StartWakeupSource(CANSM_NETWORK_HANDLE));
    CanSM_MainFunction();
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK,
        CanSM_RequestComMode(CANSM_NETWORK_HANDLE, COMM_FULL_COMMUNICATION));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_StopWakeupSource(CANSM_NETWORK_HANDLE));
    CanSM_MainFunction();
    check_channel(CAN_CS_SLEEP, CANIF_OFFLINE);
    TEST_ASSERT_EQUAL_UINT(1u, notifications);
}

static void test_tx_timeout_without_bus_off(void)
{
    uint8 bytes[TEST_TX_LENGTH] = { 0xB1u };
    const PduInfoType tx = { bytes, NULL_PTR, sizeof(bytes) };
    Aosar_HostCanFrameType frame;

    change_to(COMM_FULL_COMMUNICATION);
    /* Qualify both the polled and the timed host network. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    CanSM_MainFunction();
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    CanSM_TxTimeoutException(CANSM_NETWORK_HANDLE);
    CanSM_MainFunction();
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, current());
    check_channel(CAN_CS_STARTED, CANIF_ONLINE);
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    /* A subsequent exception must not re-enable hardware transmission. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(TRUE));
    CanSM_TxTimeoutException(CANSM_NETWORK_HANDLE);
    CanSM_MainFunction();
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE_ACTIVE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(FALSE));
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    bytes[0] = 0xB2u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(sizeof(bytes), frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, frame.Data, frame.Length);

    /* A lost completion cannot hold a Silent request past a Tx exception. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    notifications = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK,
        CanSM_RequestComMode(CANSM_NETWORK_HANDLE, COMM_SILENT_COMMUNICATION));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, notifications);
    CanSM_TxTimeoutException(CANSM_NETWORK_HANDLE);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, current());
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    change_to(COMM_NO_COMMUNICATION);
}

static void begin_fault(void)
{
    notifications = 0u;
    recovering = TRUE;
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(CANIF_CONTROLLER_ID));
    TEST_ASSERT_FALSE(Aosar_HostCanBusOff(CANIF_CONTROLLER_ID));
    TEST_ASSERT_EQUAL_UINT(0u, notifications);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
}

static void finish_recovery(void)
{
    CanSM_MainFunction();
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(4u, notifications);
    check_channel(CAN_CS_STARTED, full_mode);
    recovering = FALSE;
}

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
static void test_passive_preserves_reception_and_blocked_modes(void)
{
    uint8 bytes[TEST_TX_LENGTH] = { 0xA5u };
    const PduInfoType tx = { bytes, NULL_PTR, sizeof(bytes) };
    const Can_HwType mailbox = { 0x123u, 0u, CANIF_CONTROLLER_ID };
    uint8 data[4] = { 0x5Au };
    const PduInfoType rx = { data, NULL_PTR, sizeof(data) };
    uint8 status = 0u;
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(TRUE));
    check_channel(CAN_CS_SLEEP, CANIF_OFFLINE);
    full_mode = CANIF_TX_OFFLINE_ACTIVE;
    change_to(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    CanIf_RxIndication(&mailbox, &rx);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_StatusByte, &status));
    TEST_ASSERT_EQUAL_HEX8(data[0], status);

    change_to(COMM_SILENT_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(FALSE));
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    full_mode = CANIF_ONLINE;
    change_to(COMM_FULL_COMMUNICATION);

    begin_fault();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(TRUE));
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
    full_mode = CANIF_TX_OFFLINE_ACTIVE;
    finish_recovery();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(FALSE));
    check_channel(CAN_CS_STARTED, CANIF_ONLINE);
    TEST_ASSERT_EQUAL_UINT(4u, notifications);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(sizeof(bytes), frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, frame.Data, frame.Length);
    change_to(COMM_NO_COMMUNICATION);
}
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

#if (CANSM_SET_BAUDRATE_API) == STD_ON
static void test_direct_and_stopped_baud_changes(void)
{
    const NetworkHandleType network = CANSM_NETWORK_HANDLE;
    const uint16 fast = CanConf_CanControllerBaudrateConfig_500k_4M;
    const uint16 slow = CanConf_CanControllerBaudrateConfig_250k_2M;
    uint8 bytes[TEST_TX_LENGTH] = { 0xA5u };
    const PduInfoType tx = { bytes, NULL_PTR, sizeof(bytes) };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanSM_SetBaudrate(network, fast));
    change_to(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanIf_SetBaudrate(CANIF_CONTROLLER_ID, 0x100u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanIf_SetBaudrate(CANIF_CONTROLLER_ID, slow));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT16(CanConf_CanControllerBaudrateConfig_500k_2M,
                             frame.BaudRateConfigID);
    CanSM_MainFunction();
    CanSM_MainFunction();

    /* A data phase change leaves a previously accepted frame intact. */
    notifications = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetBaudrate(network, fast));
    TEST_ASSERT_EQUAL_UINT(0u, baud_events);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, baud_events);
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT16(CanConf_CanControllerBaudrateConfig_500k_2M,
                             frame.BaudRateConfigID);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT16(fast, frame.BaudRateConfigID);
    TEST_ASSERT_EQUAL_UINT8(sizeof(bytes), frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, frame.Data, frame.Length);
    CanSM_MainFunction();
    CanSM_MainFunction();
    CanSM_MainFunction();

    /* Changing the nominal rate requires a stop and cancels the old frame. */
    notifications = 0u;
    baud_events = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetBaudrate(network, slow));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, baud_events);
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT16(slow, frame.BaudRateConfigID);
    TEST_ASSERT_EQUAL_UINT8(sizeof(bytes), frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, frame.Data, frame.Length);

    /* A newer Silent request controls the direct exit. */
    CanSM_MainFunction();
    CanSM_MainFunction();
    CanSM_MainFunction();
    baud_events = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetBaudrate(network, slow));
    change_to(COMM_SILENT_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(1u, baud_events);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanSM_SetBaudrate(network, fast));
    change_to(COMM_NO_COMMUNICATION);
}
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */

static void test_fault_discards_old_frame(void)
{
    uint8 bytes[TEST_TX_LENGTH] = { 0xA5u };
    const PduInfoType tx = { bytes, NULL_PTR, sizeof(bytes) };
    Aosar_HostCanFrameType frame;
    change_to(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    begin_fault();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    CanIf_TxConfirmation(TEST_TX_ID);
    finish_recovery();
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    bytes[0] = 0x5Au;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(TEST_TX_ID, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(sizeof(bytes), frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, frame.Data, frame.Length);
    change_to(COMM_NO_COMMUNICATION);
}

static void check_interrupted_delay(ComM_ModeType mode)
{
    change_to(COMM_FULL_COMMUNICATION);
    begin_fault();
    finish_recovery();
    begin_fault();
    recovering = FALSE;
    notifications = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(CANSM_NETWORK_HANDLE, mode));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    notifications = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK,
        CanSM_RequestComMode(CANSM_NETWORK_HANDLE, COMM_FULL_COMMUNICATION));
    /* The second fault requires five ticks, including the mode change. */
    for (unsigned tick = 2u; tick < 5u; ++tick) {
        CanSM_MainFunction();
        check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
        TEST_ASSERT_EQUAL_UINT8(mode, current());
        TEST_ASSERT_EQUAL_UINT(0u, notifications);
    }
    CanSM_MainFunction();
    check_channel(CAN_CS_STARTED, CANIF_ONLINE);
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    change_to(COMM_NO_COMMUNICATION);
}

static void test_delay_across_silent(void)
{
    check_interrupted_delay(COMM_SILENT_COMMUNICATION);
}

static void test_delay_across_shutdown(void)
{
    check_interrupted_delay(COMM_NO_COMMUNICATION);
}

static void test_silent_restart_and_interrupted_recovery(void)
{
    change_to(COMM_FULL_COMMUNICATION);
    change_to(COMM_SILENT_COMMUNICATION);
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(CANIF_CONTROLLER_ID));
    for (unsigned tick = 0u; tick < 6u; ++tick) {
        CanSM_MainFunction();
        check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
        TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, current());
    }
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    change_to(COMM_FULL_COMMUNICATION);
    begin_fault();
    change_to(COMM_NO_COMMUNICATION);
    for (unsigned tick = 0u; tick < 6u; ++tick) {
        CanSM_MainFunction();
    }
    check_channel(CAN_CS_SLEEP, CANIF_OFFLINE);
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
}

#ifdef CanIfConf_CanIfTxPduCfg_BodyNm
static unsigned failures;

static void failed_write(NetworkHandleType network)
{
    TEST_ASSERT_EQUAL_UINT8(NmConf_NmChannelConfig_Body, network);
    ++failures;
}

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
static void test_inline_nm_confirmations(void)
{
    Aosar_HostCanFrameType frame;
    const Nm_ConfigType config = { .TxTimeoutException = failed_write };
    failures = 0u;
    Nm_Init(&config);
    CanNm_Init(NULL_PTR);
    OsekNm_Init();
    change_to(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Nm_NetworkRequest(NmConf_NmChannelConfig_Body));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Nm_NetworkRequest(NmConf_NmChannelConfig_Legacy));
    CanNm_MainFunction();
    OsekNm_MainFunction();
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));

    /* A lost inline confirmation would leave the protocol waiting. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(FALSE));
    CanNm_MainFunction();
    CanNm_MainFunction();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x511u, frame.CanId);
    OsekNm_MainFunction();
    OsekNm_MainFunction();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x621u, frame.CanId);
    TEST_ASSERT_EQUAL_HEX8(0x02u, frame.Data[1]);
    TEST_ASSERT_EQUAL_UINT(0u, failures);
    change_to(COMM_NO_COMMUNICATION);
}
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

static void check_nm(NetworkHandleType network, void (*run)(void),
                     Can_IdType canId, PduIdType handle)
{
    Aosar_HostCanFrameType frame;
    const Nm_ConfigType config = { .TxTimeoutException = failed_write };
    failures = 0u;
    Nm_Init(&config);
    CanNm_Init(NULL_PTR);
    OsekNm_Init();
    change_to(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(network));
    run();
    notifications = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK,
        CanSM_RequestComMode(CANSM_NETWORK_HANDLE, COMM_SILENT_COMMUNICATION));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, notifications);
    check_channel(CAN_CS_STARTED, CANIF_ONLINE);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(canId, frame.CanId);
    /* A new application write cannot occupy the just-drained mailbox. */
    uint8 data[3] = { 0u };
    uint8 commandId[4] = { 0x21u, 0x04u, 0u, 0u };
    const PduInfoType pdu = { data, commandId, sizeof(data) };
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, CanIf_Transmit(CanIfConf_CanIfTxPduCfg_Command, &pdu));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    check_channel(CAN_CS_STARTED, CANIF_TX_OFFLINE);
    change_to(COMM_FULL_COMMUNICATION);
    run();
    run();
    begin_fault();
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    CanIf_TxConfirmation(handle);
    finish_recovery();
    run();
    run();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(canId, frame.CanId);
    TEST_ASSERT_EQUAL_UINT(network == NmConf_NmChannelConfig_Body ? 1u : 0u,
                           failures);
    if (network == NmConf_NmChannelConfig_Legacy) {
        /* Retry the interrupted ring token, not a fresh alive request. */
        TEST_ASSERT_EQUAL_HEX8(0x02u, frame.Data[1]);
    }
    change_to(COMM_NO_COMMUNICATION);
}

static void test_cannm_recovery(void)
{
    check_nm(NmConf_NmChannelConfig_Body, CanNm_MainFunction, 0x511u,
             CanIfConf_CanIfTxPduCfg_BodyNm);
}

static void test_oseknm_recovery(void)
{
    check_nm(NmConf_NmChannelConfig_Legacy, OsekNm_MainFunction, 0x621u,
             CanIfConf_CanIfTxPduCfg_LegacyNm);
}
#endif /* defined(CanIfConf_CanIfTxPduCfg_BodyNm) */

int main(void)
{
    Det_Init(NULL_PTR);
    Det_Start();
    LSduR_Init(NULL_PTR);
    PduR_Init(NULL_PTR);
    UNITY_BEGIN();
    RUN_TEST(test_full_silent_and_shutdown);
    RUN_TEST(test_wakeup_from_no);
    RUN_TEST(test_wakeup_during_initial_shutdown);
    RUN_TEST(test_tx_timeout_without_bus_off);
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_passive_preserves_reception_and_blocked_modes);
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    RUN_TEST(test_direct_and_stopped_baud_changes);
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    RUN_TEST(test_fault_discards_old_frame);
    RUN_TEST(test_delay_across_silent);
    RUN_TEST(test_delay_across_shutdown);
    RUN_TEST(test_silent_restart_and_interrupted_recovery);
#ifdef CanIfConf_CanIfTxPduCfg_BodyNm
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_inline_nm_confirmations);
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    RUN_TEST(test_cannm_recovery);
    RUN_TEST(test_oseknm_recovery);
#endif /* defined(CanIfConf_CanIfTxPduCfg_BodyNm) */
    return UNITY_END();
}
