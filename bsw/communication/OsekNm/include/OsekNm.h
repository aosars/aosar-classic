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
 * @file OsekNm.h
 * @brief Declare the OsekNm network management services.
 */

#ifndef OSEKNM_H
#define OSEKNM_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "ComStack_Types.h"
#include "NmStack_Types.h"
#include "Std_Types.h"

/** @brief Initialize the direct OSEK NM rings in bus sleep. */
void OsekNm_Init(void);

/**
 * @brief Start passively without requesting communication.
 * @param[in] nmChannelHandle Configured network handle.
 * @retval E_OK Entered network mode from sleep or prepare bus sleep.
 * @retval E_NOT_OK Already active, unknown or uninitialized network.
 * @note The mode indication runs synchronously. Transmission is scheduled.
 */
Std_ReturnType OsekNm_PassiveStartUp(NetworkHandleType nmChannelHandle);

/**
 * @brief Request network communication.
 * @param[in] nmChannelHandle Configured network handle.
 * @retval E_OK The local request is active. Transmission is scheduled.
 * @retval E_NOT_OK Unknown or uninitialized network.
 * @note Waking from sleep can notify the upper layer before return.
 */
Std_ReturnType OsekNm_NetworkRequest(NetworkHandleType nmChannelHandle);

/**
 * @brief Release the local communication request.
 * @param[in] nmChannelHandle Configured network handle.
 * @retval E_OK Released the local request. Sleep depends on bus activity.
 * @retval E_NOT_OK Unknown or uninitialized network.
 */
Std_ReturnType OsekNm_NetworkRelease(NetworkHandleType nmChannelHandle);

/**
 * @brief Read the protocol state and operating mode together.
 * @param[in] nmChannelHandle Configured network handle.
 * @param[out] nmStatePtr Current state, unchanged on failure.
 * @param[out] nmModePtr Current mode, unchanged on failure.
 * @retval E_OK Returned a consistent snapshot on the serial host.
 * @retval E_NOT_OK Invalid output, unknown or uninitialized network.
 */
Std_ReturnType OsekNm_GetState(NetworkHandleType nmChannelHandle,
                               Nm_StateType *nmStatePtr,
                               Nm_ModeType *nmModePtr);

/**
 * @brief Process an NM frame from the configured peer.
 * @param[in] RxPduId Local receive handle selected by LSduR.
 * @param[in] PduInfoPtr Eight bytes borrowed until return.
 * @note Ignore invalid handles, null pointers and other lengths.
 *       Bus sleep reports network start synchronously.
 */
void OsekNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief Complete an accepted asynchronous transmission.
 * @param[in] TxPduId Local confirmation handle.
 * @param[in] result E_OK on transmission or E_NOT_OK after a stop.
 * @note Ignore unknown handles and confirmations without pending work.
 *       A failed write can be retried on the next main function call.
 */
void OsekNm_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);

#endif /* OSEKNM_H */
