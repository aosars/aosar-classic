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
 * @file Nm.c
 * @brief Dispatch each network to its configured BusNm and publish mode changes.
 */

#include "Nm.h"
#include "Nm_Cfg.h"
#include "Nm_Config.h"
#include "CanNm.h"
#include "OsekNm.h"

#include "ComStack_Types.h"
#include "NmStack_Types.h"
#include "Std_Types.h"

#include <stddef.h>

/** @brief Common services for standard and generic BusNm bindings. */
typedef struct
{
    Std_ReturnType (*PassiveStartUp)(
        NetworkHandleType network); /**< Join without a local request. */
    Std_ReturnType (*NetworkRequest)(
        NetworkHandleType network); /**< Keep the network awake. */
    Std_ReturnType (*NetworkRelease)(
        NetworkHandleType network); /**< Release the local request. */
    Std_ReturnType (*GetState)(
        NetworkHandleType network, Nm_StateType *state,
        Nm_ModeType *mode); /**< Read protocol state and network mode. */
    Std_ReturnType (*RepeatMessageRequest)(
        NetworkHandleType network); /**< Request a new repeat phase. */
    Std_ReturnType (*GetPduData)(
        NetworkHandleType network,
        uint8 *output); /**< Copy the most recent NM frame. */
    Std_ReturnType (*GetNodeIdentifier)(
        NetworkHandleType network,
        uint8 *output); /**< Read the last sender's node ID. */
    Std_ReturnType (*GetLocalNodeIdentifier)(
        NetworkHandleType network,
        uint8 *output); /**< Read the configured local node ID. */
} Nm_BusApiType;

/* MISRA C:2025 R8.9 deviation. Nm_Bus returns pointers to these immutable
 * tables. File scope permits CONST mapping outside the function
 * (SWS_MemMap_00023) for each enabled protocol. */
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
#define NM_START_SEC_CONST_UNSPECIFIED
#include "Nm_MemMap.h" /* IWYU pragma: keep */

static const Nm_BusApiType Nm_CanApi = {
    .PassiveStartUp = &CanNm_PassiveStartUp,
    .NetworkRequest = &CanNm_NetworkRequest,
    .NetworkRelease = &CanNm_NetworkRelease,
    .GetState = &CanNm_GetState,
    .RepeatMessageRequest = &CanNm_RepeatMessageRequest,
    .GetPduData = &CanNm_GetPduData,
    .GetNodeIdentifier = &CanNm_GetNodeIdentifier,
    .GetLocalNodeIdentifier = &CanNm_GetLocalNodeIdentifier
};

#define NM_STOP_SEC_CONST_UNSPECIFIED
#include "Nm_MemMap.h" /* IWYU pragma: keep */
#endif                 /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */

#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
#define NM_START_SEC_CONST_UNSPECIFIED
#include "Nm_MemMap.h" /* IWYU pragma: keep */

static const Nm_BusApiType Nm_OsekApi = {
    .PassiveStartUp = &OsekNm_PassiveStartUp,
    .NetworkRequest = &OsekNm_NetworkRequest,
    .NetworkRelease = &OsekNm_NetworkRelease,
    .GetState = &OsekNm_GetState
};

#define NM_STOP_SEC_CONST_UNSPECIFIED
#include "Nm_MemMap.h" /* IWYU pragma: keep */
#endif                 /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */

#define NM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Nm_MemMap.h" /* IWYU pragma: keep */

static boolean Nm_Initialized;
static Nm_ConfigType Nm_Notifications;

#define NM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Nm_MemMap.h" /* IWYU pragma: keep */

#define NM_START_SEC_CODE
#include "Nm_MemMap.h" /* IWYU pragma: keep */

void Nm_Init(const Nm_ConfigType *ConfigPtr)
{
    Nm_Notifications = (ConfigPtr != NULL_PTR)
                           ? *ConfigPtr
                           : (Nm_ConfigType){ NULL, NULL, NULL };
    Nm_Initialized = TRUE;
}

static const Nm_BusApiType *Nm_Bus(NetworkHandleType network)
{
    if (!Nm_Initialized) {
        return NULL_PTR;
    }
    const PduIdType id = Nm_FindChannel(network);
    if (id >= (NM_CHANNEL_COUNT)) {
        return NULL_PTR;
    }
    switch (Nm_Channels[id].Bus) {
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
    case NM_BUSNM_CANNM:
        return &Nm_CanApi;
#endif /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */
#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
    case NM_BUSNM_GENERICNM:
        return &Nm_OsekApi;
#endif /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */
    default:
        return NULL_PTR;
    }
}

Std_ReturnType Nm_PassiveStartUp(NetworkHandleType NetworkHandle)
{
    const Nm_BusApiType *bus = Nm_Bus(NetworkHandle);
    return (bus != NULL_PTR) ? bus->PassiveStartUp(NetworkHandle) : E_NOT_OK;
}

Std_ReturnType Nm_NetworkRequest(NetworkHandleType NetworkHandle)
{
    const Nm_BusApiType *bus = Nm_Bus(NetworkHandle);
    return (bus != NULL_PTR) ? bus->NetworkRequest(NetworkHandle) : E_NOT_OK;
}

Std_ReturnType Nm_NetworkRelease(NetworkHandleType NetworkHandle)
{
    const Nm_BusApiType *bus = Nm_Bus(NetworkHandle);
    return (bus != NULL_PTR) ? bus->NetworkRelease(NetworkHandle) : E_NOT_OK;
}

Std_ReturnType Nm_RepeatMessageRequest(NetworkHandleType NetworkHandle)
{
    const Nm_BusApiType *bus = Nm_Bus(NetworkHandle);
    if ((bus == NULL_PTR) || (bus->RepeatMessageRequest == NULL)) {
        return E_NOT_OK;
    }
    return bus->RepeatMessageRequest(NetworkHandle);
}

Std_ReturnType Nm_GetPduData(NetworkHandleType NetworkHandle, uint8 *nmPduData)
{
    const Nm_BusApiType *bus = Nm_Bus(NetworkHandle);
    if ((bus == NULL_PTR) || (bus->GetPduData == NULL)) {
        return E_NOT_OK;
    }
    return bus->GetPduData(NetworkHandle, nmPduData);
}

Std_ReturnType Nm_GetNodeIdentifier(NetworkHandleType NetworkHandle,
                                    uint8 *nmNodeIdPtr)
{
    const Nm_BusApiType *bus = Nm_Bus(NetworkHandle);
    if ((bus == NULL_PTR) || (bus->GetNodeIdentifier == NULL)) {
        return E_NOT_OK;
    }
    return bus->GetNodeIdentifier(NetworkHandle, nmNodeIdPtr);
}

Std_ReturnType Nm_GetLocalNodeIdentifier(NetworkHandleType NetworkHandle,
                                         uint8 *nmNodeIdPtr)
{
    const Nm_BusApiType *bus = Nm_Bus(NetworkHandle);
    if ((bus == NULL_PTR) || (bus->GetLocalNodeIdentifier == NULL)) {
        return E_NOT_OK;
    }
    return bus->GetLocalNodeIdentifier(NetworkHandle, nmNodeIdPtr);
}

Std_ReturnType Nm_GetState(NetworkHandleType nmNetworkHandle,
                           Nm_StateType *nmStatePtr, Nm_ModeType *nmModePtr)
{
    const Nm_BusApiType *bus = Nm_Bus(nmNetworkHandle);
    return (bus != NULL_PTR)
               ? bus->GetState(nmNetworkHandle, nmStatePtr, nmModePtr)
               : E_NOT_OK;
}

void Nm_NetworkStartIndication(NetworkHandleType nmNetworkHandle)
{
    if ((Nm_Bus(nmNetworkHandle) != NULL_PTR) &&
        (Nm_Notifications.NetworkStart != NULL)) {
        Nm_Notifications.NetworkStart(nmNetworkHandle);
    }
}

static void Nm_Indicate(NetworkHandleType network, Nm_ModeType mode)
{
    if ((Nm_Bus(network) != NULL_PTR) &&
        (Nm_Notifications.ModeChanged != NULL)) {
        Nm_Notifications.ModeChanged(network, mode);
    }
}

void Nm_NetworkMode(NetworkHandleType nmNetworkHandle)
{
    Nm_Indicate(nmNetworkHandle, NM_MODE_NETWORK);
}

void Nm_PrepareBusSleepMode(NetworkHandleType nmNetworkHandle)
{
    Nm_Indicate(nmNetworkHandle, NM_MODE_PREPARE_BUS_SLEEP);
}

void Nm_BusSleepMode(NetworkHandleType nmNetworkHandle)
{
    Nm_Indicate(nmNetworkHandle, NM_MODE_BUS_SLEEP);
}

void Nm_TxTimeoutException(NetworkHandleType nmNetworkHandle)
{
    if ((Nm_Bus(nmNetworkHandle) != NULL_PTR) &&
        (Nm_Notifications.TxTimeoutException != NULL)) {
        Nm_Notifications.TxTimeoutException(nmNetworkHandle);
    }
}

#define NM_STOP_SEC_CODE
#include "Nm_MemMap.h" /* IWYU pragma: keep */
