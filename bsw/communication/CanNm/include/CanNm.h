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
 * @file CanNm.h
 * @brief Declare the CanNm network management services.
 */

#ifndef CANNM_H
#define CANNM_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "ComStack_Types.h"
#include "NmStack_Types.h"
#include "Std_Types.h"

/** @brief CAN network management module identifier. */
#define CANNM_MODULE_ID 31u

/** @name Runtime errors
 * @see SWS_CanNm_00317
 * @{ */
#define CANNM_E_NET_START_IND   0x04u
#define CANNM_E_NETWORK_TIMEOUT 0x11u
/** @} */

/** @brief Opaque post-build configuration. */
typedef struct CanNm_ConfigType CanNm_ConfigType;

/**
 * @brief Start released in bus sleep after LSduR and CanIf are ready.
 * @param[in] cannmConfigPtr NULL_PTR selects the pre-compile configuration.
 * @see SWS_CanNm_00141, SWS_CanNm_00143
 */
void CanNm_Init(const CanNm_ConfigType *cannmConfigPtr);

/**
 * @brief Start passively without requesting communication.
 * @param[in] nmChannelHandle Configured network handle.
 * @retval E_OK Entered network mode from sleep or prepare bus sleep.
 * @retval E_NOT_OK Already active, unknown or uninitialized network.
 * @note The mode indication runs synchronously. Transmission is scheduled.
 */
Std_ReturnType CanNm_PassiveStartUp(NetworkHandleType nmChannelHandle);

/**
 * @brief Request network communication.
 * @param[in] nmChannelHandle Configured network handle.
 * @retval E_OK The local request is active. Transmission is scheduled.
 * @retval E_NOT_OK Unknown or uninitialized network.
 * @note Waking from sleep can notify the upper layer before return.
 */
Std_ReturnType CanNm_NetworkRequest(NetworkHandleType nmChannelHandle);

/**
 * @brief Release the local communication request.
 * @param[in] nmChannelHandle Configured network handle.
 * @retval E_OK Released the local request. Sleep depends on bus activity.
 * @retval E_NOT_OK Unknown or uninitialized network.
 */
Std_ReturnType CanNm_NetworkRelease(NetworkHandleType nmChannelHandle);

/**
 * @brief Request repeat messages from normal operation or ready sleep.
 * @param[in] nmChannelHandle Configured CAN NM network.
 * @retval E_OK The next repeat phase transmits the local request bit.
 * @retval E_NOT_OK Wrong state, unsupported or unavailable network.
 * @see SWS_CanNm_00112, SWS_CanNm_00120
 */
Std_ReturnType CanNm_RepeatMessageRequest(NetworkHandleType nmChannelHandle);

/**
 * @brief Read the last valid NM frame.
 * @param[in] nmChannelHandle Configured CAN NM network.
 * @param[out] nmPduDataPtr Eight writable bytes, unchanged on failure.
 * @retval E_OK Copied the most recent eight bytes.
 * @retval E_NOT_OK No reception, invalid output or unavailable network.
 * @see SWS_CanNm_00138
 */
Std_ReturnType CanNm_GetPduData(NetworkHandleType nmChannelHandle,
                                uint8 *nmPduDataPtr);

/**
 * @brief Read the source node of the last valid NM frame.
 * @param[in] nmChannelHandle Configured CAN NM network.
 * @param[out] nmNodeIdPtr One writable byte, unchanged on failure.
 * @retval E_OK Copied the source identifier.
 * @retval E_NOT_OK No reception, invalid output or unavailable network.
 * @see SWS_CanNm_00132
 */
Std_ReturnType CanNm_GetNodeIdentifier(NetworkHandleType nmChannelHandle,
                                       uint8 *nmNodeIdPtr);

/**
 * @brief Read the configured local node identifier.
 * @param[in] nmChannelHandle Configured CAN NM network.
 * @param[out] nmNodeIdPtr One writable byte, unchanged on failure.
 * @retval E_OK Copied the local identifier.
 * @retval E_NOT_OK Invalid output or unavailable network.
 * @see SWS_CanNm_00133
 */
Std_ReturnType CanNm_GetLocalNodeIdentifier(NetworkHandleType nmChannelHandle,
                                            uint8 *nmNodeIdPtr);

/**
 * @brief Read the protocol state and operating mode together.
 * @param[in] nmChannelHandle Configured network handle.
 * @param[out] nmStatePtr Current state, unchanged on failure.
 * @param[out] nmModePtr Current mode, unchanged on failure.
 * @retval E_OK Returned a consistent snapshot on the serial host.
 * @retval E_NOT_OK Invalid output, unknown or uninitialized network.
 */
Std_ReturnType CanNm_GetState(NetworkHandleType nmChannelHandle,
                              Nm_StateType *nmStatePtr, Nm_ModeType *nmModePtr);

/**
 * @brief Process an NM frame from the configured peer.
 * @param[in] RxPduId Local receive handle selected by LSduR.
 * @param[in] PduInfoPtr Eight bytes borrowed until return.
 * @note Ignore invalid handles, null pointers and other lengths.
 *       Bus sleep reports network start synchronously. CanNm also
 *       reports CANNM_E_NET_START_IND to Det.
 */
void CanNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief Complete an accepted asynchronous transmission.
 * @param[in] TxPduId Local confirmation handle.
 * @param[in] result E_OK on transmission or E_NOT_OK after a stop.
 * @note Ignore unknown handles and confirmations without pending work.
 *       Failure calls Nm_TxTimeoutException without restarting the timer.
 */
void CanNm_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);

#endif /* CANNM_H */
