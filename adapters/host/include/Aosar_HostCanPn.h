/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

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
