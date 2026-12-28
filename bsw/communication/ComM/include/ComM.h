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
 * @file ComM.h
 * @brief Arbitrate direct user requests on serial CAN networks.
 */

#ifndef COMM_H
#define COMM_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "ComStack_Types.h"
#include "Rte_ComM_Type.h"
#include "Std_Types.h"

/** @brief Communication Manager module identifier. */
#define COMM_MODULE_ID 12u

/**
 * @brief Development errors reported to Det.
 * @see SWS_ComM_00234
 */
#define COMM_E_UNINIT           0x01u
#define COMM_E_WRONG_PARAMETERS 0x02u
#define COMM_E_PARAM_POINTER    0x03u
#define COMM_E_INIT_FAILED      0x04u

/* MISRA C:2025 D4.5 deviation. AUTOSAR specifies both the COMM_INIT
 * status and the ComM_Init service. Renaming either would break callers. */
/**
 * @brief Initialization status of the ComM services.
 * @see SWS_ComM_00668
 */
typedef enum
{
    COMM_UNINIT = 0, /**< Reset, stopped or invalid configuration. */
    COMM_INIT = 1    /**< Accept requests and process callbacks. */
} ComM_InitStatusType;

/**
 * @brief Optional synchronous indications. Both functions may submit votes.
 * @note Serialize scheduling, initialization and lower-layer indications.
 * @see SWS_ComM_00162
 */
typedef struct
{
    void (*ChannelMode)(NetworkHandleType channel,
                        ComM_ModeType mode); /**< BswM binding or NULL. */
    void (*UserMode)(ComM_UserHandleType user,
                     ComM_ModeType mode); /**< RTE binding or NULL. */
} ComM_ConfigType;

/**
 * @brief Clear requests, permissions and timers. Reject invalid ECU tables.
 * @param[in] ConfigPtr Optional callbacks, copied before returning.
 * @pre Stop the stack before restarting it. Initialize before CanSM reports.
 * @note Serial task only. Invalid tables leave ComM uninitialized.
 * @warning With DET enabled, invalid tables stop execution.
 * @see SWS_ComM_00146
 */
void ComM_Init(const ComM_ConfigType *ConfigPtr);

/**
 * @brief Stop only after all requests, indications and active modes clear.
 * @note Serial task only. Pending work keeps ComM initialized.
 * @warning Before initialization the call stops execution with DET on
 *          and has no effect with DET off.
 * @see SWS_ComM_00794
 */
void ComM_DeInit(void);

/**
 * @brief Read the status, including before initialization.
 * @param[out] Status Non-null destination, written only on success.
 * @retval E_OK Status stored.
 * @retval E_NOT_OK Null output with DET disabled.
 * @note Call from the serial host task.
 * @warning With DET enabled, a null output stops execution.
 * @see SWS_ComM_00242
 */
Std_ReturnType ComM_GetStatus(ComM_InitStatusType *Status);

/**
 * @brief Replace the previous request of a direct user.
 * @param[in] User Configured ID, 0 to 65534.
 * @param[in] ComMode COMM_NO_COMMUNICATION or COMM_FULL_COMMUNICATION.
 * @retval E_OK Stored for arbitration. The bus may still be asleep.
 * @retval E_NOT_OK With DET off, uninitialized, unknown user or invalid mode.
 * @note Serial task or mode observer. Rejection preserves the last request.
 * @warning With DET enabled, these development errors stop execution.
 * @see SWS_ComM_00110, SWS_ComM_00500
 */
Std_ReturnType ComM_RequestComMode(ComM_UserHandleType User,
                                   ComM_ModeType ComMode);

/**
 * @brief Read a user's last request independently of other users.
 * @param[in] User Configured direct user ID.
 * @param[out] ComMode Non-null output, unchanged on failure.
 * @retval E_OK Request stored, initially COMM_NO_COMMUNICATION.
 * @retval E_NOT_OK With DET off, uninitialized, invalid user or null output.
 * @note Call from the serial task or a mode observer.
 * @warning With DET enabled, these development errors stop execution.
 * @see SWS_ComM_00079
 */
Std_ReturnType ComM_GetRequestedComMode(ComM_UserHandleType User,
                                        ComM_ModeType *ComMode);

/**
 * @brief Query CanSM and return the lowest mode of all associated channels.
 * @param[in] User Configured direct user ID.
 * @param[out] ComMode Non-null output, unchanged on failure.
 * @retval E_OK Current mode stored.
 * @retval E_NOT_OK Bus query failed or, with DET off, invalid input or state.
 * @note Call from the serial task or a mode observer.
 * @warning With DET enabled, invalid input or missing initialization stops
 *          execution.
 * @see SWS_ComM_00083, SWS_ComM_00084, SWS_ComM_00176
 */
Std_ReturnType ComM_GetCurrentComMode(ComM_UserHandleType User,
                                      ComM_ModeType *ComMode);

/**
 * @brief Publish an established bus mode without replacing user requests.
 * @param[in] Channel Physical CanSM handle.
 * @param[in] ComMode Established No, Silent or Full mode.
 * @note Serial CanSM callback. Full can resume Nm during Prepare Bus Sleep.
 * @warning Before initialization or on an invalid handle or mode, DET stops
 *          execution. With DET off the indication is ignored.
 * @see SWS_ComM_00675
 */
void ComM_CanSM_ModeIndication(NetworkHandleType Channel,
                               ComM_ModeType ComMode);

#endif /* COMM_H */
