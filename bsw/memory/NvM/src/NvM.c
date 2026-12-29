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
 * @file NvM.c
 * @brief One queued block request with an optional job-specific buffer.
 */

#include "NvM.h"
#include "SchM_NvM.h"
#include "Std_Types.h"
#if (NVM_DEV_ERROR_DETECT) == STD_ON
#include "Det.h"
#endif /* (NVM_DEV_ERROR_DETECT) == STD_ON */

#include <stddef.h>

#if (NVM_AR_RELEASE_MAJOR_VERSION != 4u) || \
    (NVM_AR_RELEASE_MINOR_VERSION != 12u) || \
    (NVM_AR_RELEASE_REVISION_VERSION != 0u) || (NVM_SW_MAJOR_VERSION != 0u) || \
    (NVM_SW_MINOR_VERSION != 0u) || (NVM_SW_PATCH_VERSION != 0u)
#error "Inconsistent NvM version"
#endif /* NvM header and source versions */

#define NVM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "NvM_MemMap.h"

/* One pending request owns one static byte array. Clear both references
 * before publishing the result, including when the backend failed. */
static boolean NvM_Ready;
static uint8 *NvM_Destination;
static const uint8 *NvM_Source;
static NvM_RequestResultType NvM_Result;

#define NVM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "NvM_MemMap.h"

#define NVM_START_SEC_CODE
#include "NvM_MemMap.h"

/* MISRA C:2025 R17.11 deviation. Det_ReportError stops with DET on. */
static void NvM_Error(uint8 api, uint8 error)
{
#if (NVM_DEV_ERROR_DETECT) == STD_ON
    (void)Det_ReportError(NVM_MODULE_ID, 0u, api, error);
#else
    (void)api;
    (void)error;
#endif /* (NVM_DEV_ERROR_DETECT) == STD_ON */
}

void NvM_Init(const NvM_ConfigType *ConfigPtr)
{
    if (NvM_Result == NVM_REQ_PENDING) {
        NvM_Error(0x00u, NVM_E_BLOCK_PENDING);
    } else if ((ConfigPtr != NULL_PTR) || (NvM_Block.Id < 2u) ||
               (NvM_Block.Length == 0u) || (NvM_Block.Ram == NULL_PTR) ||
               (NvM_Block.Read == NULL) || (NvM_Block.Write == NULL)) {
        NvM_Error(0x00u, NVM_E_BLOCK_CONFIG);
    } else {
        NvM_Result = NVM_REQ_OK;
        NvM_Ready = TRUE;
    }
}

static boolean NvM_Valid(uint8 api, NvM_BlockIdType id)
{
    if (!NvM_Ready) {
        NvM_Error(api, NVM_E_UNINIT);
    } else if (id != NvM_Block.Id) {
        NvM_Error(api, NVM_E_PARAM_BLOCK_ID);
    } else {
        return TRUE;
    }
    return FALSE;
}

Std_ReturnType NvM_GetErrorStatus(NvM_BlockIdType BlockId,
                                  NvM_RequestResultType *RequestResultPtr)
{
    if (!NvM_Valid(0x04u, BlockId)) {
        return E_NOT_OK;
    }
    if (RequestResultPtr == NULL_PTR) {
        NvM_Error(0x04u, NVM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *RequestResultPtr = NvM_Result;
    return E_OK;
}

static Std_ReturnType NvM_Queue(uint8 api, NvM_BlockIdType id,
                                uint8 *destination, const uint8 *source)
{
    if (!NvM_Valid(api, id)) {
        return E_NOT_OK;
    }
    if (NvM_Result == NVM_REQ_PENDING) {
        NvM_Error(api, NVM_E_BLOCK_PENDING);
        return E_NOT_OK;
    }
    NvM_Destination = destination;
    NvM_Source = source;
    NvM_Result = NVM_REQ_PENDING;
    return E_OK;
}

Std_ReturnType NvM_ReadBlock(NvM_BlockIdType BlockId, void *NvM_DstPtr)
{
    /* MISRA C:2025 R11.5. The API accepts only a static uint8 buffer
     * of the configured length. NULL_PTR selects the permanent array. */
    uint8 *const destination = NvM_DstPtr;
    return NvM_Queue(0x06u, BlockId,
                     (destination != NULL_PTR) ? destination : NvM_Block.Ram,
                     NULL_PTR);
}

Std_ReturnType NvM_WriteBlock(NvM_BlockIdType BlockId, const void *NvM_SrcPtr)
{
    /* MISRA C:2025 R11.5. Same byte-array contract, preserving const. */
    const uint8 *const source = NvM_SrcPtr;
    return NvM_Queue(0x07u, BlockId, NULL_PTR,
                     (source != NULL_PTR) ? source : NvM_Block.Ram);
}

void NvM_MainFunction(void)
{
    if (NvM_Result == NVM_REQ_PENDING) {
        const Std_ReturnType result =
            (NvM_Source != NULL_PTR)
                ? NvM_Block.Write(NvM_Block.Id, NvM_Source, NvM_Block.Length)
                : NvM_Block.Read(NvM_Block.Id, NvM_Destination,
                                 NvM_Block.Length);
        NvM_Destination = NULL_PTR;
        NvM_Source = NULL_PTR;
        if (result == E_OK) {
            NvM_Result = NVM_REQ_OK;
        } else {
            NvM_Result = NVM_REQ_NOT_OK;
        }
    }
}

#define NVM_STOP_SEC_CODE
#include "NvM_MemMap.h"
