/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_State.c
 * @brief Advance the non-PN CAN network from the scheduled host task.
 */

#include "SchM_CanSM.h"
#include "CanSM.h"
#include "CanSM_Cfg.h"
#include "CanSM_Internal.h"

#include "BswM_CanSM.h"
#include "CanIf.h"
#include "Can_GeneralTypes.h"
#include "ComM.h"
#include "Det.h"
#include "Rte_ComM_Type.h"
#include "Std_Types.h"

#define CANSM_SID_MAIN_FUNCTION 0x05u

/* Round up once at compile time. Even a zero interval permits only one
 * attempt per controller and step in a main function invocation. */
#define CANSM_REPEAT_TICKS \
    (CANSM_MODE_REQUEST_REPETITION_TIME_MS / CANSM_MAIN_FUNCTION_PERIOD_MS + \
     (CANSM_MODE_REQUEST_REPETITION_TIME_MS % CANSM_MAIN_FUNCTION_PERIOD_MS != \
      0u))

_Static_assert(CANSM_MAIN_FUNCTION_PERIOD_MS > 0u, "Invalid host period");
_Static_assert(CANSM_MODE_REQUEST_REPETITION_TIME_MS <= 65535u &&
                   CANSM_MODE_REQUEST_REPETITION_MAX <= 255u,
               "Invalid CanSM repetition settings");

#define CANSM_START_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

static void CanSM_BeginStep(CanSM_PhaseType phase)
{
    CanSM_Network.Phase = phase;
    for (uint32 i = 0u; i < CANSM_CONTROLLER_COUNT; ++i) {
        CanSM_ControllerType *controller = &CanSM_Network.Controllers[i];
        controller->WaitTicks = 0u;
        controller->Attempts = 0u;

        /* Refresh once at transition entry. Can_Init has no indication
         * and a late stop may belong to an earlier shutdown. Never poll
         * to complete a request (SWS_CanSM_00466, SWS_CanSM_00493). */
        if (phase == CANSM_STOPPING || phase == CANSM_WAKING) {
            controller->Mode = CAN_CS_UNINIT;
            (void)CanIf_GetControllerMode(CanSM_ControllerIds[i],
                                          &controller->Mode);
        }
    }
}

static boolean CanSM_ReachMode(uint32 index, Can_ControllerStateType target)
{
    CanSM_ControllerType *controller = &CanSM_Network.Controllers[index];
    const uint8 id = CanSM_ControllerIds[index];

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
    controller->WaitTicks = CANSM_REPEAT_TICKS;
    if (controller->Attempts == CANSM_MODE_REQUEST_REPETITION_MAX + 1u) {
        (void)Det_ReportRuntimeError(CANSM_MODULE_ID, 0u,
                                     CANSM_SID_MAIN_FUNCTION,
                                     CANSM_E_MODE_REQUEST_TIMEOUT);
    }
    if (controller->Attempts <= CANSM_MODE_REQUEST_REPETITION_MAX + 1u) {
        ++controller->Attempts;
    }
    const Std_ReturnType result = CanIf_SetControllerMode(id, target);
    return result == E_OK && controller->Mode == target;
}

static boolean CanSM_ReachAll(Can_ControllerStateType target)
{
    boolean complete = TRUE;

    /* Request every lagging controller even while another is waiting. */
    for (uint32 i = 0u; i < CANSM_CONTROLLER_COUNT; ++i) {
        if (!CanSM_ReachMode(i, target)) {
            complete = FALSE;
        }
    }
    return complete;
}

static boolean CanSM_SetPdus(CanIf_PduModeType mode)
{
    for (uint32 i = 0u; i < CANSM_CONTROLLER_COUNT; ++i) {
        if (CanIf_SetPduMode(CanSM_ControllerIds[i], mode) != E_OK) {
            /* Do not leave a partially enabled transmit path. */
            if (mode == CANIF_ONLINE) {
                for (uint32 j = 0u; j < i; ++j) {
                    (void)CanIf_SetPduMode(CanSM_ControllerIds[j],
                                           CANIF_TX_OFFLINE);
                }
            }
            return FALSE;
        }
    }
    return TRUE;
}

static void CanSM_Shutdown(void)
{
    if (CanSM_Network.Phase != CANSM_STOPPING &&
        CanSM_Network.Phase != CANSM_SLEEPING) {
        CanSM_BeginStep(CANSM_STOPPING);
        BswM_CanSM_CurrentState(CANSM_NETWORK_HANDLE,
                                CANSM_BSWM_NO_COMMUNICATION);
    }
    if (CanSM_Network.Phase == CANSM_STOPPING) {
        if (!CanSM_ReachAll(CAN_CS_STOPPED)) {
            return;
        }
        CanSM_BeginStep(CANSM_SLEEPING);
    }
    if (!CanSM_ReachAll(CAN_CS_SLEEP)) {
        return;
    }

    /* Initial shutdown has no ComM requester (SWS_CanSM_00651). */
    const boolean notify =
        CanSM_Network.Ready && CanSM_Network.Requested == COMM_NO_COMMUNICATION;

    CanSM_Network.Phase = CANSM_NO_COM;
    CanSM_Network.Current = COMM_NO_COMMUNICATION;
    CanSM_Network.Ready = TRUE;
    CanSM_Network.BusOff = FALSE;
    if (notify) {
        ComM_CanSM_ModeIndication(CANSM_NETWORK_HANDLE, COMM_NO_COMMUNICATION);
    }
}

static void CanSM_EnableCommunication(void)
{
    if (CanSM_Network.Phase == CANSM_NO_COM) {
        CanSM_BeginStep(CANSM_WAKING);
    }
    if (CanSM_Network.Phase == CANSM_WAKING) {
        if (!CanSM_ReachAll(CAN_CS_STOPPED)) {
            return;
        }
        CanSM_BeginStep(CANSM_STARTING);
    }
    if (CanSM_Network.Phase == CANSM_STARTING &&
        !CanSM_ReachAll(CAN_CS_STARTED)) {
        return;
    }

    /* Honor a replacement request received during asynchronous startup.
     * Silent never opens a transient transmit window. */
    if (CanSM_Network.Requested == COMM_SILENT_COMMUNICATION) {
        BswM_CanSM_CurrentState(CANSM_NETWORK_HANDLE,
                                CANSM_BSWM_SILENT_COMMUNICATION);
        if (CanSM_SetPdus(CANIF_TX_OFFLINE)) {
            CanSM_Network.Phase = CANSM_SILENT_COM;
            CanSM_Network.Current = COMM_SILENT_COMMUNICATION;
            ComM_CanSM_ModeIndication(CANSM_NETWORK_HANDLE,
                                      COMM_SILENT_COMMUNICATION);
        }
    } else if (CanSM_Network.Requested == COMM_FULL_COMMUNICATION &&
               CanSM_SetPdus(CANIF_ONLINE)) {
        CanSM_Network.Phase = CANSM_FULL_COM;
        CanSM_Network.Current = COMM_FULL_COMMUNICATION;
        ComM_CanSM_ModeIndication(CANSM_NETWORK_HANDLE,
                                  COMM_FULL_COMMUNICATION);
        BswM_CanSM_CurrentState(CANSM_NETWORK_HANDLE,
                                CANSM_BSWM_FULL_COMMUNICATION);
    }
}

void CanSM_MainFunction(void)
{
    const CanSM_PhaseType phase = CanSM_Network.Phase;

    if (phase == CANSM_UNINITIALIZED) {
        return;
    }
    if (phase == CANSM_INITIALIZING || phase == CANSM_STOPPING ||
        phase == CANSM_SLEEPING ||
        (phase != CANSM_NO_COM &&
         CanSM_Network.Requested == COMM_NO_COMMUNICATION)) {
        CanSM_Shutdown();
        return;
    }

    /* Silent is entered from Full. Bus-off has a dedicated recovery path,
     * never a retry of the last successful Full request (Figure 7.1). */
    if (CanSM_Network.BusOff ||
        CanSM_Network.Requested == CanSM_Network.Current ||
        (phase == CANSM_NO_COM &&
         CanSM_Network.Requested != COMM_FULL_COMMUNICATION)) {
        return;
    }
    CanSM_EnableCommunication();
}

#define CANSM_STOP_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */
