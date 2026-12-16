/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_State.c
 * @brief Advance non-PN CAN networks from the scheduled host task.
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

#ifdef CANSM_TX_DRAIN_HEADER
#include CANSM_TX_DRAIN_HEADER /* IWYU pragma: keep */
#endif                         /* defined(CANSM_TX_DRAIN_HEADER) */
#ifdef CANSM_GET_BUS_OFF_DELAY_HEADER
#include CANSM_GET_BUS_OFF_DELAY_HEADER /* IWYU pragma: keep */
#endif /* defined(CANSM_GET_BUS_OFF_DELAY_HEADER) */
#if CANSM_DEM_SUPPORT == STD_ON
#include "Dem.h"
#endif /* CANSM_DEM_SUPPORT == STD_ON */

#define CANSM_SID_MAIN_FUNCTION 0x05u

_Static_assert(CANSM_MAIN_FUNCTION_PERIOD_MS > 0u, "Invalid host period");
_Static_assert(CANSM_MODE_REQUEST_REPETITION_TIME_MS <= 65535u &&
                   CANSM_MODE_REQUEST_REPETITION_MAX <= 255u,
               "Invalid CanSM repetition settings");

#define CANSM_START_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

/* Round up to whole main function periods without overflowing the sum. */
static uint16 CanSM_Ticks(uint16 ms)
{
    return (uint16)(ms / CANSM_MAIN_FUNCTION_PERIOD_MS +
                    (ms % CANSM_MAIN_FUNCTION_PERIOD_MS != 0u));
}

static void CanSM_BeginStep(CanSM_NetworkType *net, CanSM_PhaseType phase)
{
    net->Phase = phase;
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        CanSM_ControllerType *controller = &net->Controllers[i];
        controller->WaitTicks = 0u;
        controller->Attempts = 0u;

        /* Refresh once at transition entry. Can_Init has no indication
         * and a late stop may belong to an earlier shutdown. Never poll
         * to complete a request (SWS_CanSM_00466, SWS_CanSM_00493). */
        if (phase == CANSM_STOPPING || phase == CANSM_WAKING) {
            controller->Mode = CAN_CS_UNINIT;
            (void)CanIf_GetControllerMode(controller->Id, &controller->Mode);
        }
    }
}

static boolean CanSM_ReachMode(CanSM_ControllerType *controller,
                               Can_ControllerStateType target)
{
    if (controller->Mode == target) {
        return TRUE;
    }
    if (controller->WaitTicks > 0u) {
        --controller->WaitTicks;
        if (controller->WaitTicks > 0u) {
            return FALSE;
        }
    }

    /* Arm the wait before calling out. The initial attempt is not a retry.
     * Report once per stalled step and continue at the configured interval
     * until the indication arrives (SWS_CanSM_00385). */
    controller->WaitTicks = CanSM_Ticks(CANSM_MODE_REQUEST_REPETITION_TIME_MS);
    if (controller->Attempts == CANSM_MODE_REQUEST_REPETITION_MAX + 1u) {
        (void)Det_ReportRuntimeError(CANSM_MODULE_ID, 0u,
                                     CANSM_SID_MAIN_FUNCTION,
                                     CANSM_E_MODE_REQUEST_TIMEOUT);
    }
    if (controller->Attempts <= CANSM_MODE_REQUEST_REPETITION_MAX + 1u) {
        ++controller->Attempts;
    }
    const Std_ReturnType result =
        CanIf_SetControllerMode(controller->Id, target);
    return result == E_OK && controller->Mode == target;
}

static boolean CanSM_ReachAll(CanSM_NetworkType *net,
                              Can_ControllerStateType target)
{
    boolean complete = TRUE;

    /* Request every lagging controller even while another is waiting. */
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        CanSM_ControllerType *controller = &net->Controllers[i];
        /* Late indications can reverse the required transition. STARTED
         * and SLEEP must pass through STOPPED in either direction
         * (SWS_Can_00405, SWS_Can_00411). */
        if (((target == CAN_CS_STARTED && controller->Mode == CAN_CS_SLEEP) ||
             (target == CAN_CS_SLEEP && controller->Mode == CAN_CS_STARTED)) &&
            !CanSM_ReachMode(controller, CAN_CS_STOPPED)) {
            complete = FALSE;
            continue;
        }
        if (!CanSM_ReachMode(controller, target)) {
            complete = FALSE;
        }
    }
    return complete;
}

static boolean CanSM_SetPdus(const CanSM_NetworkType *net,
                             CanIf_PduModeType mode)
{
    boolean complete = TRUE;
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        if (CanIf_SetPduMode(net->Controllers[i].Id, mode) != E_OK) {
            /* Do not leave a partially enabled transmit path. */
            if (mode == CANIF_ONLINE) {
                for (uint32 j = 0u; j < i; ++j) {
                    (void)CanIf_SetPduMode(net->Controllers[j].Id,
                                           CANIF_TX_OFFLINE);
                }
                return FALSE;
            }
            complete = FALSE;
        }
    }
    return complete;
}

static void CanSM_BlockRunning(const CanSM_NetworkType *net)
{
#ifdef CANSM_TX_DRAIN
    /* Hold new writes without suppressing a pending confirmation if the
     * stop is rejected. An accepted host stop cancels the frame inline. */
    if (!CANSM_TX_DRAIN(TRUE)) {
        return;
    }
#endif /* defined(CANSM_TX_DRAIN) */
    for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
        const CanSM_ControllerType *controller = &net->Controllers[i];
        if (controller->Mode == CAN_CS_STARTED) {
            (void)CanIf_SetPduMode(controller->Id, CANIF_TX_OFFLINE);
        }
    }
}

static void CanSM_Shutdown(CanSM_NetworkType *net)
{
    if (net->Phase != CANSM_STOPPING && net->Phase != CANSM_SLEEPING) {
        CanSM_BeginStep(net, CANSM_STOPPING);
        CanSM_BlockRunning(net);
        BswM_CanSM_CurrentState(net->Config->Handle,
                                CANSM_BSWM_NO_COMMUNICATION);
    }
    if (net->Phase == CANSM_STOPPING) {
        if (!CanSM_ReachAll(net, CAN_CS_STOPPED)) {
            return;
        }
        CanSM_BeginStep(net, CANSM_SLEEPING);
    }
    if (!CanSM_ReachAll(net, CAN_CS_SLEEP)) {
        return;
    }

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
    /* Changing the requested mode must not shorten a Full fault delay. */
    if (net->RecoveryTicks != 0u || !CanSM_SetPdus(net, CANIF_ONLINE)) {
        return;
    }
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
        net->Phase = CANSM_ENTERING_SILENT;
        BswM_CanSM_CurrentState(net->Config->Handle,
                                CANSM_BSWM_SILENT_COMMUNICATION);
    }
    if (CanSM_SetPdus(net, CANIF_TX_OFFLINE)) {
        net->Phase = CANSM_SILENT_COM;
        net->Current = COMM_SILENT_COMMUNICATION;
        ComM_CanSM_ModeIndication(net->Config->Handle,
                                  COMM_SILENT_COMMUNICATION);
    }
}

/* WUVALIDATION and PRE_FULLCOM both await stop and start indications
 * from every controller (SWS_CanSM_00627 to SWS_CanSM_00634). */
static boolean CanSM_StartControllers(CanSM_NetworkType *net)
{
    if (net->Phase == CANSM_WAKING) {
        if (!CanSM_ReachAll(net, CAN_CS_STOPPED)) {
            return FALSE;
        }
        CanSM_BeginStep(net, CANSM_STARTING);
    }
    return CanSM_ReachAll(net, CAN_CS_STARTED);
}

static void CanSM_Start(CanSM_NetworkType *net)
{
    if (net->Phase == CANSM_NO_COM) {
        CanSM_BeginStep(net, CANSM_WAKING);
    }
    if (net->Phase != CANSM_SILENT_COM && !CanSM_StartControllers(net)) {
        return;
    }
    if (net->Requested == COMM_SILENT_COMMUNICATION) {
        CanSM_EnterSilent(net);
    } else if (net->Requested == COMM_FULL_COMMUNICATION) {
        CanSM_EnterFull(net, FALSE);
    }
}

static void CanSM_ValidateWakeup(CanSM_NetworkType *net)
{
    if (net->Wake == CANSM_WAKE_STOP) {
        /* T_STOP_WAKEUP_SOURCE returns to PRE_NOCOM without another
         * BswM indication (Figure 7.1). Drop the old controller waits. */
        net->Wake = CANSM_WAKE_IDLE;
        CanSM_BeginStep(net, CANSM_STOPPING);
        CanSM_Shutdown(net);
        return;
    }
    if (net->Wake == CANSM_WAKE_START) {
        if (net->Phase == CANSM_INITIALIZING) {
            BswM_CanSM_CurrentState(net->Config->Handle,
                                    CANSM_BSWM_NO_COMMUNICATION);
        }
        net->Wake = CANSM_WAKE_VALIDATING;
        CanSM_BeginStep(net, CANSM_WAKING);
        CanSM_BlockRunning(net);
    }
    /* Full exits the entire validation state, including its waits. */
    if (net->Requested == COMM_FULL_COMMUNICATION) {
        net->Wake = CANSM_WAKE_IDLE;
        CanSM_BeginStep(net, CANSM_WAKING);
        CanSM_Start(net);
    } else if (net->Wake == CANSM_WAKE_VALIDATING) {
        /* The host has no transceiver (SWS_CanSM_00560). An interrupted
         * sleep can leave CanIf fully offline, even after restart. */
        if (!CanSM_StartControllers(net) ||
            !CanSM_SetPdus(net, CANIF_TX_OFFLINE)) {
            return;
        }
        net->Wake = CANSM_WAKE_WAIT;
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
    return CanSM_Ticks(net->Retries < cfg->BorCounterL1ToL2 ? cfg->BorTimeL1Ms
                                                            : cfg->BorTimeL2Ms);
}

static void CanSM_BusOffEvent(CanSM_NetworkType *net)
{
    const NetworkHandleType handle = net->Config->Handle;
    net->BusOff = FALSE;
    if (net->Phase == CANSM_SILENT_COM || net->Phase == CANSM_SILENT_BOR) {
        CanSM_BeginStep(net, CANSM_SILENT_BOR);
    } else {
        /* E_BUS_OFF precedes peer stops and the restart sequence.
         * CanIf has already failed the affected controller's writes. */
        BswM_CanSM_CurrentState(handle, CANSM_BSWM_BUS_OFF);
        net->Current = COMM_SILENT_COMMUNICATION;
        ComM_CanSM_ModeIndication(handle, COMM_SILENT_COMMUNICATION);
        CanSM_BeginStep(net, CANSM_BOR_STOPPING);
    }
#if CANSM_DEM_SUPPORT == STD_ON
    if (net->Config->BusOffEvent != 0u) {
        (void)Dem_SetEventStatus(net->Config->BusOffEvent,
                                 DEM_EVENT_STATUS_PREFAILED);
    }
#endif /* CANSM_DEM_SUPPORT == STD_ON */
    if (net->Phase == CANSM_BOR_STOPPING) {
        CanSM_BlockRunning(net);
        net->RecoveryTicks = CanSM_Delay(net);
    }
}

static void CanSM_Recover(CanSM_NetworkType *net)
{
    if (net->Phase == CANSM_BOR_STOPPING) {
        /* All peers must stop before any restart (SWS_CanSM_00653). */
        if (!CanSM_ReachAll(net, CAN_CS_STOPPED)) {
            return;
        }
        CanSM_BeginStep(net, CANSM_BOR_RESTARTING);
    }
    if (!CanSM_ReachAll(net, CAN_CS_STARTED) || net->BusOff) {
        return;
    }
    if (net->Phase == CANSM_SILENT_BOR) {
        net->Phase = CANSM_SILENT_COM;
    } else if (net->Requested == COMM_SILENT_COMMUNICATION) {
        CanSM_EnterSilent(net);
    } else if (net->Requested == COMM_FULL_COMMUNICATION) {
        net->Phase = CANSM_TX_OFF;
        CanSM_EnterFull(net, TRUE);
    }
}

static void CanSM_CheckTransmission(CanSM_NetworkType *net)
{
    if (net->Phase != CANSM_BUS_OFF_CHECK) {
        return;
    }
#if CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT == STD_ON
    if (net->Config->BorTxConfirmationPolling) {
        for (uint32 i = 0u; i < net->Config->ControllerCount; ++i) {
            if (CanIf_GetTxConfirmationState(net->Controllers[i].Id) !=
                CANIF_TX_RX_NOTIFICATION) {
                return;
            }
        }
    }
#endif /* CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT == STD_ON */
    if (!net->Config->BorTxConfirmationPolling && net->CheckTicks != 0u) {
        return;
    }

    /* Only G_BUS_OFF_PASSIVE ends a series of consecutive faults. */
    net->Retries = 0u;
    net->Phase = CANSM_NO_BUS_OFF;
#if CANSM_DEM_SUPPORT == STD_ON
    if (net->Config->BusOffEvent != 0u) {
        (void)Dem_SetEventStatus(net->Config->BusOffEvent,
                                 DEM_EVENT_STATUS_PASSED);
    }
#endif /* CANSM_DEM_SUPPORT == STD_ON */
}

static void CanSM_Advance(CanSM_NetworkType *net)
{
    if (net->Phase == CANSM_UNINITIALIZED) {
        return;
    }
    /* A fresh fault wins over a simultaneous check expiry. Count elapsed
     * ticks from the fault, including time spent waiting for restarts. */
    if (net->RecoveryTicks > 0u) {
        --net->RecoveryTicks;
    }
    if (net->Phase == CANSM_BUS_OFF_CHECK && net->CheckTicks > 0u) {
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
    if (net->Phase == CANSM_INITIALIZING || net->Phase == CANSM_STOPPING ||
        net->Phase == CANSM_SLEEPING ||
        (net->Phase != CANSM_NO_COM &&
         net->Requested == COMM_NO_COMMUNICATION)) {
        CanSM_Shutdown(net);
        return;
    }

    switch (net->Phase) {
    case CANSM_BOR_STOPPING:
    case CANSM_BOR_RESTARTING:
    case CANSM_TX_OFF:
    case CANSM_SILENT_BOR:
        CanSM_Recover(net);
        break;
    case CANSM_BUS_OFF_CHECK:
    case CANSM_NO_BUS_OFF:
#ifdef CANSM_TX_DRAIN
        /* Keep confirmations routable until the last online write finishes.
         * A replacement Full request cancels the hold. */
        if (!CANSM_TX_DRAIN(net->Requested == COMM_SILENT_COMMUNICATION)) {
            break;
        }
#endif /* defined(CANSM_TX_DRAIN) */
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
    for (uint32 i = 0u; i < CANSM_NETWORK_COUNT; ++i) {
        CanSM_Advance(&CanSM_Networks[i]);
    }
}

#define CANSM_STOP_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */
