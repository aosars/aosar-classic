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
 * @file NvM_Block.c
 * @brief Bind the permanent RAM image and the two ECU backend functions.
 */

#include "NvM.h"
#include "Aosar_DemNvM.h"
#include "Aosar_DemNvM_Cfg.h"
#include "Std_Types.h"

#define NVM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "NvM_MemMap.h"

static uint8 NvM_Image[AOSAR_DEM_NVM_BYTES];

#define NVM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "NvM_MemMap.h"

#define NVM_START_SEC_CONST_UNSPECIFIED
#include "NvM_MemMap.h"

const NvM_ConfigType NvM_Block = { .Id = AOSAR_DEM_NVM_ID,
                                   .Length = AOSAR_DEM_NVM_BYTES,
                                   .Ram = NvM_Image,
                                   .Read = Aosar_DemNvM_ReadBlock,
                                   .Write = Aosar_DemNvM_WriteBlock };

#define NVM_STOP_SEC_CONST_UNSPECIFIED
#include "NvM_MemMap.h"
