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
 * @file Can.h
 * @brief Control the serial host CAN driver and its transmit mailbox.
 */

#ifndef CAN_H
#define CAN_H

#include "Can_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Std_Types.h"

/** @brief Driver identity and null argument diagnostic. */
#if (CAN_DEV_ERROR_DETECT) == STD_ON
#define CAN_MODULE_ID 80u
#endif /* (CAN_DEV_ERROR_DETECT) == STD_ON */
#define CAN_E_PARAM_POINTER     0x01u
#define CAN_E_PARAM_HANDLE      0x02u
#define CAN_E_PARAM_DATA_LENGTH 0x03u
#define CAN_E_UNINIT            0x05u

/** @brief Opaque CAN configuration. The host uses pre-compile settings. */
typedef struct Can_ConfigType Can_ConfigType;

/**
 * @brief Initialize all configured host controllers in CAN_CS_STOPPED.
 * @param[in] Config Pass NULL_PTR for pre-compile configuration.
 * @pre The driver is uninitialized. Invalid or repeated calls do nothing.
 * @see SWS_Can_00223, SWS_Can_00259
 */
void Can_Init(const Can_ConfigType *Config);

/**
 * @brief Release the host controllers after callbacks have returned.
 * @pre Stop every controller first. A running member prevents deinit.
 * @see SWS_Can_91002
 */
void Can_DeInit(void);

#if (CAN_SET_BAUDRATE_API) == STD_ON
/**
 * @brief Select the nominal and FD data rates on one host controller.
 * @param[in] Controller Configured host controller.
 * @param[in] BaudRateConfigID Profile from Can_Cfg.h.
 * @retval E_OK Selected without changing the controller mode.
 * @retval E_NOT_OK Invalid request or nominal rate change outside STOPPED.
 * @note The serial host permits a data phase change without a reset.
 * @see SWS_CAN_00491, SWS_Can_00256, SWS_Can_00260
 */
Std_ReturnType Can_SetBaudrate(uint8 Controller, uint16 BaudRateConfigID);
#endif /* (CAN_SET_BAUDRATE_API) == STD_ON */

/**
 * @brief Request a controller transition on the serial host.
 * @param[in] Controller Configured controller handle.
 * @param[in] Transition Start from stopped, stop from started or sleep,
 *                       or enter logical sleep from stopped or sleep.
 * @retval E_OK The host indicated the reached mode before returning.
 * @retval E_NOT_OK Invalid handle, transition or callback reentry.
 * @note A stop cancels the mailbox before notifying CanIf.
 * @see SWS_Can_00230, SWS_Can_00282
 */
Std_ReturnType Can_SetControllerMode(uint8 Controller,
                                     Can_ControllerStateType Transition);

/**
 * @brief Read the actual mode of one host controller.
 * @param[in] Controller Configured controller handle.
 * @param[out] ControllerModePtr Non-null storage for the current mode.
 * @retval E_OK Mode stored.
 * @retval E_NOT_OK Invalid input or inactive driver. Output unchanged.
 * @see SWS_Can_91014
 */
Std_ReturnType
Can_GetControllerMode(uint8 Controller,
                      Can_ControllerStateType *ControllerModePtr);

/**
 * @brief Request a non-blocking write to one transmit mailbox.
 *
 * @param[in] Hth Configured transmit hardware object on a started controller.
 * @param[in] PduInfo Standard or extended ID with 1 to 8 readable bytes,
 *                    or up to 64 with AOSAR_CAN_FD_FLAG. A null SDU requests
 *                    a pull on enabled hardware. Borrowed until return.
 * @retval E_OK Frame and software handle copied for later confirmation.
 * @retval CAN_BUSY Mailbox occupied or held while draining. No write accepted.
 * @retval E_NOT_OK Request rejected without scheduling a confirmation.
 * @note An idle HTH may call CanIf_TriggerTransmit synchronously.
 *       Controller transitions and completion remain serialized.
 * @warning With driver detection enabled, invalid handles, uninitialized
 *          writes, excessive lengths and null inputs stop the host. A null
 *          SDU is valid only on a pull-enabled HTH.
 * @see SWS_Can_00216, SWS_Can_00217, SWS_Can_00218, SWS_Can_00219
 * @see SWS_Can_00503, SWS_Can_00504, SWS_Can_00505, SWS_Can_00506
 * @see SWS_Can_00233
 */
Std_ReturnType Can_Write(Can_HwHandleType Hth, const Can_PduType *PduInfo);

#endif /* CAN_H */
