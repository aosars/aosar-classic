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
 * @file Aosar_HostCanPn.h
 * @brief Declare the transceiver and CanNm bindings supplied by a PN host.
 */

#ifndef AOSAR_HOSTCANPN_H
#define AOSAR_HOSTCANPN_H

#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Accept a transceiver request and indicate completion to CanSM.
 * @param[in] TransceiverId Configured CanIf transceiver.
 * @param[in] TransceiverMode Normal or standby mode.
 * @retval E_OK Request accepted. The indication may be synchronous.
 * @retval E_NOT_OK Request rejected.
 */
Std_ReturnType CanIf_SetTrcvMode(uint8 TransceiverId,
                                 CanTrcv_TrcvModeType TransceiverMode);

/**
 * @brief Request a wake flag clear.
 * @param[in] TransceiverId Configured CanIf transceiver.
 * @retval E_OK Request accepted. The indication may be synchronous.
 * @retval E_NOT_OK Request rejected.
 * @see SWS_CANIF_00760
 */
Std_ReturnType CanIf_ClearTrcvWufFlag(uint8 TransceiverId);

/** @brief Request a wake flag check and indicate its completion.
 * @param[in] TransceiverId Configured CanIf transceiver.
 * @retval E_OK Request accepted. The indication may be synchronous.
 * @retval E_NOT_OK Request rejected.
 */
Std_ReturnType CanIf_CheckTrcvWakeFlag(uint8 TransceiverId);

/**
 * @brief Report PN availability to the network owner.
 * @param[in] nmChannelHandle CanNm channel on the configured network.
 * @see SWS_CanNm_00344
 */
void CanNm_ConfirmPnAvailability(NetworkHandleType nmChannelHandle);

#endif /* AOSAR_HOSTCANPN_H */
