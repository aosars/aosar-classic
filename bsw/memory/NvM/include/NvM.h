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
 * @file NvM.h
 * @brief Serial NvM service for one block and optional temporary RAM.
 */

#ifndef NVM_H
#define NVM_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "Std_Types.h"

/** @brief NVRAM Manager module identifier. */
#define NVM_MODULE_ID 20u

/** @brief Development errors.
 * @see SWS_NvM_91004
 */
#define NVM_E_PARAM_BLOCK_ID 0x0Au
#define NVM_E_PARAM_ADDRESS  0x0Du
#define NVM_E_PARAM_POINTER  0x0Fu
#define NVM_E_UNINIT         0x14u
#define NVM_E_BLOCK_PENDING  0x15u
#define NVM_E_BLOCK_CONFIG   0x18u

/** @brief Single-block request result.
 * @see SWS_NvM_00470
 */
typedef uint8 NvM_RequestResultType;
#define NVM_REQ_OK      0u
#define NVM_REQ_NOT_OK  1u
#define NVM_REQ_PENDING 2u

/** @brief Logical single-block identifier, 2 through 65535.
 * @see SWS_NvM_00471
 */
typedef uint16 NvM_BlockIdType;

/** @brief Permanent RAM and serialized, exact-length backend operations. */
typedef struct
{
    NvM_BlockIdType Id; /**< Logical block handle. */
    uint16 Length;      /**< Nonzero configured byte count. */
    uint8 *Ram;         /**< Static image of Length bytes. */
    Std_ReturnType (*Read)(uint16 id, uint8 *data,
                           uint16 length); /**< Exact read. */
    Std_ReturnType (*Write)(uint16 id, const uint8 *data,
                            uint16 length); /**< Atomic write. */
} NvM_ConfigType;

/** @brief Selected ECU binding, immutable throughout the process. */
extern const NvM_ConfigType NvM_Block;

/**
 * @brief Initialize the single-block queue when idle.
 * @param[in] ConfigPtr NULL_PTR selects the precompiled block.
 * @see SWS_NvM_00447
 */
void NvM_Init(const NvM_ConfigType *ConfigPtr);

/**
 * @brief Get the current or most recently completed job result.
 * @param[in] BlockId Configured block handle.
 * @param[out] RequestResultPtr Non-null destination, unchanged on error.
 * @retval E_OK The result was written.
 * @retval E_NOT_OK Invalid request or uninitialized queue.
 * @see SWS_NvM_00451
 */
Std_ReturnType NvM_GetErrorStatus(NvM_BlockIdType BlockId,
                                  NvM_RequestResultType *RequestResultPtr);

/**
 * @brief Queue an exact-length read into permanent or caller-provided RAM.
 * @param[in] BlockId Configured block handle.
 * @param[out] NvM_DstPtr Static writable uint8 array of NvM_Block.Length bytes
 * or NULL_PTR for the permanent block. Reserve until the job completes.
 * @note On failure the destination may contain partial data. Discard it.
 * @retval E_OK The request is pending.
 * @retval E_NOT_OK Invalid request, uninitialized queue or block busy.
 * @see SWS_NvM_00454
 */
Std_ReturnType NvM_ReadBlock(NvM_BlockIdType BlockId, void *NvM_DstPtr);

/**
 * @brief Queue a write from permanent or caller-provided RAM.
 * @param[in] BlockId Configured block handle.
 * @param[in] NvM_SrcPtr Static uint8 array of NvM_Block.Length bytes or
 * NULL_PTR for the permanent block. Keep unchanged until completion.
 * @retval E_OK The request is pending.
 * @retval E_NOT_OK Invalid request, uninitialized queue or block busy.
 * @see SWS_NvM_00455
 */
Std_ReturnType NvM_WriteBlock(NvM_BlockIdType BlockId, const void *NvM_SrcPtr);

#endif /* NVM_H */
