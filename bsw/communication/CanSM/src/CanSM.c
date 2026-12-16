/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM.c
 * @brief Accept network requests and record driver events on the serial task.
 */

#include "CanSM.h"
#include "CanSM_CanIf.h"
#include "CanSM_Cfg.h"
#include "CanSM_Internal.h"
#include "ComStack_Types.h"
#include "Rte_ComM_Type.h"

#include "Can_GeneralTypes.h"
#include "Std_Types.h"

#if CANSM_DEV_ERROR_DETECT == STD_ON
#include "Det.h"
#define CANSM_REPORT(api, error) \
    ((void)Det_ReportError(CANSM_MODULE_ID, 0u, (api), (error)))
#else
#define CANSM_REPORT(api, error) ((void)0)
#endif /* CANSM_DEV_ERROR_DETECT == STD_ON */

/** @name Service IDs for development reports
 * @{ */
#define CANSM_SID_DEINIT          0x14u
#define CANSM_SID_REQUEST         0x40u
#define CANSM_SID_GET_MODE        0x41u
#define CANSM_SID_INIT            0x00u
#define CANSM_SID_BUS_OFF         0x04u
#define CANSM_SID_CONTROLLER_MODE 0x07u
/** @} */

#define CANSM_START_SEC_CONST_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

const uint8 CanSM_ControllerIds[] = CANSM_CONTROLLER_IDS;

#define CANSM_STOP_SEC_CONST_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

_Static_assert(sizeof(CanSM_ControllerIds) / sizeof(CanSM_ControllerIds[0]) ==
                   CANSM_CONTROLLER_COUNT,
               "Every CanSM controller needs one CanIf reference");
_Static_assert(CANSM_CONTROLLER_COUNT > 0u && CANSM_CONTROLLER_COUNT <= 256u,
               "A network needs one or more uint8 controller IDs");

#define CANSM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

CanSM_NetworkType CanSM_Network;

#define CANSM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

#define CANSM_START_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

void CanSM_Init(const CanSM_ConfigType *ConfigPtr)
{
    if (ConfigPtr != NULL_PTR) {
        CANSM_REPORT(CANSM_SID_INIT, CANSM_E_PARAM_POINTER);
        return;
    }
    if (CanSM_Network.Phase == CANSM_UNINITIALIZED) {
        CanSM_Network =
            (CanSM_NetworkType){ .Phase = CANSM_INITIALIZING,
                                 .Current = COMM_NO_COMMUNICATION,
                                 .Requested = COMM_NO_COMMUNICATION };
    }
}

void CanSM_DeInit(void)
{
    if (CanSM_Network.Phase == CANSM_UNINITIALIZED) {
        CANSM_REPORT(CANSM_SID_DEINIT, CANSM_E_UNINIT);
        return;
    }
    if (CanSM_Network.Phase != CANSM_NO_COM) {
        CANSM_REPORT(CANSM_SID_DEINIT, CANSM_E_NOT_IN_NO_COM);
        return;
    }
    CanSM_Network = (CanSM_NetworkType){ 0 };
}

static boolean CanSM_CheckNetwork(NetworkHandleType network, uint8 serviceId)
{
#if CANSM_DEV_ERROR_DETECT != STD_ON
    (void)serviceId;
#endif /* CANSM_DEV_ERROR_DETECT != STD_ON */
    if (CanSM_Network.Phase == CANSM_UNINITIALIZED) {
        CANSM_REPORT(serviceId, CANSM_E_UNINIT);
        return FALSE;
    }
    if (network != CANSM_NETWORK_HANDLE) {
        CANSM_REPORT(serviceId, CANSM_E_INVALID_NETWORK_HANDLE);
        return FALSE;
    }
    return TRUE;
}

Std_ReturnType CanSM_RequestComMode(NetworkHandleType network,
                                    ComM_ModeType mode)
{
    if (!CanSM_CheckNetwork(network, CANSM_SID_REQUEST) ||
        !CanSM_Network.Ready || mode > COMM_FULL_COMMUNICATION) {
        return E_NOT_OK;
    }
    CanSM_Network.Requested = mode;
    return E_OK;
}

Std_ReturnType CanSM_GetCurrentComMode(NetworkHandleType network,
                                       ComM_ModeType *mode)
{
    if (!CanSM_CheckNetwork(network, CANSM_SID_GET_MODE)) {
        return E_NOT_OK;
    }
    if (mode == NULL_PTR) {
        CANSM_REPORT(CANSM_SID_GET_MODE, CANSM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *mode = CanSM_Network.Current;
    return E_OK;
}

static void CanSM_RecordMode(uint8 controllerId, Can_ControllerStateType mode,
                             uint8 serviceId)
{
    if (CanSM_Network.Phase == CANSM_UNINITIALIZED) {
        CANSM_REPORT(serviceId, CANSM_E_UNINIT);
        return;
    }

    /* CanIf IDs need not be dense. Only main-function processing may
     * perform network state machine effects (SWS_CanSM_00428). */
    for (uint32 i = 0u; i < CANSM_CONTROLLER_COUNT; ++i) {
        if (CanSM_ControllerIds[i] == controllerId) {
            CanSM_Network.Controllers[i].Mode = mode;
            if (serviceId == CANSM_SID_BUS_OFF &&
                CanSM_Network.Phase != CANSM_NO_COM) {
                CanSM_Network.BusOff = TRUE;
            }
            return;
        }
    }
    CANSM_REPORT(serviceId, CANSM_E_PARAM_CONTROLLER);
}

void CanSM_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode)
{
    CanSM_RecordMode(ControllerId, ControllerMode, CANSM_SID_CONTROLLER_MODE);
}

void CanSM_ControllerBusOff(uint8 ControllerId)
{
    CanSM_RecordMode(ControllerId, CAN_CS_STOPPED, CANSM_SID_BUS_OFF);
}

#define CANSM_STOP_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */
