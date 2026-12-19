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
 * @file CanSM.c
 * @brief Accept network requests and record driver events on the serial task.
 */

#include "CanSM.h"
#include "CanSM_CanIf.h"
#include "CanSM_Cfg.h"
#include "CanSM_Internal.h"
#include "CanSM_NetworkConfig.h"
#include "CanIf_Cfg.h"
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
#include "CanIf.h"
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
#include "ComStack_Types.h"
#include "Rte_ComM_Type.h"

#include "Can_GeneralTypes.h"
#include "Std_Types.h"

/** @name Service IDs for controller event dispatch and development reports
 * @{ */
#define CANSM_SID_BUS_OFF         0x04u
#define CANSM_SID_CONTROLLER_MODE 0x07u
#if (CANSM_DEV_ERROR_DETECT) == STD_ON
#define CANSM_SID_TX_TIMEOUT   0x0Bu
#define CANSM_SID_START_WAKEUP 0x11u
#define CANSM_SID_STOP_WAKEUP  0x12u
#define CANSM_SID_DEINIT       0x14u
#define CANSM_SID_REQUEST      0x40u
#define CANSM_SID_GET_MODE     0x41u
#define CANSM_SID_INIT         0x00u
#if (CANSM_SET_BAUDRATE_API) == STD_ON
#define CANSM_SID_SET_BAUDRATE 0x0Du
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */
#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
#define CANSM_SID_SET_ECU_PASSIVE 0x13u
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
#endif /* (CANSM_DEV_ERROR_DETECT) == STD_ON */
/** @} */

/* Check the preprocessor selection against the C value before using it
 * to omit services, state or validation of the network tables. */
#if (CANSM_SET_BAUDRATE_API) == STD_ON
_Static_assert((CANSM_SET_BAUDRATE_API) == STD_ON,
               "Invalid CANSM_SET_BAUDRATE_API");
_Static_assert((CANIF_SET_BAUDRATE_API) == STD_ON,
               "CanSM baud rate selection requires CanIf_SetBaudrate");
#elif (CANSM_SET_BAUDRATE_API) == STD_OFF
_Static_assert((CANSM_SET_BAUDRATE_API) == STD_OFF,
               "Invalid CANSM_SET_BAUDRATE_API");
#else
#error "Invalid CANSM_SET_BAUDRATE_API"
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
_Static_assert((CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON,
               "Invalid CANSM_TX_OFFLINE_ACTIVE_SUPPORT");
_Static_assert((CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON,
               "ECU passive mode requires CanIf Tx offline active support");
#elif (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_OFF
_Static_assert((CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_OFF,
               "Invalid CANSM_TX_OFFLINE_ACTIVE_SUPPORT");
#else
#error "Invalid CANSM_TX_OFFLINE_ACTIVE_SUPPORT"
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

#if (CANSM_DEM_SUPPORT) == STD_ON
_Static_assert((CANSM_DEM_SUPPORT) == STD_ON, "Invalid CANSM_DEM_SUPPORT");
#elif (CANSM_DEM_SUPPORT) == STD_OFF
_Static_assert((CANSM_DEM_SUPPORT) == STD_OFF, "Invalid CANSM_DEM_SUPPORT");
#else
#error "Invalid CANSM_DEM_SUPPORT"
#endif /* (CANSM_DEM_SUPPORT) == STD_ON */

#if (CANSM_TRCV_SUPPORT) == STD_ON
_Static_assert((CANSM_TRCV_SUPPORT) == STD_ON, "Invalid CANSM_TRCV_SUPPORT");
#elif (CANSM_TRCV_SUPPORT) == STD_OFF
_Static_assert((CANSM_TRCV_SUPPORT) == STD_OFF, "Invalid CANSM_TRCV_SUPPORT");
#else
#error "Invalid CANSM_TRCV_SUPPORT"
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */

#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
_Static_assert((CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON,
               "Invalid CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT");
#elif (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF
_Static_assert((CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF,
               "Invalid CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT");
#else
#error "Invalid CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT"
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */

#ifndef CANSM_SINGLE_NETWORK
#define CANSM_SINGLE_NETWORK STD_OFF
#endif /* !defined(CANSM_SINGLE_NETWORK) */
#if (CANSM_SINGLE_NETWORK) == STD_ON
_Static_assert((CANSM_SINGLE_NETWORK) == STD_ON,
               "Invalid CANSM_SINGLE_NETWORK");
_Static_assert((CANSM_NETWORK_COUNT) == 1u, "Expected one network");
#elif (CANSM_SINGLE_NETWORK) == STD_OFF
_Static_assert((CANSM_SINGLE_NETWORK) == STD_OFF,
               "Invalid CANSM_SINGLE_NETWORK");
#else
#error "Invalid CANSM_SINGLE_NETWORK"
#endif /* (CANSM_SINGLE_NETWORK) == STD_ON */

#ifndef CANSM_SINGLE_CONTROLLER
#define CANSM_SINGLE_CONTROLLER STD_OFF
#endif /* !defined(CANSM_SINGLE_CONTROLLER) */
#if (CANSM_SINGLE_CONTROLLER) == STD_ON
_Static_assert((CANSM_SINGLE_CONTROLLER) == STD_ON,
               "Invalid CANSM_SINGLE_CONTROLLER");
_Static_assert((CANSM_CONTROLLER_COUNT) == 1u, "Expected one controller");
#elif (CANSM_SINGLE_CONTROLLER) == STD_OFF
_Static_assert((CANSM_SINGLE_CONTROLLER) == STD_OFF,
               "Invalid CANSM_SINGLE_CONTROLLER");
#else
#error "Invalid CANSM_SINGLE_CONTROLLER"
#endif /* (CANSM_SINGLE_CONTROLLER) == STD_ON */

_Static_assert(((CANSM_NETWORK_COUNT) > 0u) &&
                   ((CANSM_NETWORK_COUNT) <= (CANSM_CONTROLLER_COUNT)) &&
                   ((CANSM_CONTROLLER_COUNT) <= 256u),
               "Invalid controller partition");

#define CANSM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

CanSM_NetworkType CanSM_Networks[CANSM_NETWORK_COUNT];

/* MISRA C:2025 R8.9 deviation. CanSM_Init assigns each network a slice
 * for later controller events. File scope keeps the array in cleared
 * storage without mapping directives inside CanSM_Init (SWS_MemMap_00023). */
static CanSM_ControllerType CanSM_Controllers[CANSM_CONTROLLER_COUNT];

#define CANSM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
#define CANSM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

boolean CanSM_EcuPassive;

#define CANSM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */
#endif                    /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

#define CANSM_START_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

/* Counts may depend on enum constants. Only omit a duplicate check when
 * the ECU declares a singleton and C confirms its count before startup. */
static boolean CanSM_ValidConfig(void)
{
    uint32 count = 0u;
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        const CanSM_NetworkConfigType *cfg = &CanSM_NetworkConfigs[i];
        boolean invalid = cfg->ControllerCount == 0u;
#if (CANSM_TRCV_SUPPORT) == STD_OFF
        invalid = invalid || (cfg->Transceiver != NULL_PTR);
#endif /* (CANSM_TRCV_SUPPORT) == STD_OFF */
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF
        invalid = invalid || cfg->BorTxConfirmationPolling;
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF */
        if (invalid) {
            return FALSE;
        }
        count += cfg->ControllerCount;
#if (CANSM_SINGLE_NETWORK) == STD_OFF
        for (uint32 j = 0u; j < i; ++j) {
            const CanSM_NetworkConfigType *other = &CanSM_NetworkConfigs[j];
            boolean duplicate = cfg->Handle == other->Handle;
#if (CANSM_TRCV_SUPPORT) == STD_ON
            duplicate =
                duplicate || ((cfg->Transceiver != NULL_PTR) &&
                              (other->Transceiver != NULL_PTR) &&
                              (cfg->Transceiver->Id == other->Transceiver->Id));
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
            if (duplicate) {
                return FALSE;
            }
        }
#endif /* (CANSM_SINGLE_NETWORK) == STD_OFF */
    }
#if (CANSM_SINGLE_CONTROLLER) == STD_OFF
    for (uint32 i = 1u; i < (CANSM_CONTROLLER_COUNT); ++i) {
        for (uint32 j = 0u; j < i; ++j) {
            if (CanSM_ControllerIds[i] == CanSM_ControllerIds[j]) {
                return FALSE;
            }
        }
    }
#endif /* (CANSM_SINGLE_CONTROLLER) == STD_OFF */
    return count == (CANSM_CONTROLLER_COUNT);
}

void CanSM_Init(const CanSM_ConfigType *ConfigPtr)
{
    if (ConfigPtr != NULL_PTR) {
        CANSM_STOP_OR_RETURN_VOID(CANSM_SID_INIT, CANSM_E_PARAM_POINTER);
    }
    if ((CanSM_Networks[0].Phase != CANSM_UNINITIALIZED) ||
        !CanSM_ValidConfig()) {
        return;
    }

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    CanSM_EcuPassive = FALSE;
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    uint32 offset = 0u;
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        const CanSM_NetworkConfigType *cfg = &CanSM_NetworkConfigs[i];
        CanSM_Networks[i] =
            (CanSM_NetworkType){ .Config = cfg,
                                 .Controllers = &CanSM_Controllers[offset],
                                 .Phase = CANSM_INITIALIZING,
                                 .Current = COMM_NO_COMMUNICATION,
                                 .Requested = COMM_NO_COMMUNICATION };
        for (uint32 j = 0u; j < cfg->ControllerCount; ++j) {
            CanSM_Controllers[offset] =
                (CanSM_ControllerType){ .Id = CanSM_ControllerIds[offset] };
            ++offset;
        }
    }
}

void CanSM_DeInit(void)
{
    if (CanSM_Networks[0].Phase == CANSM_UNINITIALIZED) {
        CANSM_STOP_OR_RETURN_VOID(CANSM_SID_DEINIT, CANSM_E_UNINIT);
    }
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        if (CanSM_Networks[i].Phase != CANSM_NO_COM) {
            CANSM_STOP_OR_RETURN_VOID(CANSM_SID_DEINIT, CANSM_E_NOT_IN_NO_COM);
        }
    }
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        CanSM_Networks[i] = (CanSM_NetworkType){ .Phase = CANSM_UNINITIALIZED };
    }
}

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
Std_ReturnType CanSM_SetEcuPassive(boolean CanSM_Passive)
{
    if (CanSM_Networks[0].Phase == CANSM_UNINITIALIZED) {
        CANSM_STOP_OR_RETURN(CANSM_SID_SET_ECU_PASSIVE, CANSM_E_UNINIT,
                             E_NOT_OK);
    }

    /* Query actual gates even on a repeated request. A previous switch
     * may have failed on only some controllers (SWS_CanSM_00656). */
    CanSM_EcuPassive = CanSM_Passive;
    const CanIf_PduModeType from =
        CanSM_Passive ? CANIF_ONLINE : CANIF_TX_OFFLINE_ACTIVE;
    const CanIf_PduModeType to =
        CanSM_Passive ? CANIF_TX_OFFLINE_ACTIVE : CANIF_ONLINE;
    Std_ReturnType result = E_OK;
    for (uint32 i = 0u; i < (CANSM_CONTROLLER_COUNT); ++i) {
        const uint8 id = CanSM_ControllerIds[i];
        CanIf_PduModeType mode;
        Std_ReturnType status = CanIf_GetPduMode(id, &mode);
        if ((status == E_OK) && (mode == from)) {
            /* A rejected Tx block leaves the actual gate eligible.
             * Switching it does not cancel the scheduled block retry. */
            status = CanIf_SetPduMode(id, to);
        }
        if (status != E_OK) {
            result = E_NOT_OK;
        }
    }
    return result;
}
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

/**
 * @brief Find the network without terminating the calling service.
 * @param[in] network Public network handle.
 * @param[out] net Non-null output, written only on success.
 * @return Zero on success, otherwise the development error ID.
 */
static uint8 CanSM_FindNetwork(NetworkHandleType network,
                               CanSM_NetworkType **net)
{
    if (CanSM_Networks[0].Phase == CANSM_UNINITIALIZED) {
        return CANSM_E_UNINIT;
    }
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        if (CanSM_Networks[i].Config->Handle == network) {
            *net = &CanSM_Networks[i];
            return 0u;
        }
    }
    return CANSM_E_INVALID_NETWORK_HANDLE;
}

#if (CANSM_SET_BAUDRATE_API) == STD_ON
Std_ReturnType CanSM_SetBaudrate(NetworkHandleType Network,
                                 uint16 BaudRateConfigID)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindNetwork(Network, &net);
    if (error != 0u) {
        CANSM_STOP_OR_RETURN(CANSM_SID_SET_BAUDRATE, error, E_NOT_OK);
    }
    if (net->Current != COMM_FULL_COMMUNICATION) {
        return E_NOT_OK;
    }
    net->BaudRequest = BaudRateConfigID;
    net->BaudPending = TRUE;
    return E_OK;
}
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */

Std_ReturnType CanSM_StartWakeupSource(NetworkHandleType network)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindNetwork(network, &net);
    if (error != 0u) {
        CANSM_STOP_OR_RETURN(CANSM_SID_START_WAKEUP, error, E_NOT_OK);
    }
    /* Figure 7.1 has just two source states. Do not save an unrelated
     * trigger for the next shutdown (SWS_CanSM_00607, SWS_CanSM_00616). */
    if ((net->Phase == CANSM_NO_COM) || (net->Phase == CANSM_INITIALIZING) ||
        CanSM_ShuttingDown(net->Phase)) {
        net->Wake = CANSM_WAKE_START;
    }
    return E_OK;
}

Std_ReturnType CanSM_StopWakeupSource(NetworkHandleType network)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindNetwork(network, &net);
    if (error != 0u) {
        CANSM_STOP_OR_RETURN(CANSM_SID_STOP_WAKEUP, error, E_NOT_OK);
    }
    if (net->Wake == CANSM_WAKE_START) {
        net->Wake = CANSM_WAKE_IDLE;
    } else if (net->Wake != CANSM_WAKE_IDLE) {
        net->Wake = CANSM_WAKE_STOP;
    } else {
        /* A repeated stop must not start another shutdown. */
    }
    return E_OK;
}

Std_ReturnType CanSM_RequestComMode(NetworkHandleType network,
                                    ComM_ModeType mode)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindNetwork(network, &net);
    if (error != 0u) {
        CANSM_STOP_OR_RETURN(CANSM_SID_REQUEST, error, E_NOT_OK);
    }
    if (!net->Ready || (mode > COMM_FULL_COMMUNICATION)) {
        return E_NOT_OK;
    }
    net->Requested = mode;
    net->NoComIndicationPending = mode == COMM_NO_COMMUNICATION;
    return E_OK;
}

Std_ReturnType CanSM_GetCurrentComMode(NetworkHandleType network,
                                       ComM_ModeType *mode)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindNetwork(network, &net);
    if (error != 0u) {
        CANSM_STOP_OR_RETURN(CANSM_SID_GET_MODE, error, E_NOT_OK);
    }
    if (mode == NULL_PTR) {
        CANSM_STOP_OR_RETURN(CANSM_SID_GET_MODE, CANSM_E_PARAM_POINTER,
                             E_NOT_OK);
    }
    *mode = net->Current;
    return E_OK;
}

static void CanSM_RecordMode(uint8 controllerId, Can_ControllerStateType mode,
                             uint8 serviceId)
{
    if (CanSM_Networks[0].Phase == CANSM_UNINITIALIZED) {
        CANSM_STOP_OR_RETURN_VOID(serviceId, CANSM_E_UNINIT);
    }

    /* CanIf IDs need not be dense. Only main-function processing may
     * perform network state machine effects (SWS_CanSM_00428). */
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        CanSM_NetworkType *net = &CanSM_Networks[i];
        for (uint32 j = 0u; j < net->Config->ControllerCount; ++j) {
            if (net->Controllers[j].Id == controllerId) {
                CanSM_ControllerType *controller = &net->Controllers[j];
                /* A late indication can change the step. Keep the retry
                 * budget of every other controller and ignore duplicates. */
                if (((net->Phase == CANSM_STARTING) ||
                     (net->Phase == CANSM_SLEEPING)) &&
                    (controller->Mode != mode)) {
                    controller->Request = (CanSM_RequestType){ 0 };
                    if ((net->Wake == CANSM_WAKE_WAIT) &&
                        (mode != CAN_CS_STARTED)) {
                        net->Wake = CANSM_WAKE_VALIDATING;
                    }
                }
                CanSM_UpdateMode(controller, mode);
                const boolean communicating =
                    (net->Current != COMM_NO_COMMUNICATION) &&
                    (net->Wake == CANSM_WAKE_IDLE) &&
                    !CanSM_ShuttingDown(net->Phase);
                if ((serviceId == CANSM_SID_BUS_OFF) && communicating) {
                    net->BusOff = TRUE;
                }
                return;
            }
        }
    }
    CANSM_STOP_OR_RETURN_VOID(serviceId, CANSM_E_PARAM_CONTROLLER);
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

void CanSM_TxTimeoutException(NetworkHandleType Channel)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindNetwork(Channel, &net);
    if (error == 0u) {
        /* Figure 7.8 has no timeout transition during a bus-off check. */
        if (net->Phase == CANSM_NO_BUS_OFF) {
            net->TxTimeout = TRUE;
        }
    } else {
        CANSM_STOP_OR_RETURN_VOID(CANSM_SID_TX_TIMEOUT, error);
    }
}

#define CANSM_STOP_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */
