/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_comm.c
 * @brief Drive ComM through the serial CanSM, CanIf, Nm and CanNm.
 */

#include "ComM.h"
#include "ComM_BswM.h"
#include "ComM_Nm.h"
#include "Aosar_HostCan.h"
#include "BswM_CanSM.h"
#include "Can.h"
#include "CanIf.h"
#include "CanNm.h"
#include "CanSM.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR_CanIf.h"
#include "LSduR_CanNm.h"
#include "Nm.h"
#include "Nm_Config.h"
#include "NmStack_Types.h"
#include "Rte_ComM_Type.h"
#include "SchM_CanNm.h"
#include "SchM_CanSM.h"
#include "SchM_ComM.h"
#include "Std_Types.h"
#include "host_det.h"
#include "unity.h"

#include <string.h>

#define BOTH  0u
#define LIGHT 42u
#define BODY  65534u

const Nm_ChannelConfigType Nm_Channels[NM_CHANNEL_COUNT] = {
    { .Network = 3u,
      .Bus = NM_BUSNM_CANNM,
      .NodeId = 17u,
      .Timing
          .Can = { .Cycle = 2u, .Repeat = 2u, .Timeout = 4u, .WaitSleep = 2u } }
};

static unsigned shared_changes;
static ComM_ModeType last_shared;
static unsigned channel_changes;
static boolean reenter;
static boolean withdraw;
static boolean hold_stop;
static boolean stopped;

void Test_ControllerModeIndication(uint8 controller,
                                   Can_ControllerStateType mode);

void Test_ControllerModeIndication(uint8 controller,
                                   Can_ControllerStateType mode)
{
    if (hold_stop && (controller == TEST_SECOND_ID) &&
        (mode == CAN_CS_STOPPED)) {
        stopped = TRUE;
    } else {
        CanIf_ControllerModeIndication(controller, mode);
    }
}

void BswM_CanSM_CurrentState(NetworkHandleType Network,
                             CanSM_BswMCurrentStateType CurrentState)
{
    (void)Network;
    (void)CurrentState;
}

void LSduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    (void)RxPduId;
    (void)PduInfoPtr;
    TEST_FAIL_MESSAGE("Unexpected data frame");
}

void LSduR_CanIfTxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    (void)TxPduId;
    (void)result;
    TEST_FAIL_MESSAGE("Unexpected data confirmation");
}

Std_ReturnType LSduR_CanNmTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, TxPduId);
    TEST_ASSERT_EQUAL_UINT32(8u, PduInfoPtr->SduLength);
    CanNm_TxConfirmation(TxPduId, E_OK);
    return E_OK;
}

static void vote(ComM_UserHandleType user, ComM_ModeType mode)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, ComM_RequestComMode(user, mode));
    ComM_ModeType requested;
    TEST_ASSERT_EQUAL_UINT8(E_OK, ComM_GetRequestedComMode(user, &requested));
    TEST_ASSERT_EQUAL_UINT8(mode, requested);
}

static void actual(ComM_UserHandleType user, ComM_ModeType expected)
{
    ComM_ModeType current;
    TEST_ASSERT_EQUAL_UINT8(E_OK, ComM_GetCurrentComMode(user, &current));
    TEST_ASSERT_EQUAL_UINT8(expected, current);
}

static void on_user(ComM_UserHandleType user, ComM_ModeType mode)
{
    actual(user, mode);
    if (withdraw && (user == BODY) && (mode == COMM_FULL_COMMUNICATION)) {
        withdraw = FALSE;
        vote(BODY, COMM_NO_COMMUNICATION);
    }
    if (user == BOTH) {
        ++shared_changes;
        last_shared = mode;
        if (reenter && (mode == COMM_FULL_COMMUNICATION)) {
            vote(BODY, COMM_FULL_COMMUNICATION);
        }
    }
}

static void on_channel(NetworkHandleType channel, ComM_ModeType mode)
{
    TEST_ASSERT_TRUE((channel == 3u) || (channel == 7u));
    TEST_ASSERT_TRUE(mode <= COMM_FULL_COMMUNICATION);
    ++channel_changes;
}

static void check_status(ComM_InitStatusType expected)
{
    ComM_InitStatusType status;
    TEST_ASSERT_EQUAL_UINT8(E_OK, ComM_GetStatus(&status));
    TEST_ASSERT_EQUAL_INT(expected, status);
}

static void nm_state(Nm_StateType expected)
{
    Nm_StateType state;
    Nm_ModeType mode;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_GetState(3u, &state, &mode));
    TEST_ASSERT_EQUAL_INT(expected, state);
}

static void schedule_modes(void)
{
#ifndef TEST_GROUPED
    Aosar_ComMMainFunction(3u);
#endif /* !defined(TEST_GROUPED) */
    Aosar_ComMMainFunction(7u);
    CanSM_MainFunction();
}

static void tick(void)
{
    schedule_modes();
    CanNm_MainFunction();
}

void setUp(void)
{
    const ComM_ConfigType config = { .ChannelMode = &on_channel,
                                     .UserMode = &on_user };
    shared_changes = 0u;
    channel_changes = 0u;
    reenter = FALSE;
    withdraw = FALSE;
    hold_stop = FALSE;
    stopped = FALSE;
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    CanSM_Init(NULL_PTR);
    Nm_Init(&Aosar_ComMNmCallbacks);
    CanNm_Init(NULL_PTR);
    ComM_Init(&config);
    check_status(COMM_INIT);
    TEST_ASSERT_EQUAL_UINT(0u, channel_changes);
}

void tearDown(void)
{
    vote(BOTH, COMM_NO_COMMUNICATION);
    vote(BODY, COMM_NO_COMMUNICATION);
    vote(LIGHT, COMM_NO_COMMUNICATION);
    for (unsigned i = 0u; i < 16u; ++i) {
        tick();
    }
    ComM_DeInit();
    check_status(COMM_UNINIT);
    CanSM_DeInit();
    CanIf_DeInit();
    Can_DeInit();
}

static void test_permissions(void)
{
    vote(BOTH, COMM_FULL_COMMUNICATION);
    tick();
    actual(BOTH, COMM_NO_COMMUNICATION);
    vote(BOTH, COMM_NO_COMMUNICATION);
    ComM_CommunicationAllowed(7u, TRUE);
    tick();
    actual(LIGHT, COMM_NO_COMMUNICATION);
    vote(BOTH, COMM_FULL_COMMUNICATION);
    tick();
    actual(LIGHT, COMM_FULL_COMMUNICATION);
    actual(BODY, COMM_NO_COMMUNICATION);
    actual(BOTH, COMM_NO_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(0u, shared_changes);
    ComM_CommunicationAllowed(3u, TRUE);
    reenter = TRUE;
    tick();
    actual(BOTH, COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(1u, shared_changes);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, last_shared);
    TEST_ASSERT_EQUAL_UINT(2u, channel_changes);
    ComM_DeInit();
    check_status(COMM_INIT);
    ComM_CommunicationAllowed(7u, FALSE);
    vote(BOTH, COMM_NO_COMMUNICATION);
    for (unsigned i = 0u; i < 6u; ++i) {
        tick();
    }
    actual(LIGHT, COMM_NO_COMMUNICATION);
    actual(BODY, COMM_FULL_COMMUNICATION);
    actual(BOTH, COMM_NO_COMMUNICATION);
    nm_state(NM_STATE_NORMAL_OPERATION);
}

static void test_light(void)
{
    ComM_CommunicationAllowed(7u, TRUE);
    vote(LIGHT, COMM_FULL_COMMUNICATION);
    tick(); /* CanSM still initializing. */
    actual(LIGHT, COMM_NO_COMMUNICATION);
    tick();
    actual(LIGHT, COMM_FULL_COMMUNICATION);
    vote(LIGHT, COMM_NO_COMMUNICATION);
    for (unsigned i = 0u; i < 4u; ++i) {
        tick();
        actual(LIGHT, COMM_FULL_COMMUNICATION);
    }
    vote(LIGHT, COMM_FULL_COMMUNICATION); /* Last tick of the LIGHT hold. */
    tick();
    actual(LIGHT, COMM_FULL_COMMUNICATION);
    vote(LIGHT, COMM_NO_COMMUNICATION);
    for (unsigned i = 0u; i < 4u; ++i) {
        tick();
        actual(LIGHT, COMM_FULL_COMMUNICATION);
    }
    tick();
    actual(LIGHT, COMM_NO_COMMUNICATION);
}

static void prepare_sleep(void)
{
    uint8 bytes[8] = { 0u };
    const PduInfoType frame = { bytes, NULL_PTR, sizeof(bytes) };
    CanNm_RxIndication(0u, &frame);
    tick();
    nm_state(NM_STATE_BUS_SLEEP);
    ComM_CommunicationAllowed(3u, TRUE);
    tick();
    tick();
    nm_state(NM_STATE_REPEAT_MESSAGE);
    tick();
    nm_state(NM_STATE_READY_SLEEP);
    /* Only the first Repeat tick sends. Its confirmation reloads four
     * ticks and the second Repeat tick consumes the first one. */
    for (unsigned i = 0u; i < 3u; ++i) {
        tick();
    }
    nm_state(NM_STATE_PREPARE_BUS_SLEEP);
    tick();
    actual(BODY, COMM_SILENT_COMMUNICATION);

    nm_state(NM_STATE_PREPARE_BUS_SLEEP);
}

static void test_last_wake_tick(void)
{
    prepare_sleep();
    /* WaitSleep expires on this very tick unless the Full indication
     * reaches Nm before the next CanNm_MainFunction. */
    vote(BODY, COMM_FULL_COMMUNICATION);
    tick();
    actual(BODY, COMM_FULL_COMMUNICATION);
    nm_state(NM_STATE_REPEAT_MESSAGE);
    tick();
    actual(BODY, COMM_FULL_COMMUNICATION);
    nm_state(NM_STATE_NORMAL_OPERATION);
}

/* A fresh vote during the physical stop must wait for a new Full.
 * Even in a group the old Full cannot restart Nm on a closed Tx gate. */
static void test_deferred_stop(void)
{
    prepare_sleep();
    tick();
    nm_state(NM_STATE_BUS_SLEEP);
    hold_stop = TRUE;
    tick();
    TEST_ASSERT_TRUE(stopped);
    vote(BODY, COMM_FULL_COMMUNICATION);
    tick();
    nm_state(NM_STATE_BUS_SLEEP);
    CanIf_PduModeType mode;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_GetPduMode(TEST_SECOND_ID, &mode));
    TEST_ASSERT_EQUAL_UINT8(CANIF_TX_OFFLINE, mode);
    hold_stop = FALSE;
    CanIf_ControllerModeIndication(TEST_SECOND_ID, CAN_CS_STOPPED);
    tick();
    tick();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_GetPduMode(TEST_SECOND_ID, &mode));
    TEST_ASSERT_EQUAL_UINT8(CANIF_ONLINE, mode);
    actual(BODY, COMM_FULL_COMMUNICATION);
    nm_state(NM_STATE_BUS_SLEEP);
    tick();
    nm_state(NM_STATE_REPEAT_MESSAGE);
}

static void test_sleep(void)
{
    uint8 bytes[8] = { 0u };
    const PduInfoType frame = { bytes, NULL_PTR, sizeof(bytes) };
    prepare_sleep();
    /* Withdraw in the Full observer, before Nm accepts the restart.
     * Both mode changes precede the next CanNm tick. */
    withdraw = TRUE;
    vote(BODY, COMM_FULL_COMMUNICATION);
    schedule_modes();
    TEST_ASSERT_FALSE(withdraw);
    actual(BODY, COMM_FULL_COMMUNICATION);
    schedule_modes();
    actual(BODY, COMM_SILENT_COMMUNICATION);
    nm_state(NM_STATE_PREPARE_BUS_SLEEP);
    CanIf_PduModeType mode;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_GetPduMode(TEST_SECOND_ID, &mode));
    TEST_ASSERT_EQUAL_UINT8(CANIF_TX_OFFLINE, mode);

    CanNm_RxIndication(0u, &frame);
    tick();
    actual(BODY, COMM_FULL_COMMUNICATION);
    vote(BODY, COMM_FULL_COMMUNICATION);
    tick();
    nm_state(NM_STATE_NORMAL_OPERATION);
    vote(BODY, COMM_NO_COMMUNICATION);
    for (unsigned i = 0u; i < 8u; ++i) {
        tick();
    }
    nm_state(NM_STATE_BUS_SLEEP);
    actual(BODY, COMM_NO_COMMUNICATION);
    ComM_Nm_RestartIndication(3u);
    tick();
    tick();
    nm_state(NM_STATE_REPEAT_MESSAGE);
}

/* LIGHT holds its own bus throughout. A shared physical Full remains
 * valid for the next FULL channel start without a new CanSM indication. */
static void test_restart_with_light_active(void)
{
    ComM_CommunicationAllowed(7u, TRUE);
    ComM_CommunicationAllowed(3u, TRUE);
    vote(LIGHT, COMM_FULL_COMMUNICATION);
    vote(BODY, COMM_FULL_COMMUNICATION);
    tick();
    tick();
    tick();
    actual(BODY, COMM_FULL_COMMUNICATION);
    vote(BODY, COMM_NO_COMMUNICATION);
    for (unsigned i = 0u; i < 8u; ++i) {
        tick();
        actual(LIGHT, COMM_FULL_COMMUNICATION);
    }
    nm_state(NM_STATE_BUS_SLEEP);
    actual(BODY, COMM_NO_COMMUNICATION);
    vote(BODY, COMM_FULL_COMMUNICATION);
    tick();
    actual(BODY, COMM_FULL_COMMUNICATION);
#ifndef TEST_GROUPED
    /* A separate network needs its own confirmed Full first. */
    nm_state(NM_STATE_BUS_SLEEP);
    tick();
#endif /* !defined(TEST_GROUPED) */
    nm_state(NM_STATE_REPEAT_MESSAGE);
    actual(LIGHT, COMM_FULL_COMMUNICATION);
}

static void test_bus_off(void)
{
    ComM_CommunicationAllowed(3u, TRUE);
    ComM_CommunicationAllowed(7u, TRUE);
    vote(BOTH, COMM_FULL_COMMUNICATION);
    tick();
    tick();
    tick();
    actual(BOTH, COMM_FULL_COMMUNICATION);
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(TEST_SECOND_ID));
    tick();
    actual(BOTH, COMM_SILENT_COMMUNICATION);
    actual(BODY, COMM_SILENT_COMMUNICATION);
#ifdef TEST_GROUPED
    actual(LIGHT, COMM_SILENT_COMMUNICATION);
    const unsigned ticks = 3u;
#else
    actual(LIGHT, COMM_FULL_COMMUNICATION);
    const unsigned ticks = 4u;
#endif /* defined(TEST_GROUPED) */
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, last_shared);
    for (unsigned i = 0u; i < ticks; ++i) {
        tick();
    }
    actual(BOTH, COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(3u, shared_changes);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, last_shared);
}

#if (COMM_DEV_ERROR_DETECT) == STD_OFF
static void test_invalid(void)
{
    ComM_ModeType mode = 99u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, ComM_GetCurrentComMode(1u, &mode));
    TEST_ASSERT_EQUAL_UINT8(99u, mode);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, ComM_GetRequestedComMode(BOTH, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK,
        ComM_RequestComMode(COMM_NOT_USED_USER_ID, COMM_FULL_COMMUNICATION));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, ComM_RequestComMode(BODY, COMM_SILENT_COMMUNICATION));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK,
        ComM_RequestComMode(BODY, COMM_FULL_COMMUNICATION_WITH_WAKEUP_REQUEST));
    ComM_CommunicationAllowed(2u, TRUE);
    ComM_CanSM_ModeIndication(7u, 99u);
    ComM_Nm_NetworkStartIndication(7u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, ComM_GetRequestedComMode(BODY, &mode));
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, mode);
    ComM_DeInit();
    check_status(COMM_UNINIT);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, ComM_GetCurrentComMode(BOTH, &mode));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            ComM_RequestComMode(BOTH, COMM_FULL_COMMUNICATION));
    ComM_Init(NULL_PTR);
    check_status(COMM_INIT);
}
#endif /* (COMM_DEV_ERROR_DETECT) == STD_OFF */

int main(int argc, char **argv)
{
    if (argc == 2) {
        static const Det_HookType hooks[] = { &host_det_print };
        static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        Det_Init(&config);
        Det_Start();
        if (strcmp(argv[1], "off") == 0) {
            vote(0u, COMM_FULL_COMMUNICATION);
        }
        setUp();
        if (strcmp(argv[1], "mode") == 0) {
            vote(BOTH, COMM_SILENT_COMMUNICATION);
        } else if (strcmp(argv[1], "pointer") == 0) {
            return (int)ComM_GetCurrentComMode(BOTH, NULL_PTR);
        } else if (strcmp(argv[1], "channel") == 0) {
            ComM_CommunicationAllowed(1u, TRUE);
        } else {
            ComM_Nm_NetworkMode(7u);
        }
        return 1;
    }
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_permissions);
    RUN_TEST(test_light);
    RUN_TEST(test_sleep);
    RUN_TEST(test_deferred_stop);
    RUN_TEST(test_last_wake_tick);
    RUN_TEST(test_restart_with_light_active);
    RUN_TEST(test_bus_off);
#if (COMM_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_invalid);
#endif /* (COMM_DEV_ERROR_DETECT) == STD_OFF */
    return UNITY_END();
}
