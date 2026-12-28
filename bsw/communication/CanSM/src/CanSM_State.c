/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file CanSM_State.c
 * @brief Advance CAN networks from the scheduled host task.
 */

#include "SchM_CanSM.h"
#include "CanSM.h"
#include "CanSM_Cfg.h"
#include "CanSM_Internal.h"
#include "CanSM_NetworkConfig.h"

#include "BswM_CanSM.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "ComStack_Types.h"
#include "Can_GeneralTypes.h"
#include "ComM.h"
#include "Det.h"
#include "Rte_ComM_Type.h"
#include "Std_Types.h"

#ifdef CANSM_TRCV_HEADER
#include CANSM_TRCV_HEADER
#endif /* defined(CANSM_TRCV_HEADER) */
#ifdef CANSM_TX_DRAIN_HEADER
#include CANSM_TX_DRAIN_HEADER /* IWYU pragma: keep */
#endif                         /* defined(CANSM_TX_DRAIN_HEADER) */
#ifdef CANSM_GET_BUS_OFF_DELAY_HEADER
#include CANSM_GET_BUS_OFF_DELAY_HEADER /* IWYU pragma: keep */
#endif /* defined(CANSM_GET_BUS_OFF_DELAY_HEADER) */
#if (CANSM_DEM_SUPPORT) == STD_ON
#include "Dem.h"
#endif /* (CANSM_DEM_SUPPORT) == STD_ON */

#define CANSM_SID_MAIN_FUNCTION 0x05u

_Static_assert(
    CANSM_TIMING_MINIMA_MET(CANSM_MAIN_FUNCTION_PERIOD_MS,
                            CANSM_MODE_REQUEST_REPETITION_TIME_MS,
                            CANSM_MODE_REQUEST_REPETITION_MAX),
    "CanSM requires a positive period and nonnegative retry settings");
_Static_assert(((CANSM_MODE_REQUEST_REPETITION_TIME_MS) <= 65535u) &&
                   ((CANSM_MODE_REQUEST_REPETITION_MAX) <= 255u),
               "Invalid CanSM repetition settings");

#define CANSM_START_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

/* Count the first millisecond separately. This preserves zero delay
 * and avoids adding a possibly large period to the input. */
static uint16 CanSM_Ticks(uint16 ms)
{
    uint16 ticks = 0u;
    if (ms != 0u) {
        const uint16 remainingMs = (uint16)(ms - 1u);
        ticks = (uint16)((remainingMs / (CANSM_MAIN_FUNCTION_PERIOD_MS)) + 1u);
    }
    return ticks;
}

static void CanSM_BeginStep(CanSM_NetworkType *net, CanSM_PhaseType phase)
{
    net->Phase = phase;
#if (CANSM_TRCV_SUPPORT) == STD_ON
    net->TrcvRequest = (CanSM_RequestType){ 0 };
    net->TrcvIndicated = FALSE;
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        CanSM_ControllerType *controller = &net->Controllers[i];
        CanSM_RequestType next = { 0 };
#if (CANSM_TRCV_SUPPORT) == STD_ON
        /* Checking the wake flag does not complete a failed sleep request.
         * Carry its retry count until sleep succeeds or wakeup intervenes. */
        if ((phase == CANSM_CHECK_TIMEOUT) &&
            (controller->Mode != CAN_CS_SLEEP)) {
            controller->SleepAttempts = controller->Request.Attempts;
        } else if (phase == CANSM_SLEEPING) {
            next.Attempts = controller->SleepAttempts;
            controller->SleepAttempts = 0u;
        } else if (phase == CANSM_UP_NORMAL) {
            controller->SleepAttempts = 0u;
        } else {
            /* Keep the saved sleep attempts across intermediate steps. */
        }
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
        controller->Request = next;

        /* Refresh once at transition entry. Can_Init has no indication
         * and a late stop may belong to an earlier shutdown. Never poll
         * to complete a request (SWS_CanSM_00466, SWS_CanSM_00493). */
        if ((phase == CANSM_STOPPING) || (phase == CANSM_WAKING)) {
            Can_ControllerStateType mode;
            if (CanIf_GetControllerMode(controller->Id, &mode) != E_OK) {
                /* Require a fresh stop. A known running controller still
                 * needs its Tx gate closed while the stop is pending. */
                mode = (controller->Mode == CAN_CS_STARTED) ? CAN_CS_STARTED
                                                            : CAN_CS_UNINIT;
            }
            CanSM_UpdateMode(controller, mode);
        }
    }
}

static boolean CanSM_RequestDue(CanSM_RequestType *request)
{
    if (request->WaitTicks > 0u) {
        --request->WaitTicks;
        if (request->WaitTicks > 0u) {
            return FALSE;
        }
    }

    /* Arm the wait before calling out. The initial attempt is not a retry.
     * Report once per stalled step and continue at the configured interval
     * until the indication arrives (SWS_CanSM_00385). */
    const uint16 attemptLimit = (CANSM_MODE_REQUEST_REPETITION_MAX) + 1u;
    request->WaitTicks = CanSM_Ticks(CANSM_MODE_REQUEST_REPETITION_TIME_MS);
    if (request->Attempts == attemptLimit) {
        (void)Det_ReportRuntimeError(CANSM_MODULE_ID, 0u,
                                     CANSM_SID_MAIN_FUNCTION,
                                     CANSM_E_MODE_REQUEST_TIMEOUT);
    }
    if (request->Attempts <= attemptLimit) {
        ++request->Attempts;
    }
    return TRUE;
}

static boolean CanSM_ReachMode(CanSM_ControllerType *controller,
                               Can_ControllerStateType target)
{
    if (controller->Mode == target) {
        return TRUE;
    }
    CanSM_RequestType *request = &controller->Request;
    if (!CanSM_RequestDue(request)) {
        return FALSE;
    }
    request->Accepted = CanIf_SetControllerMode(controller->Id, target) == E_OK;
    return request->Accepted && (controller->Mode == target);
}

static boolean CanSM_ReachAll(const CanSM_NetworkType *net,
                              Can_ControllerStateType target)
{
    boolean complete = TRUE;

    /* Request every lagging controller even while another is waiting. */
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        CanSM_ControllerType *controller = &net->Controllers[i];
        /* Late indications can reverse the required transition. STARTED
         * and SLEEP must pass through STOPPED in either direction
         * (SWS_Can_00405, SWS_Can_00411). */
        if (((target == CAN_CS_STARTED) &&
             (controller->Mode == CAN_CS_SLEEP)) ||
            ((target == CAN_CS_SLEEP) &&
             (controller->Mode == CAN_CS_STARTED))) {
            if (!CanSM_ReachMode(controller, CAN_CS_STOPPED)) {
                complete = FALSE;
                continue;
            }
        }
        if (!CanSM_ReachMode(controller, target)) {
            complete = FALSE;
        }
    }
    return complete;
}

#if (CANSM_SET_BAUDRATE_API) == STD_ON
static boolean CanSM_ApplyBaudrate(const CanSM_NetworkType *net)
{
    boolean complete = TRUE;
    /* Even after a rejection, try every controller (SWS_CanSM_00639). */
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        if (CanIf_SetBaudrate(net->Controllers[i].Id, net->BaudTarget) !=
            E_OK) {
            complete = FALSE;
        }
    }
    return complete;
}
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */

/* A rejected profile may have changed only part of the network. Even
 * after shutdown or bus-off, retry it while all controllers are stopped. */
static boolean CanSM_StartAll(CanSM_NetworkType *net)
{
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    if (net->BaudUnresolved) {
        if (net->BaudRetryTicks > 0u) {
            return FALSE;
        }
        if (!CanSM_ApplyBaudrate(net)) {
            net->BaudRetryTicks =
                CanSM_Ticks(CANSM_MODE_REQUEST_REPETITION_TIME_MS);
            return FALSE;
        }
        net->BaudUnresolved = FALSE;
    }
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    return CanSM_ReachAll(net, CAN_CS_STARTED);
}

static void CanSM_BlockTx(CanSM_ControllerType *controller)
{
    controller->TxBlockPending =
        CanIf_SetPduMode(controller->Id, CANIF_TX_OFFLINE) != E_OK;
}

static boolean CanSM_SetPdus(const CanSM_NetworkType *net,
                             CanIf_PduModeType mode)
{
    boolean complete = TRUE;
    const uint32 count = net->Config->ControllerCount;
    /* Finish an earlier rollback before enabling any peer. */
    for (uint32 i = 0u; i < count; ++i) {
        if (net->Controllers[i].TxBlockPending) {
            complete = FALSE;
        }
    }
    if (complete) {
        for (uint32 i = 0u; i < count; ++i) {
            if (CanIf_SetPduMode(net->Controllers[i].Id, mode) != E_OK) {
                complete = FALSE;
                if (mode != CANIF_TX_OFFLINE) {
                    break;
                }
            }
        }
        if (!complete && (mode != CANIF_TX_OFFLINE)) {
            for (uint32 i = 0u; i < count; ++i) {
                CanSM_BlockTx(&net->Controllers[i]);
            }
        }
    }
    return complete;
}

#if defined(CANSM_TX_DRAIN) || defined(CANSM_CONTROLLER_TX_DRAIN)
/* Visit all members even when one still has a pending frame. A replacement
 * Full request must release every hold on this network and no other. */
static boolean CanSM_Drain(const CanSM_NetworkType *net, boolean drain)
{
#ifdef CANSM_CONTROLLER_TX_DRAIN
    boolean ready = TRUE;
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        if (!CANSM_CONTROLLER_TX_DRAIN(net->Controllers[i].Id, drain)) {
            ready = FALSE;
        }
    }
    return ready;
#else
    (void)net;
    return CANSM_TX_DRAIN(drain);
#endif /* defined(CANSM_CONTROLLER_TX_DRAIN) */
}
#endif /* CanSM Tx drain */

static void CanSM_BlockRunning(const CanSM_NetworkType *net)
{
#if defined(CANSM_TX_DRAIN) || defined(CANSM_CONTROLLER_TX_DRAIN)
    /* Hold new writes without suppressing a pending confirmation if the
     * stop is rejected. An accepted host stop cancels the frame inline. */
    if (!CanSM_Drain(net, TRUE)) {
        return;
    }
#endif /* CanSM Tx drain */
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        CanSM_ControllerType *controller = &net->Controllers[i];
        if ((controller->Mode == CAN_CS_STARTED) &&
            !controller->TxBlockPending) {
            CanSM_BlockTx(controller);
        }
    }
}

#if (CANSM_TRCV_SUPPORT) == STD_ON
/* Only a matching indication may complete a request. Arm the wait first
 * because CanIf can call back before returning (Figure 7.4). */
static boolean CanSM_ReachTransceiver(CanSM_NetworkType *net)
{
    const uint8 id = net->Config->Transceiver->Id;
    CanSM_RequestType *request = &net->TrcvRequest;
    if (net->TrcvIndicated && request->Accepted) {
        return TRUE;
    }
    if (!CanSM_RequestDue(request)) {
        return FALSE;
    }
    net->TrcvIndicated = FALSE;
    Std_ReturnType result;
    switch (net->Phase) {
    case CANSM_CLEAR_WUF:
        result = CanIf_ClearTrcvWufFlag(id);
        break;
    case CANSM_CHECK_SLEEP:
    case CANSM_CHECK_TIMEOUT:
        result = CanIf_CheckTrcvWakeFlag(id);
        break;
    case CANSM_DOWN_STANDBY:
        result = CanIf_SetTrcvMode(id, CANTRCV_TRCVMODE_STANDBY);
        break;
    default:
        result = CanIf_SetTrcvMode(id, CANTRCV_TRCVMODE_NORMAL);
        break;
    }
    request->Accepted = result == E_OK;
    return request->Accepted && net->TrcvIndicated;
}

/* Only an accepted sleep request with a missing indication takes the
 * timeout branch. Rejected requests use the normal retry policy. */
static boolean CanSM_SleepExpired(const CanSM_NetworkType *net)
{
    boolean expired = FALSE;
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        const CanSM_ControllerType *controller = &net->Controllers[i];
        if (controller->Mode != CAN_CS_SLEEP) {
            if (!controller->Request.Accepted ||
                (controller->Request.WaitTicks > 1u)) {
                return FALSE;
            }
            expired = TRUE;
        }
    }
    return expired;
}
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */

static void CanSM_BeginShutdown(CanSM_NetworkType *net)
{
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    net->BaudPending = FALSE;
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
#if (CANSM_TRCV_SUPPORT) == STD_ON
    const CanSM_TransceiverConfigType *trcv = net->Config->Transceiver;
    CanSM_BeginStep(net, ((trcv != NULL_PTR) && trcv->PnEnabled)
                             ? CANSM_CLEAR_WUF
                             : CANSM_STOPPING);
#else
    CanSM_BeginStep(net, CANSM_STOPPING);
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
    CanSM_BlockRunning(net);
}

static void CanSM_Shutdown(CanSM_NetworkType *net)
{
#if (CANSM_TRCV_SUPPORT) == STD_ON
    const CanSM_TransceiverConfigType *trcv = net->Config->Transceiver;
    const boolean pn = (trcv != NULL_PTR) && trcv->PnEnabled;
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
    if (!CanSM_ShuttingDown(net->Phase)) {
        CanSM_BeginShutdown(net);
        BswM_CanSM_CurrentState(net->Config->Handle,
                                CANSM_BSWM_NO_COMMUNICATION);
    }
#if (CANSM_TRCV_SUPPORT) == STD_ON
    /* Both initial entry and a sleep timeout clear the flag only on PN
     * networks. Other networks go straight to controller stop. */
    if (pn && (net->Phase == CANSM_CLEAR_WUF)) {
        if (!CanSM_ReachTransceiver(net)) {
            return;
        }
        CanSM_BeginStep(net, CANSM_STOPPING);
    }
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
    if (net->Phase == CANSM_STOPPING) {
        if (!CanSM_ReachAll(net, CAN_CS_STOPPED)) {
            return;
        }
#if (CANSM_TRCV_SUPPORT) == STD_ON
        CanSM_BeginStep(net, pn ? CANSM_DOWN_NORMAL : CANSM_SLEEPING);
#else
        CanSM_BeginStep(net, CANSM_SLEEPING);
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
    }
#if (CANSM_TRCV_SUPPORT) == STD_ON
    /* A PN transceiver enters standby before controller sleep. An
     * ordinary transceiver follows sleep instead (Figures 7.4 and 7.5). */
    if ((net->Phase == CANSM_SLEEPING) && pn && CanSM_SleepExpired(net)) {
        CanSM_BeginStep(net, CANSM_CHECK_TIMEOUT);
    }
    if ((net->Phase == CANSM_SLEEPING) && (trcv != NULL_PTR) && !pn) {
        if (!CanSM_ReachAll(net, CAN_CS_SLEEP)) {
            return;
        }
        CanSM_BeginStep(net, CANSM_DOWN_NORMAL);
    }
    if (net->Phase == CANSM_DOWN_NORMAL) {
        if (!CanSM_ReachTransceiver(net)) {
            return;
        }
        CanSM_BeginStep(net, CANSM_DOWN_STANDBY);
    }
    if (net->Phase == CANSM_DOWN_STANDBY) {
        if (!CanSM_ReachTransceiver(net)) {
            return;
        }
        if (pn) {
            CanSM_BeginStep(net, CANSM_SLEEPING);
        }
    }
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
    if (net->Phase == CANSM_SLEEPING) {
        if (!CanSM_ReachAll(net, CAN_CS_SLEEP)) {
            return;
        }
    }
#if (CANSM_TRCV_SUPPORT) == STD_ON
    if (pn) {
        if (net->Phase == CANSM_SLEEPING) {
            CanSM_BeginStep(net, CANSM_CHECK_SLEEP);
        }
        if (!CanSM_ReachTransceiver(net)) {
            return;
        }
        if (net->Phase == CANSM_CHECK_TIMEOUT) {
            /* Re-enter on the next tick even with inline callbacks. */
            CanSM_BeginStep(net, CANSM_CLEAR_WUF);
            return;
        }
    }
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */

    /* EcuM can abort a wakeup without a ComM request (SWS_CanSM_00651). */
    net->Phase = CANSM_NO_COM;
    net->Current = COMM_NO_COMMUNICATION;
    net->Ready = TRUE;
    net->BusOff = FALSE;
    if (net->NoComIndicationPending) {
        net->NoComIndicationPending = FALSE;
        ComM_CanSM_ModeIndication(net->Config->Handle, COMM_NO_COMMUNICATION);
    }
}

/* E_TX_ON reverses the two observer calls used on normal Full entry
 * (SWS_CanSM_00516 through SWS_CanSM_00518). */
static void CanSM_EnterFull(CanSM_NetworkType *net, boolean recovered)
{
    const NetworkHandleType handle = net->Config->Handle;
    CanIf_PduModeType mode = CANIF_ONLINE;
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    /* Both initial Full and bus-off recovery honor the ECU request
     * before notifying observers (SWS_CanSM_00647, SWS_CanSM_00648). */
    if (CanSM_EcuPassive) {
        mode = CANIF_TX_OFFLINE_ACTIVE;
    }
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    /* Changing the requested mode must not shorten a Full fault delay. */
    boolean enabled = FALSE;
    if (net->RecoveryTicks == 0u) {
        enabled = CanSM_SetPdus(net, mode);
    }
    if (!enabled) {
        return;
    }
#if defined(CANSM_TX_DRAIN) || defined(CANSM_CONTROLLER_TX_DRAIN)
    /* A Full request can supersede Silent during a gate retry or restart. */
    if (!CanSM_Drain(net, FALSE)) {
        return;
    }
#endif /* CanSM Tx drain */
    net->Phase = CANSM_BUS_OFF_CHECK;
    net->CheckTicks = CanSM_Ticks(net->Config->BorTimeTxEnsuredMs);
    net->Current = COMM_FULL_COMMUNICATION;
    if (recovered) {
        BswM_CanSM_CurrentState(handle, CANSM_BSWM_FULL_COMMUNICATION);
    }
    ComM_CanSM_ModeIndication(handle, COMM_FULL_COMMUNICATION);
    if (!recovered) {
        BswM_CanSM_CurrentState(handle, CANSM_BSWM_FULL_COMMUNICATION);
    }
}

static void CanSM_EnterSilent(CanSM_NetworkType *net)
{
    if (net->Phase != CANSM_ENTERING_SILENT) {
#if defined(CANSM_TX_DRAIN) || defined(CANSM_CONTROLLER_TX_DRAIN)
        /* Normal Full already holds the mailboxes. A restart can reach
         * Silent directly, including after a Tx timeout. */
        if ((net->Phase != CANSM_BUS_OFF_CHECK) &&
            (net->Phase != CANSM_NO_BUS_OFF) && !CanSM_Drain(net, TRUE)) {
            return;
        }
#endif /* CanSM Tx drain */
        net->Phase = CANSM_ENTERING_SILENT;
        BswM_CanSM_CurrentState(net->Config->Handle,
                                CANSM_BSWM_SILENT_COMMUNICATION);
    }
    /* BswM runs before the PDU gates close (SWS_CanSM_00434, SWS_CanSM_00541).
     * Keep every hold through the callback and any rejected gate change. */
    if (!CanSM_SetPdus(net, CANIF_TX_OFFLINE)) {
        return;
    }
#if defined(CANSM_TX_DRAIN) || defined(CANSM_CONTROLLER_TX_DRAIN)
    if (!CanSM_Drain(net, FALSE)) {
        return;
    }
#endif /* CanSM Tx drain */
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    net->BaudPending = FALSE;
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    net->Phase = CANSM_SILENT_COM;
    net->Current = COMM_SILENT_COMMUNICATION;
    ComM_CanSM_ModeIndication(net->Config->Handle, COMM_SILENT_COMMUNICATION);
}

/* WUVALIDATION and PRE_FULLCOM both await stop and start indications
 * from every controller (SWS_CanSM_00627 to SWS_CanSM_00634). */
static void CanSM_BeginStart(CanSM_NetworkType *net)
{
#if (CANSM_TRCV_SUPPORT) == STD_ON
    CanSM_BeginStep(net, (net->Config->Transceiver != NULL_PTR)
                             ? CANSM_UP_NORMAL
                             : CANSM_WAKING);
#else
    CanSM_BeginStep(net, CANSM_WAKING);
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
}

static boolean CanSM_StartControllers(CanSM_NetworkType *net)
{
#if (CANSM_TRCV_SUPPORT) == STD_ON
    if (net->Phase == CANSM_UP_NORMAL) {
        if (!CanSM_ReachTransceiver(net)) {
            return FALSE;
        }
        CanSM_BeginStep(net, CANSM_WAKING);
    }
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
    if (net->Phase == CANSM_WAKING) {
        if (!CanSM_ReachAll(net, CAN_CS_STOPPED)) {
            return FALSE;
        }
        CanSM_BeginStep(net, CANSM_STARTING);
    }
    return CanSM_StartAll(net);
}

static void CanSM_Start(CanSM_NetworkType *net)
{
    if (net->Phase == CANSM_NO_COM) {
        CanSM_BeginStart(net);
    }
    if (net->Phase != CANSM_SILENT_COM) {
        if (!CanSM_StartControllers(net)) {
            return;
        }
    }
    if (net->Requested == COMM_SILENT_COMMUNICATION) {
        CanSM_EnterSilent(net);
    } else if (net->Requested == COMM_FULL_COMMUNICATION) {
        CanSM_EnterFull(net, FALSE);
    } else {
        /* CanSM_Advance handles NoCom through shutdown. */
    }
}

static void CanSM_ValidateWakeup(CanSM_NetworkType *net)
{
    if (net->Wake == CANSM_WAKE_STOP) {
        /* T_STOP_WAKEUP_SOURCE returns to PRE_NOCOM without another
         * BswM indication (Figure 7.1). Drop the old controller waits. */
        net->Wake = CANSM_WAKE_IDLE;
        CanSM_BeginShutdown(net);
        CanSM_Shutdown(net);
        return;
    }
    if (net->Wake == CANSM_WAKE_START) {
        if (net->Phase == CANSM_INITIALIZING) {
            BswM_CanSM_CurrentState(net->Config->Handle,
                                    CANSM_BSWM_NO_COMMUNICATION);
        }
        net->Wake = CANSM_WAKE_VALIDATING;
        CanSM_BeginStart(net);
        CanSM_BlockRunning(net);
    }
    /* Full exits the entire validation state, including its waits. */
    if (net->Requested == COMM_FULL_COMMUNICATION) {
        net->Wake = CANSM_WAKE_IDLE;
        CanSM_BeginStart(net);
        CanSM_Start(net);
    } else if (net->Wake == CANSM_WAKE_VALIDATING) {
        /* An interrupted sleep can leave CanIf offline after restart. */
        if (CanSM_StartControllers(net)) {
            if (CanSM_SetPdus(net, CANIF_TX_OFFLINE)) {
                net->Wake = CANSM_WAKE_WAIT;
            }
        }
    } else {
        /* Stay in CANSM_WAKE_WAIT until Full or a stop request arrives. */
    }
}

/* Count this Full fault before selecting L1/L2. Only a successful
 * check clears the counter (SWS_CanSM_00514, SWS_CanSM_00515). */
static uint16 CanSM_Delay(CanSM_NetworkType *net)
{
    const CanSM_NetworkConfigType *cfg = net->Config;
    if (net->Retries < cfg->BorCounterL1ToL2) {
        ++net->Retries;
    }
#ifdef CANSM_GET_BUS_OFF_DELAY_FUNCTION
    uint8 cycles = CANSM_BUSOFF_CONFIGURED;
    CANSM_GET_BUS_OFF_DELAY_FUNCTION(cfg->Handle, &cycles);
    if (cycles != CANSM_BUSOFF_CONFIGURED) {
        return cycles;
    }
#endif /* defined(CANSM_GET_BUS_OFF_DELAY_FUNCTION) */
    return CanSM_Ticks((net->Retries < cfg->BorCounterL1ToL2)
                           ? cfg->BorTimeL1Ms
                           : cfg->BorTimeL2Ms);
}

static void CanSM_BusOffEvent(CanSM_NetworkType *net)
{
    const NetworkHandleType handle = net->Config->Handle;
    net->BusOff = FALSE;
    if ((net->Phase == CANSM_SILENT_COM) || (net->Phase == CANSM_SILENT_BOR)) {
        CanSM_BeginStep(net, CANSM_SILENT_BOR);
    } else {
        /* E_BUS_OFF precedes peer stops and the restart sequence.
         * CanIf has already failed the affected controller's writes. */
        BswM_CanSM_CurrentState(handle, CANSM_BSWM_BUS_OFF);
        net->Current = COMM_SILENT_COMMUNICATION;
        ComM_CanSM_ModeIndication(handle, COMM_SILENT_COMMUNICATION);
        CanSM_BeginStep(net, CANSM_BOR_STOPPING);
    }
#if (CANSM_DEM_SUPPORT) == STD_ON
    if (net->Config->BusOffEvent != 0u) {
        /* MISRA C:2025 D4.7 deviation per the SWS_BSW_00066 note.
         * Ignore rejection so bus-off recovery starts on schedule. */
        (void)Dem_SetEventStatus(net->Config->BusOffEvent,
                                 DEM_EVENT_STATUS_PREFAILED);
    }
#endif /* (CANSM_DEM_SUPPORT) == STD_ON */
    if (net->Phase == CANSM_BOR_STOPPING) {
        CanSM_BlockRunning(net);
        net->RecoveryTicks = CanSM_Delay(net);
    }
}

/* All peers must stop before any restart (SWS_CanSM_00653).
 * Silent bus-off only restarts the affected controllers. */
static boolean CanSM_RestartControllers(CanSM_NetworkType *net)
{
    if ((net->Phase == CANSM_BOR_STOPPING) ||
        (net->Phase == CANSM_TIMEOUT_STOPPING)) {
        if (!CanSM_ReachAll(net, CAN_CS_STOPPED)) {
            return FALSE;
        }
        CanSM_BeginStep(net, (net->Phase == CANSM_BOR_STOPPING)
                                 ? CANSM_BOR_RESTARTING
                                 : CANSM_TIMEOUT_STARTING);
    }
    return CanSM_StartAll(net) && !net->BusOff;
}

static void CanSM_Recover(CanSM_NetworkType *net)
{
    if (!CanSM_RestartControllers(net)) {
        return;
    }
    if (net->Phase == CANSM_SILENT_BOR) {
        net->Phase = CANSM_SILENT_COM;
    } else if (net->Requested == COMM_SILENT_COMMUNICATION) {
        CanSM_EnterSilent(net);
    } else if (net->Requested == COMM_FULL_COMMUNICATION) {
        net->Phase = CANSM_TX_OFF;
        CanSM_EnterFull(net, TRUE);
    } else {
        /* Leave NoCom to shutdown without re-enabling transmission. */
    }
}

static void CanSM_CheckTransmission(CanSM_NetworkType *net)
{
    if (net->Phase != CANSM_BUS_OFF_CHECK) {
        return;
    }
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
    if (net->Config->BorTxConfirmationPolling) {
        for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
            if (CanIf_GetTxConfirmationState(net->Controllers[i].Id) !=
                CANIF_TX_RX_NOTIFICATION) {
                return;
            }
        }
    }
    const boolean timerPending =
        !net->Config->BorTxConfirmationPolling && (net->CheckTicks != 0u);
#else
    const boolean timerPending = net->CheckTicks != 0u;
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
    if (timerPending) {
        return;
    }

    /* Only G_BUS_OFF_PASSIVE ends a series of consecutive faults. */
    net->Retries = 0u;
    net->Phase = CANSM_NO_BUS_OFF;
#if (CANSM_DEM_SUPPORT) == STD_ON
    if (net->Config->BusOffEvent != 0u) {
        /* MISRA C:2025 D4.7 deviation per the SWS_BSW_00066 note.
         * Ignore rejection and keep the consecutive fault count at zero. */
        (void)Dem_SetEventStatus(net->Config->BusOffEvent,
                                 DEM_EVENT_STATUS_PASSED);
    }
#endif /* (CANSM_DEM_SUPPORT) == STD_ON */
}

/* Restart without bus-off notifications. Restore ONLINE before
 * applying a pending mode change (SWS_CanSM_00578, SWS_CanSM_00582,
 * SWS_CanSM_00655). */
static void CanSM_RecoverTimeout(CanSM_NetworkType *net)
{
    boolean ready = CanSM_RestartControllers(net);
    if (ready) {
        ready = CanSM_SetPdus(net, CANIF_ONLINE);
    }
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    /* Reapply passive mode before the next sender runs. */
    if (ready && CanSM_EcuPassive) {
        ready = CanSM_SetPdus(net, CANIF_TX_OFFLINE_ACTIVE);
    }
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    if (!ready) {
        return;
    }
    if (net->Requested == COMM_SILENT_COMMUNICATION) {
        CanSM_EnterSilent(net);
    } else {
        net->Phase = CANSM_NO_BUS_OFF;
    }
}

#if (CANSM_SET_BAUDRATE_API) == STD_ON
static void CanSM_ChangeBaudrate(CanSM_NetworkType *net)
{
    const NetworkHandleType handle = net->Config->Handle;
    if (net->Phase == CANSM_NO_BUS_OFF) {
        net->BaudTarget = net->BaudRequest;
        net->BaudPending = FALSE;
        BswM_CanSM_CurrentState(handle, CANSM_BSWM_CHANGE_BAUDRATE);
        if (CanSM_ApplyBaudrate(net)) {
            /* No controller restart or intermediate ComM No (Figure 7.10). */
            CanSM_BeginStep(net, CANSM_BAUD_STARTING);
        } else {
            net->BaudUnresolved = TRUE;
            CanSM_BeginStep(net, CANSM_BAUD_STOPPING);
            CanSM_BlockRunning(net);
        }
    }
    if (net->Phase == CANSM_BAUD_STOPPING) {
        if (!CanSM_ReachAll(net, CAN_CS_STOPPED)) {
            return;
        }
        /* E_CHANGE_BAUDRATE orders the indication before the second
         * attempt. The configured ID must exist on every controller
         * (SWS_CanSM_00529, SWS_CanSM_00531). */
        net->Current = COMM_NO_COMMUNICATION;
        ComM_CanSM_ModeIndication(handle, COMM_NO_COMMUNICATION);
        CanSM_BeginStep(net, CANSM_BAUD_STARTING);
    }
    /* No can interrupt a pending profile retry, even on its due tick.
     * Once restart begins, wait for all indications before shutdown. */
    if (net->BaudUnresolved && (net->Requested == COMM_NO_COMMUNICATION)) {
        CanSM_Shutdown(net);
        return;
    }
    if (!CanSM_StartAll(net) || net->BusOff) {
        return;
    }
    /* Re-evaluate requests received while waiting for indications
     * (SWS_CanSM_00432, SWS_CanSM_00433, SWS_CanSM_00542). */
    if (net->Requested == COMM_NO_COMMUNICATION) {
        CanSM_Shutdown(net);
        return;
    }
    if (net->Requested == COMM_SILENT_COMMUNICATION) {
        CanSM_EnterSilent(net);
    } else {
        CanSM_EnterFull(net, FALSE);
    }
}
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */

static void CanSM_Advance(CanSM_NetworkType *net)
{
    if (net->Phase == CANSM_UNINITIALIZED) {
        return;
    }
    /* A rejected block must not delay stop requests or their retries. */
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        CanSM_ControllerType *controller = &net->Controllers[i];
        if (controller->TxBlockPending) {
            CanSM_BlockTx(controller);
        }
    }
    /* A fresh fault wins over a simultaneous check expiry. Count elapsed
     * ticks from the fault, including time spent waiting for restarts. */
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    if (net->BaudRetryTicks > 0u) {
        --net->BaudRetryTicks;
    }
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    if (net->RecoveryTicks > 0u) {
        --net->RecoveryTicks;
    }
    if ((net->Phase == CANSM_BUS_OFF_CHECK) && (net->CheckTicks > 0u)) {
        --net->CheckTicks;
    }
    if (net->Wake != CANSM_WAKE_IDLE) {
        CanSM_ValidateWakeup(net);
        CanSM_CheckTransmission(net);
        return;
    }
    if (net->BusOff) {
        CanSM_BusOffEvent(net);
    }
    if (net->TxTimeout) {
        net->TxTimeout = FALSE;
        /* Silent can still be draining the very write that timed out.
         * No already stops the controllers (SWS_CanSM_00584). */
        if ((net->Phase == CANSM_NO_BUS_OFF) &&
            (net->Requested != COMM_NO_COMMUNICATION)) {
            CanSM_BlockRunning(net);
            CanSM_BeginStep(net, CANSM_TIMEOUT_STOPPING);
        }
    }
#if defined(CANSM_TX_DRAIN) || defined(CANSM_CONTROLLER_TX_DRAIN)
    /* Keep the timeout trigger eligible while draining, even with a
     * queued baud change. A replacement Full request cancels the hold. */
    if (((net->Phase == CANSM_NO_BUS_OFF) ||
         (net->Phase == CANSM_BUS_OFF_CHECK)) &&
        (net->Requested != COMM_NO_COMMUNICATION)) {
        if (!CanSM_Drain(net, net->Requested == COMM_SILENT_COMMUNICATION)) {
            CanSM_CheckTransmission(net);
            return;
        }
    }
#endif /* CanSM Tx drain */
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    if (((net->Phase == CANSM_NO_BUS_OFF) && net->BaudPending) ||
        (net->Phase == CANSM_BAUD_STOPPING) ||
        (net->Phase == CANSM_BAUD_STARTING)) {
        CanSM_ChangeBaudrate(net);
        CanSM_CheckTransmission(net);
        return;
    }
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    if ((net->Phase == CANSM_INITIALIZING) || CanSM_ShuttingDown(net->Phase) ||
        ((net->Phase != CANSM_NO_COM) &&
         (net->Requested == COMM_NO_COMMUNICATION))) {
        CanSM_Shutdown(net);
        return;
    }

    switch (net->Phase) {
    case CANSM_TIMEOUT_STOPPING:
    case CANSM_TIMEOUT_STARTING:
        CanSM_RecoverTimeout(net);
        break;
    case CANSM_BOR_STOPPING:
    case CANSM_BOR_RESTARTING:
    case CANSM_TX_OFF:
    case CANSM_SILENT_BOR:
        CanSM_Recover(net);
        break;
    case CANSM_BUS_OFF_CHECK:
    case CANSM_NO_BUS_OFF:
        if (net->Requested == COMM_SILENT_COMMUNICATION) {
            CanSM_EnterSilent(net);
        }
        break;
    case CANSM_NO_COM:
    case CANSM_SILENT_COM:
        if (net->Requested == COMM_FULL_COMMUNICATION) {
            CanSM_Start(net);
        }
        break;
    case CANSM_ENTERING_SILENT:
    case CANSM_UP_NORMAL:
    case CANSM_WAKING:
    case CANSM_STARTING:
        CanSM_Start(net);
        break;
    default:
        break;
    }
    CanSM_CheckTransmission(net);
}

void CanSM_MainFunction(void)
{
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        CanSM_Advance(&CanSM_Networks[i]);
    }
}

#define CANSM_STOP_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */
