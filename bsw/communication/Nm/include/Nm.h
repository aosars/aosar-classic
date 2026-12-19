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
 * @file Nm.h
 * @brief Declare the Nm network management services.
 */

#ifndef NM_H
#define NM_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "ComStack_Types.h"
#include "NmStack_Types.h"
#include "Std_Types.h"

/* MISRA C:2025 R2.5. Publish the ID independently of local reporting. */
/** @brief Network Management Interface identifier. */
#define NM_MODULE_ID 29u

/* MISRA C:2025 D4.8. Nm_Init callers construct this table even though
 * bus modules only use the notification services in this header. */
/** @brief Optional ECU notifications. Callbacks run on the caller's stack. */
typedef struct
{
    void (*NetworkStart)(
        NetworkHandleType network); /**< Notify passive network startup. */
    void (*ModeChanged)(
        NetworkHandleType network,
        Nm_ModeType mode); /**< Report entry into a new network mode. */
    void (*TxTimeoutException)(
        NetworkHandleType network); /**< Report a transmission timeout. */
} Nm_ConfigType;

/**
 * @brief Initialize dispatch for the preconfigured networks.
 * @param[in] ConfigPtr Optional notification bindings copied at startup.
 * @pre Initialize each configured BusNm before requesting communication.
 * @see SWS_Nm_00030
 */
void Nm_Init(const Nm_ConfigType *ConfigPtr);

/**
 * @brief Start passively without requesting communication.
 * @param[in] NetworkHandle Configured network handle.
 * @retval E_OK Entered network mode from sleep or prepare bus sleep.
 * @retval E_NOT_OK Already active, unknown or uninitialized network.
 * @note The mode indication runs synchronously. Transmission is scheduled.
 */
Std_ReturnType Nm_PassiveStartUp(NetworkHandleType NetworkHandle);

/**
 * @brief Request network communication.
 * @param[in] NetworkHandle Configured network handle.
 * @retval E_OK The local request is active. Transmission is scheduled.
 * @retval E_NOT_OK Unknown or uninitialized network.
 * @note Waking from sleep can notify the upper layer before return.
 */
Std_ReturnType Nm_NetworkRequest(NetworkHandleType NetworkHandle);

/**
 * @brief Release the local communication request.
 * @param[in] NetworkHandle Configured network handle.
 * @retval E_OK Released the local request. Sleep depends on bus activity.
 * @retval E_NOT_OK Unknown or uninitialized network.
 */
Std_ReturnType Nm_NetworkRelease(NetworkHandleType NetworkHandle);

/**
 * @brief Request repeat messages from normal operation or ready sleep.
 * @param[in] NetworkHandle Configured CAN NM network.
 * @retval E_OK The next repeat phase transmits the local request bit.
 * @retval E_NOT_OK Wrong state, unsupported or unavailable network.
 * @see SWS_Nm_00038
 */
Std_ReturnType Nm_RepeatMessageRequest(NetworkHandleType NetworkHandle);

/**
 * @brief Read the last valid NM frame.
 * @param[in] NetworkHandle Configured CAN NM network.
 * @param[out] nmPduData Eight writable bytes, unchanged on failure.
 * @retval E_OK Copied the most recent eight bytes.
 * @retval E_NOT_OK No reception, invalid output or unavailable network.
 * @see SWS_Nm_00037
 */
Std_ReturnType Nm_GetPduData(NetworkHandleType NetworkHandle, uint8 *nmPduData);

/**
 * @brief Read the source node of the last valid NM frame.
 * @param[in] NetworkHandle Configured CAN NM network.
 * @param[out] nmNodeIdPtr One writable byte, unchanged on failure.
 * @retval E_OK Copied the source identifier.
 * @retval E_NOT_OK No reception, invalid output or unavailable network.
 * @see SWS_Nm_00039
 */
Std_ReturnType Nm_GetNodeIdentifier(NetworkHandleType NetworkHandle,
                                    uint8 *nmNodeIdPtr);

/**
 * @brief Read the configured local node identifier.
 * @param[in] NetworkHandle Configured CAN NM network.
 * @param[out] nmNodeIdPtr One writable byte, unchanged on failure.
 * @retval E_OK Copied the local identifier.
 * @retval E_NOT_OK Invalid output or unavailable network.
 * @see SWS_Nm_00040
 */
Std_ReturnType Nm_GetLocalNodeIdentifier(NetworkHandleType NetworkHandle,
                                         uint8 *nmNodeIdPtr);

/**
 * @brief Read the protocol state and operating mode together.
 * @param[in] nmNetworkHandle Configured network handle.
 * @param[out] nmStatePtr Current state, unchanged on failure.
 * @param[out] nmModePtr Current mode, unchanged on failure.
 * @retval E_OK Returned a consistent snapshot on the serial host.
 * @retval E_NOT_OK Invalid output, unknown or uninitialized network.
 */
Std_ReturnType Nm_GetState(NetworkHandleType nmNetworkHandle,
                           Nm_StateType *nmStatePtr, Nm_ModeType *nmModePtr);

/**
 * @brief Notify a wakeup request without starting communication.
 * @param[in] nmNetworkHandle Network reported by its configured BusNm.
 */
void Nm_NetworkStartIndication(NetworkHandleType nmNetworkHandle);

/**
 * @brief Indicate entry into network mode.
 * @param[in] nmNetworkHandle Network reported by its configured BusNm.
 */
void Nm_NetworkMode(NetworkHandleType nmNetworkHandle);

/**
 * @brief Indicate entry into prepare bus sleep.
 * @param[in] nmNetworkHandle Network reported by its configured BusNm.
 */
void Nm_PrepareBusSleepMode(NetworkHandleType nmNetworkHandle);

/**
 * @brief Indicate entry into bus sleep.
 * @param[in] nmNetworkHandle Network reported by its configured BusNm.
 */
void Nm_BusSleepMode(NetworkHandleType nmNetworkHandle);

/**
 * @brief Notify the optional observer of a failed NM transmission.
 * @param[in] nmNetworkHandle Network reported by the configured BusNm.
 * @note Ignore unknown handles and calls before Nm_Init.
 * @see SWS_Nm_00234, SWS_CanNm_00066
 */
void Nm_TxTimeoutException(NetworkHandleType nmNetworkHandle);

#endif /* NM_H */
