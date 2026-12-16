/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_cansm.c
 * @brief Exercise SM-01 to SM-04 on the real host CAN and CAN FD paths.
 */

#include "Aosar_HostCan.h"
#include "BswM_CanSM.h"
#include "Can.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanSM.h"
#include "CanSM_Cfg.h"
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

/* Each trace is reset at the next request. Sample the PDU gate inside
 * callbacks so reversed actions cannot pass on the final state alone. */
static unsigned notifications;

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
    if (CurrentState == CANSM_BSWM_FULL_COMMUNICATION) {
        TEST_ASSERT_EQUAL_UINT(1u, notifications);
        check_channel(CAN_CS_STARTED, CANIF_ONLINE);
    } else {
        TEST_ASSERT_EQUAL_UINT(0u, notifications);
        if (CurrentState == CANSM_BSWM_SILENT_COMMUNICATION) {
            check_channel(CAN_CS_STARTED, CANIF_ONLINE);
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
    TEST_ASSERT_EQUAL_UINT(ComMode == COMM_FULL_COMMUNICATION ? 0u : 1u,
                           notifications);
    if (ComMode == COMM_NO_COMMUNICATION) {
        check_channel(CAN_CS_SLEEP, CANIF_OFFLINE);
    } else {
        check_channel(CAN_CS_STARTED, ComMode == COMM_FULL_COMMUNICATION
                                          ? CANIF_ONLINE
                                          : CANIF_TX_OFFLINE);
    }
    ++notifications;
}

void setUp(void)
{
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
#if CANSM_DEV_ERROR_DETECT == STD_OFF
    ComM_ModeType mode = COMM_FULL_COMMUNICATION;
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, CanSM_GetCurrentComMode(CANSM_NETWORK_HANDLE, &mode));
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, mode);
#endif /* CANSM_DEV_ERROR_DETECT == STD_OFF */
    CanIf_DeInit();
    Can_DeInit();
    Com_DeInit();
}

static void change_to(ComM_ModeType mode)
{
    const ComM_ModeType before = current();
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
#ifdef CanIfConf_CanIfTxPduCfg_FdData
    const PduIdType id = CanIfConf_CanIfTxPduCfg_FdData;
    const PduInfoType tx = { data, NULL_PTR, 64u };
#else
    const PduIdType id = CanIfConf_CanIfTxPduCfg_Command;
    const PduInfoType tx = { data, NULL_PTR, 3u };
#endif /* defined(CanIfConf_CanIfTxPduCfg_FdData) */
    Aosar_HostCanFrameType frame;
    uint8 value = 0u;

    change_to(COMM_FULL_COMMUNICATION);
#if CANSM_DEV_ERROR_DETECT == STD_OFF
    CanSM_DeInit();
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, current());
#endif /* CANSM_DEV_ERROR_DETECT == STD_OFF */
    change_to(COMM_SILENT_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(id, &tx));
    CanIf_RxIndication(&mailbox, &rx);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_StatusByte, &value));
    TEST_ASSERT_EQUAL_HEX8(data[0], value);

    change_to(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(id, &tx));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(tx.SduLength, frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, frame.Data, frame.Length);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(id, &tx));
    change_to(COMM_NO_COMMUNICATION);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    change_to(COMM_FULL_COMMUNICATION);
    change_to(COMM_SILENT_COMMUNICATION);
    change_to(COMM_NO_COMMUNICATION);
}

static void test_bus_off_does_not_retry_full(void)
{
    change_to(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(CANIF_CONTROLLER_ID));
    for (unsigned tick = 0u; tick < 10u; ++tick) {
        CanSM_MainFunction();
    }
    check_channel(CAN_CS_STOPPED, CANIF_TX_OFFLINE);
    TEST_ASSERT_EQUAL_UINT(2u, notifications);
    change_to(COMM_NO_COMMUNICATION);
}

int main(void)
{
    Det_Init(NULL_PTR);
    Det_Start();
    LSduR_Init(NULL_PTR);
    PduR_Init(NULL_PTR);
    UNITY_BEGIN();
    RUN_TEST(test_full_silent_and_shutdown);
    RUN_TEST(test_bus_off_does_not_retry_full);
    return UNITY_END();
}
