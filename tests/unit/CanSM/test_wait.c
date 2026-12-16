/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_wait.c
 * @brief Exercise SM-05, SM-06 and SM-18 with controlled CanIf indications.
 */

#include "CanSM.h"
#include "CanSM_CanIf.h"
#include "CanSM_Cfg.h"
#include "CanIf.h"
#include "Can_GeneralTypes.h"
#include "ComM.h"
#include "BswM_CanSM.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "Rte_ComM_Type.h"
#include "SchM_CanSM.h"
#include "Std_Types.h"
#include "host_det.h"
#include "unity.h"

static unsigned starts[5];
static Can_ControllerStateType modes[5];
static unsigned online;
static unsigned full;
static unsigned closed;
static boolean reject_second_start;

static void indicate(uint8 id, Can_ControllerStateType mode)
{
    modes[id] = mode;
    CanSM_ControllerModeIndication(id, mode);
}

Std_ReturnType
CanIf_GetControllerMode(uint8 ControllerId,
                        Can_ControllerStateType *ControllerModePtr)
{
    TEST_ASSERT_TRUE(ControllerId == 1u || ControllerId == 4u);
    TEST_ASSERT_NOT_NULL(ControllerModePtr);
    *ControllerModePtr = modes[ControllerId];
    return E_OK;
}

Std_ReturnType CanIf_SetControllerMode(uint8 ControllerId,
                                       Can_ControllerStateType ControllerMode)
{
    TEST_ASSERT_TRUE(ControllerId == 1u || ControllerId == 4u);
    if (ControllerMode == CAN_CS_STARTED) {
        TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, modes[ControllerId]);
        ++starts[ControllerId];
        /* Only controller 4 can delay or reject a start. */
        if (ControllerId == 4u) {
            return reject_second_start ? E_NOT_OK : E_OK;
        }
    }
    indicate(ControllerId, ControllerMode);
    return E_OK;
}

Std_ReturnType CanIf_SetPduMode(uint8 ControllerId,
                                CanIf_PduModeType PduModeRequest)
{
    TEST_ASSERT_TRUE(ControllerId == 1u || ControllerId == 4u);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, modes[ControllerId]);
    if (PduModeRequest == CANIF_ONLINE) {
        ++online;
    }
    return E_OK;
}

void BswM_CanSM_CurrentState(NetworkHandleType Network,
                             CanSM_BswMCurrentStateType CurrentState)
{
    TEST_ASSERT_EQUAL_UINT8(CANSM_NETWORK_HANDLE, Network);
    if (CurrentState == CANSM_BSWM_FULL_COMMUNICATION) {
        TEST_ASSERT_EQUAL_UINT(1u, full);
    }
}

void ComM_CanSM_ModeIndication(NetworkHandleType Channel, ComM_ModeType ComMode)
{
    TEST_ASSERT_EQUAL_UINT8(CANSM_NETWORK_HANDLE, Channel);
    if (ComMode == COMM_FULL_COMMUNICATION) {
        ++full;
    } else if (ComMode == COMM_NO_COMMUNICATION) {
        ++closed;
    }
}

static void request(ComM_ModeType mode)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(CANSM_NETWORK_HANDLE, mode));
}

static void check_mode(ComM_ModeType expected)
{
    ComM_ModeType actual;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanSM_GetCurrentComMode(CANSM_NETWORK_HANDLE, &actual));
    TEST_ASSERT_EQUAL_UINT8(expected, actual);
}

void setUp(void)
{
    host_det_clear();
    reject_second_start = FALSE;
    starts[1] = 0u;
    starts[4] = 0u;
    modes[1] = CAN_CS_STOPPED;
    modes[4] = CAN_CS_STOPPED;
    online = 0u;
    full = 0u;
    closed = 0u;
    CanSM_Init(NULL_PTR);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, closed);
    request(COMM_FULL_COMMUNICATION);
}

void tearDown(void)
{
    request(COMM_NO_COMMUNICATION);
    CanSM_MainFunction();
    check_mode(COMM_NO_COMMUNICATION);
    CanSM_DeInit();
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static void test_partial_and_duplicate_indications(void)
{
    CanSM_MainFunction();
    check_mode(COMM_NO_COMMUNICATION);
    request(COMM_NO_COMMUNICATION);
    request(COMM_FULL_COMMUNICATION);
    indicate(1u, CAN_CS_STARTED);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, online);
    TEST_ASSERT_EQUAL_UINT(0u, full);
    indicate(4u, CAN_CS_STARTED);
    TEST_ASSERT_EQUAL_UINT(0u, online);
    CanSM_MainFunction();
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    check_mode(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(2u, online);
    TEST_ASSERT_EQUAL_UINT(1u, full);
    TEST_ASSERT_EQUAL_UINT(1u, starts[1]);
    TEST_ASSERT_EQUAL_UINT(1u, starts[4]);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

static void check_stalled_start(void)
{
    /* 15 ms at 10 ms per tick rounds up. Initial request at T0, two
     * repeats at T2 and T4, then the first excess attempt at T6. */
    for (unsigned tick = 0u; tick <= 8u; ++tick) {
        CanSM_MainFunction();
        TEST_ASSERT_EQUAL_UINT(1u, starts[1]);
        TEST_ASSERT_EQUAL_UINT(1u + tick / 2u, starts[4]);
        TEST_ASSERT_EQUAL_UINT(tick < 6u ? 0u : 1u, host_det_count());
        TEST_ASSERT_EQUAL_UINT(0u, online);
        check_mode(COMM_NO_COMMUNICATION);
    }
    const host_det_event *event = host_det_get(0u);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL_INT(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(CANSM_MODULE_ID, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(0x05u, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(CANSM_E_MODE_REQUEST_TIMEOUT, event->error_id);
}

static void test_rejected_request(void)
{
    reject_second_start = TRUE;
    check_stalled_start();
    reject_second_start = FALSE;
    CanSM_MainFunction();
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(6u, starts[4]);
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    check_mode(COMM_FULL_COMMUNICATION);
}

static void test_missing_indication(void)
{
    check_stalled_start();
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    check_mode(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(5u, starts[4]);
}

static void test_latest_request_and_late_indication(void)
{
    CanSM_MainFunction();
    request(COMM_NO_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanSM_RequestComMode(CANSM_NETWORK_HANDLE, 0xFFu));
#if CANSM_DEV_ERROR_DETECT == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanSM_RequestComMode(0u, COMM_FULL_COMMUNICATION));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, CanSM_GetCurrentComMode(CANSM_NETWORK_HANDLE, NULL_PTR));
#endif /* CANSM_DEV_ERROR_DETECT == STD_OFF */
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, closed);
    CanSM_ControllerModeIndication(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, online);
    TEST_ASSERT_EQUAL_UINT(0u, full);
    check_mode(COMM_NO_COMMUNICATION);

    /* A stale stop after sleep cannot skip wake-up on the next request. */
    CanSM_ControllerModeIndication(4u, CAN_CS_STOPPED);
    request(COMM_FULL_COMMUNICATION);
    CanSM_MainFunction();
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    check_mode(COMM_FULL_COMMUNICATION);
}

int main(void)
{
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_partial_and_duplicate_indications);
    RUN_TEST(test_rejected_request);
    RUN_TEST(test_missing_indication);
    RUN_TEST(test_latest_request_and_late_indication);
    return UNITY_END();
}
