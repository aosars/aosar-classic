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
 * @file CanSM.h
 * @brief Declare CAN network mode requests, queries and diagnostics.
 */

#ifndef CANSM_H
#define CANSM_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "CanSM_Cfg.h"
#include "ComStack_Types.h"
#include "Rte_ComM_Type.h"
#include "Std_Types.h"

/** @brief CAN State Manager identifier in the BSW module list. */
#define CANSM_MODULE_ID 140u

/** @name Development errors
 * @see SWS_CanSM_00654
 * @{ */
#define CANSM_E_UNINIT                 0x01u
#define CANSM_E_PARAM_POINTER          0x02u
#define CANSM_E_INVALID_NETWORK_HANDLE 0x03u
#define CANSM_E_PARAM_CONTROLLER       0x04u
#define CANSM_E_PARAM_TRANSCEIVER      0x05u
#define CANSM_E_NOT_IN_NO_COM          0x0Bu
/** @} */

/**
 * @brief Mode request retry limit exceeded.
 * @see SWS_CanSM_00664
 */
#define CANSM_E_MODE_REQUEST_TIMEOUT 0x0Au

/**
 * @brief Select the configured L1/L2 delay.
 * @see SWS_CanSM_00637
 */
#define CANSM_BUSOFF_CONFIGURED 255u

/**
 * @brief Network states reported to BswM.
 * @see SWS_CanSM_00598
 */
typedef enum
{
    CANSM_BSWM_NO_COMMUNICATION,
    CANSM_BSWM_SILENT_COMMUNICATION,
    CANSM_BSWM_FULL_COMMUNICATION,
    CANSM_BSWM_BUS_OFF,
    CANSM_BSWM_CHANGE_BAUDRATE
} CanSM_BswMCurrentStateType;

/**
 * @brief Opaque post-build configuration.
 * @see SWS_CanSM_00597
 */
typedef struct CanSM_ConfigType CanSM_ConfigType;

/**
 * @brief Schedule the initial transition to no communication.
 * @param[in] ConfigPtr Pass NULL_PTR for the pre-compile configuration.
 * @pre Call once at ECU startup before enabling controller notifications.
 * @note Non-reentrant. Repeated initialization preserves controller modes.
 *       A non-null configuration is rejected without changing state.
 * @warning With development detection enabled a bad pointer stops execution.
 * @see SWS_CanSM_00023
 */
void CanSM_Init(const CanSM_ConfigType *ConfigPtr);

/**
 * @brief Return CanSM to its uninitialized state.
 * @pre All networks have reached no communication. Drain callbacks first.
 * @note Non-reentrant. Premature calls leave the network intact and stop
 *       through Det when development checks are enabled.
 * @see SWS_CanSM_91001, SWS_CanSM_00660
 */
void CanSM_DeInit(void);

#if (CANSM_SET_BAUDRATE_API) == STD_ON
/**
 * @brief Request a baud profile change for every controller on a network.
 * @param[in] Network Configured ComM network handle.
 * @param[in] BaudRateConfigID Driver configuration ID shared by the network.
 * @retval E_OK Request accepted for processing by CanSM_MainFunction.
 * @retval E_NOT_OK Uninitialized, unknown network or outside Full.
 * @note Serialize requests on the same network. Acceptance does not confirm
 *       the driver configuration. The latest undispatched request wins.
 * @warning With development checks enabled, invalid handles and calls
 *          before initialization terminate through Det.
 * @see SWS_CanSM_00561, SWS_CanSM_00503, SWS_CanSM_00507
 */
Std_ReturnType CanSM_SetBaudrate(NetworkHandleType Network,
                                 uint16 BaudRateConfigID);
#endif /* (CANSM_SET_BAUDRATE_API) == STD_ON */

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
/**
 * @brief Switch the ECU between real and simulated transmission.
 * @param[in] CanSM_Passive TRUE for passive operation, FALSE for active.
 * @retval E_OK All eligible channels use the requested mode.
 * @retval E_NOT_OK Not initialized or a CanIf operation failed.
 * @note Synchronous, non-reentrant. Blocked channels stay blocked.
 *       A failed switch may be partial. Repeat the request to retry.
 * @warning Calls before initialization stop through Det when enabled.
 * @see SWS_CanSM_00644, SWS_CanSM_00649, SWS_CanSM_00650
 */
Std_ReturnType CanSM_SetEcuPassive(boolean CanSM_Passive);
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

/**
 * @brief Accept an EcuM trigger to start wakeup validation.
 * @param[in] network Configured ComM channel handle.
 * @retval E_OK Trigger accepted for an initialized, configured network.
 * @retval E_NOT_OK Uninitialized module or unknown handle.
 * @note Non-reentrant. Only No and its shutdown path enter validation.
 *       Controller requests run in CanSM_MainFunction with Tx blocked.
 * @warning Development checks terminate through Det on invalid calls.
 * @see SWS_CanSM_00609, SWS_CanSM_00616
 */
Std_ReturnType CanSM_StartWakeupSource(NetworkHandleType network);

/**
 * @brief Accept an EcuM trigger to abort wakeup validation.
 * @param[in] network Configured ComM channel handle.
 * @retval E_OK Trigger accepted for an initialized, configured network.
 * @retval E_NOT_OK Uninitialized module or unknown handle.
 * @note Non-reentrant. Only an outstanding validation returns to shutdown.
 * @warning Development checks terminate through Det on invalid calls.
 * @see SWS_CanSM_00610, SWS_CanSM_00622
 */
Std_ReturnType CanSM_StopWakeupSource(NetworkHandleType network);

/**
 * @brief Replace the last accepted network request.
 * @param[in] network Configured ComM channel handle.
 * @param[in] mode No, silent or full communication.
 * @retval E_OK Accepted for processing by CanSM_MainFunction.
 * @retval E_NOT_OK Invalid input or initial shutdown still pending.
 * @note Serialize requests per network. Drain writes before Silent unless
 *       the host drain hook is enabled.
 * @warning Uninitialized access or an invalid handle terminates through Det
 *          when development checks are enabled.
 * @see SWS_CanSM_00062, SWS_CanSM_00555, SWS_CanSM_00635
 */
Std_ReturnType CanSM_RequestComMode(NetworkHandleType network,
                                    ComM_ModeType mode);

/**
 * @brief Read the last established network mode.
 * @param[in] network Configured ComM channel handle.
 * @param[out] mode Non-null storage, unchanged on failure.
 * @retval E_OK Current mode stored, initially COMM_NO_COMMUNICATION.
 * @retval E_NOT_OK Uninitialized module, unknown handle or null output.
 * @warning Development checks terminate through Det on these errors.
 * @see SWS_CanSM_00063, SWS_CanSM_00282
 */
Std_ReturnType CanSM_GetCurrentComMode(NetworkHandleType network,
                                       ComM_ModeType *mode);

#endif /* CANSM_H */
