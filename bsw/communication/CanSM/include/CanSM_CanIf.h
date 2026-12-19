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
 * @file CanSM_CanIf.h
 * @brief Declare CanIf indications and the CanNm timeout notification.
 */

#ifndef CANSM_CANIF_H
#define CANSM_CANIF_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "CanSM_Cfg.h"
#include "ComStack_Types.h"
#include "Can_GeneralTypes.h"
#include "Platform_Types.h"
#include "Std_Types.h"

/**
 * @brief Record a confirmed controller mode without changing network mode.
 * @param[in] ControllerId CanIf controller handle, not a network handle.
 * @param[in] ControllerMode Mode confirmed by the CAN driver.
 * @pre CanSM is initialized. Serialize indications for the same controller.
 * @note Invalid handles and pre-init calls leave observations unchanged.
 * @warning With development detection enabled either error stops execution
 *          after reporting to Det.
 * @see SWS_CanSM_00396, SWS_CanSM_00638
 */
void CanSM_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode);

/**
 * @brief Record a bus-off stop for recovery on the next scheduled tick.
 * @param[in] ControllerId CanIf controller handle.
 * @pre Initialize CanSM and serialize events for the same controller.
 * @warning With development checks enabled, invalid handles and calls
 *          before initialization terminate through Det.
 * @see SWS_CanSM_00064, SWS_CanSM_00638
 */
void CanSM_ControllerBusOff(uint8 ControllerId);

/**
 * @brief Record a CanNm message timeout in stable Full communication.
 * @param[in] Channel Configured CanSM network handle.
 * @note The main function restarts the controllers without a mode change.
 * @warning Uninitialized or invalid calls stop through Det when enabled.
 * @see SWS_CanSM_00410, SWS_CanSM_00584
 */
void CanSM_TxTimeoutException(NetworkHandleType Channel);

#if (CANSM_TRCV_SUPPORT) == STD_ON
/**
 * @name Transceiver callbacks
 * @note Serialize callbacks on the host task. Unknown handles and pre-init
 *       calls leave state unchanged and do not reach CanNm.
 * @warning With development checks enabled, either error terminates via Det.
 * @{
 */
/**
 * @brief Record completion of the requested normal or standby mode.
 * @param[in] TransceiverId Configured CanIf transceiver handle.
 * @param[in] TransceiverMode Confirmed mode. Sleep indications are ignored.
 * @see SWS_CanSM_00399
 */
void CanSM_TransceiverModeIndication(uint8 TransceiverId,
                                     CanTrcv_TrcvModeType TransceiverMode);

/**
 * @brief Confirm completion of a pending wake flag clear.
 * @param[in] Transceiver Configured CanIf transceiver handle.
 * @see SWS_CanSM_00413
 */
void CanSM_ClearTrcvWufFlagIndication(uint8 Transceiver);

/**
 * @brief Confirm the wake flag check independently of its result.
 * @param[in] Transceiver Configured CanIf transceiver handle.
 * @see SWS_CanSM_00416
 */
void CanSM_CheckTransceiverWakeFlagIndication(uint8 Transceiver);

/**
 * @brief Notify CanNm that the network transceiver supports PN.
 * @param[in] TransceiverId Configured CanIf transceiver handle.
 * @see SWS_CanSM_00419, SWS_CanSM_00422
 */
void CanSM_ConfirmPnAvailability(uint8 TransceiverId);
/** @} */
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */

#endif /* CANSM_CANIF_H */
