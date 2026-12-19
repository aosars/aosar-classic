/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_wait.c
 * @brief Exercise asynchronous transitions and isolated network recovery.
 */

#include "Aosar_HostCanPn.h"
#include "CanSM.h"
#include "CanSM_CanIf.h"
#include "CanSM_Cfg.h"
#include "CanSM_NetworkConfig.h"
#include "CanIf_Cfg.h"
#include "Dem.h"
#include "delay.h"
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

/* Network 9 requires both confirmations. Network 7 is time based. */
static const CanSM_TransceiverConfigType transceiver = { .Id = 6u,
                                                         .PnEnabled = TRUE };
const uint8 CanSM_ControllerIds[] = { 1u, 4u, 2u };
const CanSM_NetworkConfigType CanSM_NetworkConfigs[] = {
    { .Handle = 9u,
      .ControllerCount = 2u,
      .BorCounterL1ToL2 = 2u,
      .BorTimeL1Ms = 15u,
      .BorTimeL2Ms = 40u,
      .BorTimeTxEnsuredMs = 30u,
      .BorTxConfirmationPolling =
          (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON,
      .BusOffEvent = 1u },
    { .Handle = 7u,
      .Transceiver = &transceiver,
      .ControllerCount = 1u,
      .BorCounterL1ToL2 = 2u,
      .BorTimeL1Ms = 20u,
      .BorTimeL2Ms = 40u,
      .BorTimeTxEnsuredMs = 30u,
      .BusOffEvent = 2u }
};

/* PN sequence on network 7. C = clear, N = normal, B = standby,
 * S = sleep, K = check, D = stop and A = start. */
static char trace[64];
static unsigned steps;
static boolean hold_check;
static boolean hold_sleep;
static boolean hold_normal;
static boolean hold_clear;
static unsigned available;
static unsigned peer_closed;

static void record(char event)
{
    TEST_ASSERT_TRUE(steps + 1u < sizeof(trace));
    trace[steps++] = event;
    trace[steps] = 0;
}

Std_ReturnType CanIf_ClearTrcvWufFlag(uint8 TransceiverId)
{
    TEST_ASSERT_EQUAL_UINT8(6u, TransceiverId);
    record('C');
    if (!hold_clear) {
        CanSM_ClearTrcvWufFlagIndication(TransceiverId);
    }
    return E_OK;
}

Std_ReturnType CanIf_SetTrcvMode(uint8 TransceiverId,
                                 CanTrcv_TrcvModeType TransceiverMode)
{
    TEST_ASSERT_EQUAL_UINT8(6u, TransceiverId);
    if (TransceiverMode == CANTRCV_TRCVMODE_NORMAL) {
        record('N');
        if (hold_normal) {
            return E_OK;
        }
    } else {
        TEST_ASSERT_EQUAL_INT(CANTRCV_TRCVMODE_STANDBY, TransceiverMode);
        record('B');
    }
    CanSM_TransceiverModeIndication(TransceiverId, TransceiverMode);
    return E_OK;
}

Std_ReturnType CanIf_CheckTrcvWakeFlag(uint8 TransceiverId)
{
    TEST_ASSERT_EQUAL_UINT8(6u, TransceiverId);
    record('K');
    if (!hold_check) {
        CanSM_CheckTransceiverWakeFlagIndication(TransceiverId);
    }
    return E_OK;
}

void CanNm_ConfirmPnAvailability(NetworkHandleType nmChannelHandle)
{
    TEST_ASSERT_EQUAL_UINT8(7u, nmChannelHandle);
    ++available;
}

/* setUp resets the serial CanIf observations for each sparse handle. */
typedef struct
{
    Can_ControllerStateType mode; /**< Simulated controller state. */
    CanIf_PduModeType gate;       /**< Last PDU mode applied by CanIf. */
    boolean confirmed;            /**< Simulated confirmation polling result. */
    unsigned starts;              /**< Start requests, including retries. */
    unsigned stops;               /**< Stop requests, including retries. */
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    unsigned baud_calls; /**< Baud profile attempts for this controller. */
#endif                   /* (CANSM_SET_BAUDRATE_API) == STD_ON */
} test_controller;

static test_controller controllers[5];
static boolean reject_passive;
#if (CANSM_SET_BAUDRATE_API) == STD_ON
static unsigned baud_changes;
static boolean reject_stopped_baud;
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
static unsigned failed[3];
static unsigned passed[3];
/* Only the serial CanSM fixture accesses this flag, without locking.
 * setUp clears it before each test. Once set, it rejects all Dem reports
 * for the rest of the test. */
static boolean reject_dem;
static uint8 delay;
static unsigned delay_calls;
static unsigned peer_full;
static unsigned fault_order;
static boolean inline_start;
static boolean reject_stop;
static boolean delay_sleep;
static boolean reject_silent;
static boolean reject_refresh;
static boolean reject_online;
static boolean reject_rollback;
static unsigned silent_entries;
static unsigned online;
static unsigned full;
static unsigned closed;
static boolean reject_second_start;

Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus)
{
    TEST_ASSERT_TRUE(EventId == 1u || EventId == 2u);
    if (EventStatus == DEM_EVENT_STATUS_PREFAILED) {
        if (EventId == 1u) {
            TEST_ASSERT_EQUAL_UINT(2u, fault_order);
            fault_order = 0u;
        }
        ++failed[EventId];
    } else {
        TEST_ASSERT_EQUAL_UINT8(DEM_EVENT_STATUS_PASSED, EventStatus);
        ++passed[EventId];
    }
    return reject_dem ? E_NOT_OK : E_OK;
}

void test_delay(NetworkHandleType network, uint8 *delayCyclesPtr)
{
    TEST_ASSERT_TRUE(network == 9u || network == 7u);
    if (network == 9u) {
        ++delay_calls;
    }
    TEST_ASSERT_NOT_NULL(delayCyclesPtr);
    *delayCyclesPtr = network == 9u ? delay : CANSM_BUSOFF_CONFIGURED;
}

#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
CanIf_NotifStatusType CanIf_GetTxConfirmationState(uint8 ControllerId)
{
    TEST_ASSERT_TRUE(ControllerId == 1u || ControllerId == 4u);
    return controllers[ControllerId].confirmed ? CANIF_TX_RX_NOTIFICATION
                                               : CANIF_NO_NOTIFICATION;
}
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */

static void check_controller(uint8 id)
{
    TEST_ASSERT_TRUE(id == 1u || id == 2u || id == 4u);
}

static void indicate(uint8 id, Can_ControllerStateType mode)
{
    check_controller(id);
    controllers[id].mode = mode;
    CanSM_ControllerModeIndication(id, mode);
}

Std_ReturnType
CanIf_GetControllerMode(uint8 ControllerId,
                        Can_ControllerStateType *ControllerModePtr)
{
    check_controller(ControllerId);
    TEST_ASSERT_NOT_NULL(ControllerModePtr);
    if (ControllerId == 4u && reject_refresh) {
        /* CanIf output is unspecified after a failed query. */
        *ControllerModePtr = CAN_CS_STOPPED;
        return E_NOT_OK;
    }
    *ControllerModePtr = controllers[ControllerId].mode;
    return E_OK;
}

Std_ReturnType CanIf_SetControllerMode(uint8 ControllerId,
                                       Can_ControllerStateType ControllerMode)
{
    check_controller(ControllerId);
    if (ControllerId == 2u) {
        if (ControllerMode == CAN_CS_SLEEP) {
            record('S');
            if (hold_sleep) {
                return E_OK;
            }
        } else {
            record(ControllerMode == CAN_CS_STOPPED ? 'D' : 'A');
        }
    }
    if (ControllerMode == CAN_CS_SLEEP && ControllerId == 4u && delay_sleep) {
        return E_OK;
    }
    if (ControllerMode == CAN_CS_STOPPED) {
        if (ControllerId == 2u) {
            controllers[2].gate = CANIF_TX_OFFLINE;
        }
        ++controllers[ControllerId].stops;
        if (ControllerId == 4u && reject_stop) {
            return E_NOT_OK;
        }
        controllers[ControllerId].confirmed = FALSE;
    }
    if (ControllerMode == CAN_CS_STARTED) {
        TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, controllers[ControllerId].mode);
        ++controllers[ControllerId].starts;
        /* Only controller 4 can delay or reject a start. */
        if (ControllerId == 4u && !inline_start) {
            return reject_second_start ? E_NOT_OK : E_OK;
        }
    }
    indicate(ControllerId, ControllerMode);
    return E_OK;
}

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
Std_ReturnType CanIf_GetPduMode(uint8 ControllerId, CanIf_PduModeType *mode)
{
    check_controller(ControllerId);
    TEST_ASSERT_NOT_NULL(mode);
    *mode = controllers[ControllerId].gate;
    return E_OK;
}
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

#if (CANSM_SET_BAUDRATE_API) == STD_ON
Std_ReturnType CanIf_SetBaudrate(uint8 ControllerId, uint16 BaudRateConfigID)
{
    TEST_ASSERT_TRUE(ControllerId == 1u || ControllerId == 4u);
    TEST_ASSERT_EQUAL_UINT(1u, baud_changes);
    TEST_ASSERT_EQUAL_HEX16(0x1234u, BaudRateConfigID);
    ++controllers[ControllerId].baud_calls;
    if (controllers[ControllerId].mode == CAN_CS_STOPPED) {
        TEST_ASSERT_TRUE(closed > 0u);
        TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, controllers[1].mode);
        TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, controllers[4].mode);
        return ControllerId == 1u && reject_stopped_baud ? E_NOT_OK : E_OK;
    }
    /* Reject the first direct call. The second must still be attempted. */
    TEST_ASSERT_EQUAL_UINT(0u, closed);
    return ControllerId == 1u ? E_NOT_OK : E_OK;
}
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */

Std_ReturnType CanIf_SetPduMode(uint8 ControllerId,
                                CanIf_PduModeType PduModeRequest)
{
    check_controller(ControllerId);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, controllers[ControllerId].mode);
    if ((reject_online && ControllerId == 4u &&
         PduModeRequest == CANIF_ONLINE) ||
        (reject_rollback && ControllerId == 1u &&
         PduModeRequest == CANIF_TX_OFFLINE) ||
        (reject_passive && ControllerId == 1u &&
         PduModeRequest == CANIF_TX_OFFLINE_ACTIVE) ||
        (reject_silent && ControllerId == 4u &&
         PduModeRequest == CANIF_TX_OFFLINE)) {
        return E_NOT_OK;
    }
    controllers[ControllerId].gate = PduModeRequest;
    if (ControllerId != 2u && PduModeRequest == CANIF_ONLINE) {
        ++online;
    }
    return E_OK;
}

void BswM_CanSM_CurrentState(NetworkHandleType Network,
                             CanSM_BswMCurrentStateType CurrentState)
{
    if (Network == 7u) {
        return;
    }
    TEST_ASSERT_EQUAL_UINT8(CANSM_NETWORK_HANDLE, Network);
    if (CurrentState == CANSM_BSWM_SILENT_COMMUNICATION) {
        ++silent_entries;
    }
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    if (CurrentState == CANSM_BSWM_CHANGE_BAUDRATE) {
        ++baud_changes;
    }
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    if (CurrentState == CANSM_BSWM_BUS_OFF) {
        TEST_ASSERT_EQUAL_UINT(0u, fault_order);
        fault_order = 1u;
    }
}

void ComM_CanSM_ModeIndication(NetworkHandleType Channel, ComM_ModeType ComMode)
{
    if (Channel == 7u) {
        if (ComMode == COMM_FULL_COMMUNICATION) {
            ++peer_full;
        } else if (ComMode == COMM_NO_COMMUNICATION) {
            ++peer_closed;
        }
        return;
    }
    TEST_ASSERT_EQUAL_UINT8(CANSM_NETWORK_HANDLE, Channel);
    if (ComMode == COMM_SILENT_COMMUNICATION) {
        TEST_ASSERT_EQUAL_UINT(1u, fault_order);
        fault_order = 2u;
    }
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
    hold_clear = hold_normal = hold_sleep = hold_check = FALSE;
    steps = available = peer_closed = 0u;
    reject_passive = FALSE;
    reject_stop = FALSE;
    reject_silent = FALSE;
    reject_refresh = FALSE;
    reject_online = FALSE;
    reject_rollback = FALSE;
    silent_entries = 0u;
    delay_sleep = FALSE;
    inline_start = FALSE;
    reject_second_start = FALSE;
    for (uint8 id = 0u; id < 5u; ++id) {
        controllers[id] =
            (test_controller){ .mode = CAN_CS_STOPPED, .gate = CANIF_OFFLINE };
    }
    failed[1] = failed[2] = passed[1] = passed[2] = 0u;
    reject_dem = FALSE;
    delay_calls = peer_full = fault_order = 0u;
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    reject_stopped_baud = FALSE;
    baud_changes = 0u;
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    delay = CANSM_BUSOFF_CONFIGURED;
    online = 0u;
    full = 0u;
    closed = 0u;
    CanSM_Init(NULL_PTR);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, closed);
    TEST_ASSERT_EQUAL_STRING("CNBSK", trace);
    steps = 0u;
    request(COMM_FULL_COMMUNICATION);
}

void tearDown(void)
{
    hold_clear = hold_normal = hold_sleep = hold_check = FALSE;
    reject_stop = FALSE;
    delay_sleep = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(7u, COMM_NO_COMMUNICATION));
    request(COMM_NO_COMMUNICATION);
    CanSM_MainFunction();
    check_mode(COMM_NO_COMMUNICATION);
    CanSM_DeInit();
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static void test_timing_lower_bounds(void)
{
    /* A signed period can be negative after derivation. A wider signed
     * retry setting can pass an unsigned upper bound on its own. */
    TEST_ASSERT_EQUAL_INT(0, CANSM_TIMING_MINIMA_MET(0 - 1, 0u, 0u));
    TEST_ASSERT_EQUAL_INT(0, CANSM_TIMING_MINIMA_MET(0u, 0u, 0u));
    TEST_ASSERT_EQUAL_INT(0, CANSM_TIMING_MINIMA_MET(1u, -1LL, 0u));
    TEST_ASSERT_EQUAL_INT(0, CANSM_TIMING_MINIMA_MET(1u, 0u, -1LL));
    TEST_ASSERT_EQUAL_INT(1, CANSM_TIMING_MINIMA_MET(1u, 0u, 0u));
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
    TEST_ASSERT_EQUAL_UINT(1u, controllers[1].starts);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[4].starts);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

static void check_stalled_start(void)
{
    /* 15 ms at 10 ms per tick rounds up. Initial request at T0, two
     * repeats at T2 and T4, then the first excess attempt at T6. */
    for (unsigned tick = 0u; tick <= 8u; ++tick) {
        CanSM_MainFunction();
        TEST_ASSERT_EQUAL_UINT(1u, controllers[1].starts);
        TEST_ASSERT_EQUAL_UINT(1u + tick / 2u, controllers[4].starts);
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
    TEST_ASSERT_EQUAL_UINT(6u, controllers[4].starts);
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
    TEST_ASSERT_EQUAL_UINT(5u, controllers[4].starts);
}

static void test_latest_request_and_late_indication(void)
{
    CanSM_MainFunction();
    request(COMM_NO_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanSM_RequestComMode(CANSM_NETWORK_HANDLE, 0xFFu));
#if (CANSM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanSM_RequestComMode(0u, COMM_FULL_COMMUNICATION));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, CanSM_GetCurrentComMode(CANSM_NETWORK_HANDLE, NULL_PTR));
#endif /* (CANSM_DEV_ERROR_DETECT) == STD_OFF */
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

static void tick(unsigned count)
{
    for (unsigned i = 0u; i < count; ++i) {
        CanSM_MainFunction();
    }
}

static void fault(uint8 id)
{
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, controllers[id].mode);
    controllers[id].mode = CAN_CS_STOPPED;
    controllers[id].confirmed = FALSE;
    CanSM_ControllerBusOff(id);
    CanSM_MainFunction();
}

static void test_full_replaces_partial_silent(void)
{
    inline_start = TRUE;
    CanSM_MainFunction();
    reject_silent = TRUE;
    request(COMM_SILENT_COMMUNICATION);
    tick(2u);
    check_mode(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(1u, silent_entries);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[1].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[4].gate);
    reject_silent = FALSE;
    request(COMM_FULL_COMMUNICATION);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[1].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[4].gate);
}

static void test_failed_refresh_cannot_skip_stop(void)
{
    inline_start = TRUE;
    reject_refresh = TRUE;
    CanSM_MainFunction();
    reject_refresh = FALSE;
    TEST_ASSERT_EQUAL_UINT(1u, controllers[4].stops);
    check_mode(COMM_FULL_COMMUNICATION);
}

static void test_failed_rollback_blocks_full_entry(void)
{
    inline_start = TRUE;
    reject_online = TRUE;
    reject_rollback = TRUE;
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[1].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    reject_online = FALSE;
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    /* The failed rollback left only controller 1 eligible for passive mode. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(TRUE));
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE_ACTIVE, controllers[1].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    CanSM_MainFunction();
    check_mode(COMM_NO_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(0u, full);
    TEST_ASSERT_EQUAL_UINT(1u, online);
    reject_rollback = FALSE;
    CanSM_MainFunction();
    check_mode(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(1u, full);
}

static void test_retry_block_while_stop_waits(void)
{
    inline_start = TRUE;
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(TRUE));
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    CanSM_MainFunction();
    reject_silent = TRUE;
    reject_stop = TRUE;
    request(COMM_NO_COMMUNICATION);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, controllers[4].stops);
    reject_silent = FALSE;
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    /* Switching back to active must not cancel the next Tx block retry. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(FALSE));
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[1].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[4].gate);
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[4].stops);
    reject_stop = FALSE;
    CanSM_MainFunction();
    check_mode(COMM_NO_COMMUNICATION);
}

static void test_peer_stop_and_independent_checks(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(7u, COMM_FULL_COMMUNICATION));
    CanSM_MainFunction();
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, peer_full);
    reject_stop = TRUE;
    fault(1u);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[1].starts);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[4].stops);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[2].stops);
    TEST_ASSERT_EQUAL_UINT(1u, failed[1]);
    TEST_ASSERT_EQUAL_UINT(0u, failed[2]);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, controllers[2].mode);
    check_mode(COMM_SILENT_COMMUNICATION);
    reject_stop = FALSE;
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(3u, controllers[4].stops);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[1].starts);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    tick(2u);
    /* The timer elapsed, but the second start needed a retry. */
    TEST_ASSERT_EQUAL_UINT(1u, full);
    TEST_ASSERT_EQUAL_UINT(3u, controllers[4].starts);
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[2].gate);
    TEST_ASSERT_EQUAL_UINT(1u, passed[2]);
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, full);
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[4].gate);
    controllers[1].confirmed = TRUE;
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
    tick(6u);
    TEST_ASSERT_EQUAL_UINT(0u, passed[1]);
    controllers[4].confirmed = TRUE;
#else
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(0u, passed[1]);
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, passed[1]);
    fault(2u);
    TEST_ASSERT_EQUAL_UINT(1u, failed[2]);
    TEST_ASSERT_EQUAL_UINT(1u, peer_full);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(2u, peer_full);
    TEST_ASSERT_EQUAL_UINT(2u, full);
    TEST_ASSERT_EQUAL_UINT(1u, delay_calls);

    /* Silent restart reports only the failure, without enabling traffic. */
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanSM_RequestComMode(7u, COMM_SILENT_COMMUNICATION));
    CanSM_MainFunction();
    fault(2u);
    tick(5u);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, controllers[2].mode);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[2].gate);
    TEST_ASSERT_EQUAL_UINT(2u, failed[2]);
    TEST_ASSERT_EQUAL_UINT(1u, passed[2]);
    TEST_ASSERT_EQUAL_UINT(2u, peer_full);
}

static void check_delays_and_refault(void)
{
    CanSM_MainFunction();
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    /* First fault uses L1. Two further faults use L2 without a pass. */
    for (unsigned i = 0u; i < 3u; ++i) {
        fault(4u);
        indicate(4u, CAN_CS_STARTED);
        tick(i == 0u ? 1u : 3u);
        check_mode(COMM_SILENT_COMMUNICATION);
        CanSM_MainFunction();
        check_mode(COMM_FULL_COMMUNICATION);
    }
    TEST_ASSERT_EQUAL_UINT(0u, passed[1]);
    controllers[1].confirmed = controllers[4].confirmed = TRUE;
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(1u, passed[1]);
    fault(4u);
    indicate(4u, CAN_CS_STARTED);
    tick(2u);
    check_mode(COMM_FULL_COMMUNICATION);

    delay = 3u;
    fault(1u);
    indicate(4u, CAN_CS_STARTED);
    tick(2u);
    check_mode(COMM_SILENT_COMMUNICATION);
    CanSM_MainFunction();
    check_mode(COMM_FULL_COMMUNICATION);
    delay = 0u;
    inline_start = TRUE;
    fault(4u);
    check_mode(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(6u, delay_calls);
    TEST_ASSERT_EQUAL_UINT(6u, failed[1]);
}

static void test_delays_and_refault(void)
{
    check_delays_and_refault();
}

static void test_recovery_when_dem_rejects_reports(void)
{
    reject_dem = TRUE;
    check_delays_and_refault();
}

static void test_shutdown_cancels_delayed_restart(void)
{
    CanSM_MainFunction();
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    fault(1u);
    request(COMM_NO_COMMUNICATION);
    CanSM_MainFunction();
    CanSM_ControllerModeIndication(4u, CAN_CS_STARTED);
    tick(6u);
    check_mode(COMM_NO_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(1u, full);
    TEST_ASSERT_EQUAL_UINT(2u, online);
    TEST_ASSERT_EQUAL_UINT(0u, passed[1]);
    TEST_ASSERT_EQUAL_UINT(1u, failed[1]);
}

/* Hold one sleep indication so the wake trigger interrupts PRE_NOCOM. */
static void interrupt_shutdown(void)
{
    delay_sleep = TRUE;
    request(COMM_NO_COMMUNICATION);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, controllers[1].mode);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, controllers[4].mode);
    delay_sleep = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_StartWakeupSource(CANSM_NETWORK_HANDLE));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, controllers[1].mode);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, controllers[4].mode);
}

static void test_late_start_during_shutdown(void)
{
    /* Controller 4 has accepted START but has not indicated it yet. */
    CanSM_MainFunction();
    delay_sleep = TRUE;
    request(COMM_NO_COMMUNICATION);
    CanSM_MainFunction();
    const unsigned stops = controllers[4].stops;
    indicate(4u, CAN_CS_STARTED);
    delay_sleep = FALSE;
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(stops + 1u, controllers[4].stops);
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, controllers[4].mode);
    TEST_ASSERT_EQUAL_UINT(1u, closed);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

static void test_late_sleep_during_wakeup(void)
{
    inline_start = TRUE;
    CanSM_MainFunction();
    inline_start = FALSE;
    interrupt_shutdown();

    /* The interrupted sleep can still complete during a pending start. */
    inline_start = TRUE;
    indicate(4u, CAN_CS_SLEEP);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, controllers[4].mode);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[1].starts);

    /* A stale sleep in the receive window must also rearm validation. */
    indicate(4u, CAN_CS_SLEEP);
    reject_stop = TRUE;
    tick(2u);
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, controllers[4].mode);
    reject_stop = FALSE;
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, controllers[4].mode);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_UINT(1u, full);
    TEST_ASSERT_EQUAL_UINT(0u, closed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_StopWakeupSource(CANSM_NETWORK_HANDLE));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, controllers[4].mode);
}

static void test_wakeup_during_shutdown(void)
{
    inline_start = TRUE;
    CanSM_MainFunction();
    inline_start = FALSE;
    interrupt_shutdown();
    /* A duplicate trigger must not reset the delayed controller's retry. */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_StartWakeupSource(CANSM_NETWORK_HANDLE));
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(3u, controllers[4].starts);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[1].starts);
    TEST_ASSERT_EQUAL_UINT(1u, full);
    TEST_ASSERT_EQUAL_UINT(0u, closed);
    indicate(4u, CAN_CS_STARTED);
    tick(2u);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_UINT(2u, online);

    /* Full must traverse PRE_FULLCOM and await a fresh pair of starts. */
    request(COMM_FULL_COMMUNICATION);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(3u, controllers[1].starts);
    TEST_ASSERT_EQUAL_UINT(4u, controllers[4].starts);
    TEST_ASSERT_EQUAL_UINT(2u, online);
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, full);
    TEST_ASSERT_EQUAL_UINT(4u, online);
    TEST_ASSERT_EQUAL_UINT(0u, closed);

    interrupt_shutdown();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_StopWakeupSource(CANSM_NETWORK_HANDLE));
    CanSM_MainFunction();
    CanSM_ControllerModeIndication(4u, CAN_CS_STARTED);
    tick(3u);
    check_mode(COMM_NO_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(1u, closed);
    TEST_ASSERT_EQUAL_UINT(4u, online);
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, controllers[4].mode);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

static void test_wakeup_after_rejected_stop(void)
{
    inline_start = TRUE;
    CanSM_MainFunction();
    reject_stop = TRUE;
    request(COMM_NO_COMMUNICATION);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, controllers[4].mode);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_StartWakeupSource(CANSM_NETWORK_HANDLE));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[1].starts);
    /* Full exits even an unfinished validation without opening Tx early. */
    reject_stop = FALSE;
    request(COMM_FULL_COMMUNICATION);
    CanSM_MainFunction();
    check_mode(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(2u, full);
    TEST_ASSERT_EQUAL_UINT(0u, closed);
}

static void test_pn_sleep_and_flag_timeout(void)
{
    inline_start = TRUE;
    CanSM_ConfirmPnAvailability(6u);
    TEST_ASSERT_EQUAL_UINT(1u, available);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(7u, COMM_FULL_COMMUNICATION));
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_STRING("NDA", trace);
    steps = 0u;
    hold_clear = hold_normal = hold_sleep = hold_check = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(7u, COMM_NO_COMMUNICATION));
    CanSM_MainFunction();
    CanSM_CheckTransceiverWakeFlagIndication(6u);
    tick(2u);
    TEST_ASSERT_EQUAL_STRING("CC", trace);
    hold_clear = FALSE;
    CanSM_ClearTrcvWufFlagIndication(6u);
    CanSM_MainFunction();
    CanSM_TransceiverModeIndication(6u, CANTRCV_TRCVMODE_SLEEP);
    CanSM_TransceiverModeIndication(6u, CANTRCV_TRCVMODE_STANDBY);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_STRING("CCDN", trace);
    hold_normal = FALSE;
    CanSM_TransceiverModeIndication(6u, CANTRCV_TRCVMODE_NORMAL);
    tick(2u);
    TEST_ASSERT_EQUAL_STRING("CCDNBS", trace);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_STRING("CCDNBSK", trace);
    TEST_ASSERT_EQUAL_UINT(0u, peer_closed);
    CanSM_CheckTransceiverWakeFlagIndication(6u);
    CanSM_MainFunction();
    hold_sleep = FALSE;
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_STRING("CCDNBSKCNBSK", trace);
    TEST_ASSERT_EQUAL_UINT(0u, peer_closed);
    CanSM_CheckTransceiverWakeFlagIndication(6u);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, peer_closed);
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, controllers[2].mode);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

static void test_pn_missing_sleep_indication(void)
{
    inline_start = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(7u, COMM_FULL_COMMUNICATION));
    CanSM_MainFunction();
    hold_sleep = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(7u, COMM_NO_COMMUNICATION));
    /* Each failed cycle takes two wait ticks and a new clear step. */
    tick(9u);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT8(CANSM_E_MODE_REQUEST_TIMEOUT,
                            host_det_get(0u)->error_id);
    TEST_ASSERT_EQUAL_UINT(0u, peer_closed);
    hold_sleep = FALSE;
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(1u, peer_closed);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
}

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
static void test_passive_uses_each_controller_gate(void)
{
    inline_start = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(7u, COMM_FULL_COMMUNICATION));
    CanSM_MainFunction();
    /* One controller is blocked even though both networks are Full. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(4u, CANIF_TX_OFFLINE));
    reject_passive = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanSM_SetEcuPassive(TRUE));
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[1].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE_ACTIVE, controllers[2].gate);
    reject_passive = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(TRUE));
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE_ACTIVE, controllers[1].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE_ACTIVE, controllers[2].gate);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(FALSE));
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[1].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[2].gate);
    TEST_ASSERT_EQUAL_UINT(1u, full);
    TEST_ASSERT_EQUAL_UINT(1u, peer_full);
}
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

static void test_tx_timeout_restarts_one_network(void)
{
    inline_start = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(7u, COMM_FULL_COMMUNICATION));
    CanSM_MainFunction();
    CanSM_TxTimeoutException(7u);
    tick(3u);
    /* A trigger during BUS_OFF_CHECK cannot survive into NO_BUS_OFF. */
    TEST_ASSERT_EQUAL_UINT(1u, controllers[2].starts);
    TEST_ASSERT_EQUAL_UINT(1u, passed[2]);
    steps = 0u;
    CanSM_TxTimeoutException(7u);
    CanSM_TxTimeoutException(7u);
    TEST_ASSERT_EQUAL_UINT(0u, steps);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_STRING("DA", trace);
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, controllers[2].gate);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[1].starts);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[4].starts);
    TEST_ASSERT_EQUAL_UINT(1u, peer_full);
    TEST_ASSERT_EQUAL_UINT(0u, failed[2]);
    /* A second exception is eligible immediately, without a BOR check. */
    CanSM_TxTimeoutException(7u);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_STRING("DADA", trace);
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(1u, passed[2]);

    controllers[1].confirmed = controllers[4].confirmed = TRUE;
    CanSM_MainFunction();
    inline_start = FALSE;
    CanSM_TxTimeoutException(9u);
    tick(3u);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_UINT(2u, online);
    TEST_ASSERT_EQUAL_UINT(3u, controllers[4].starts);
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(4u, online);
    TEST_ASSERT_EQUAL_UINT(1u, full);
    TEST_ASSERT_EQUAL_UINT(0u, delay_calls);
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    inline_start = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetEcuPassive(TRUE));
    CanSM_TxTimeoutException(9u);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(6u, online);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE_ACTIVE, controllers[1].gate);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE_ACTIVE, controllers[4].gate);
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
}

#if (CANSM_SET_BAUDRATE_API) == STD_ON
static void test_partial_baud_change_blocks_restart(void)
{
    inline_start = TRUE;
    CanSM_MainFunction();
    controllers[1].confirmed = controllers[4].confirmed = TRUE;
    tick(3u);
    reject_stopped_baud = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetBaudrate(9u, 0x1234u));
    tick(3u);
    check_mode(COMM_NO_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(1u, closed);
    TEST_ASSERT_EQUAL_UINT(3u, controllers[1].baud_calls);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[1].starts);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[4].starts);

    /* No arrives exactly when the retry could succeed. Do not start
     * either controller until a later Full request resolves the profile. */
    CanSM_MainFunction();
    reject_stopped_baud = FALSE;
    request(COMM_NO_COMMUNICATION);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(3u, controllers[1].baud_calls);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[4].starts);
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, controllers[4].mode);
    reject_stopped_baud = TRUE;
    request(COMM_FULL_COMMUNICATION);
    tick(2u);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, controllers[1].mode);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, controllers[4].mode);
    reject_stopped_baud = FALSE;
    tick(2u);
    check_mode(COMM_FULL_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[1].starts);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[4].starts);
    TEST_ASSERT_EQUAL_UINT(1u, baud_changes);
}

static void test_baud_change_waits_for_all_controllers(void)
{
    inline_start = TRUE;
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetBaudrate(9u, 0x1234u));
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(0u, baud_changes);
    controllers[1].confirmed = controllers[4].confirmed = TRUE;
    CanSM_MainFunction();
    reject_stop = TRUE;
    inline_start = FALSE;
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, controllers[1].baud_calls);
    TEST_ASSERT_EQUAL_UINT(1u, controllers[4].baud_calls);
    TEST_ASSERT_EQUAL_UINT(0u, closed);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    /* Keep the active target even if the next request changes. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanSM_SetBaudrate(9u, 0x4321u));
    reject_stop = FALSE;
    tick(2u);
    check_mode(COMM_NO_COMMUNICATION);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[1].baud_calls);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[4].baud_calls);
    TEST_ASSERT_EQUAL_UINT(1u, closed);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanSM_SetBaudrate(9u, 0x4321u));
    request(COMM_SILENT_COMMUNICATION);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(3u, controllers[4].starts);
    TEST_ASSERT_EQUAL_UINT(2u, controllers[1].starts);
    request(COMM_NO_COMMUNICATION);
    /* Figure 7.10 checks No after the last start indication. */
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(4u, controllers[4].starts);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, controllers[1].mode);
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, controllers[4].gate);
    TEST_ASSERT_EQUAL_UINT(1u, closed);
    indicate(4u, CAN_CS_STARTED);
    CanSM_MainFunction();
    check_mode(COMM_NO_COMMUNICATION);
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, controllers[1].mode);
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, controllers[4].mode);
    TEST_ASSERT_EQUAL_UINT(1u, full);
    TEST_ASSERT_EQUAL_UINT(2u, closed);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */

int main(void)
{
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    RUN_TEST(test_partial_baud_change_blocks_restart);
    RUN_TEST(test_baud_change_waits_for_all_controllers);
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    RUN_TEST(test_partial_and_duplicate_indications);
    RUN_TEST(test_rejected_request);
    RUN_TEST(test_missing_indication);
    RUN_TEST(test_latest_request_and_late_indication);
    RUN_TEST(test_full_replaces_partial_silent);
    RUN_TEST(test_failed_refresh_cannot_skip_stop);
    RUN_TEST(test_failed_rollback_blocks_full_entry);
    RUN_TEST(test_retry_block_while_stop_waits);
    RUN_TEST(test_peer_stop_and_independent_checks);
    RUN_TEST(test_delays_and_refault);
    RUN_TEST(test_recovery_when_dem_rejects_reports);
    RUN_TEST(test_shutdown_cancels_delayed_restart);
    RUN_TEST(test_late_start_during_shutdown);
    RUN_TEST(test_late_sleep_during_wakeup);
    RUN_TEST(test_wakeup_during_shutdown);
    RUN_TEST(test_wakeup_after_rejected_stop);
    RUN_TEST(test_pn_sleep_and_flag_timeout);
    RUN_TEST(test_pn_missing_sleep_indication);
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_passive_uses_each_controller_gate);
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    RUN_TEST(test_tx_timeout_restarts_one_network);
    RUN_TEST(test_timing_lower_bounds);
    return UNITY_END();
}
