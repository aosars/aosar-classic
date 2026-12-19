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
 * @file Det.c
 * @brief Dispatch Det reports in the caller's context.
 */

#include "Det.h"
#include "Det_Platform.h"

#include "Std_Types.h"

#include <stddef.h>

/* MISRA C:2025 R8.9 deviation. Det_Init copies this immutable default
 * for a null configuration. CONST mapping requires file scope
 * (SWS_MemMap_00023). */
#define DET_START_SEC_CONST_UNSPECIFIED
#include "Det_MemMap.h" /* IWYU pragma: keep */

static const Det_ConfigType Det_EmptyConfig = {
    .ErrorHooks = NULL_PTR,
    .RuntimeErrorCallouts = NULL_PTR,
};

#define DET_STOP_SEC_CONST_UNSPECIFIED
#include "Det_MemMap.h" /* IWYU pragma: keep */

#define DET_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Det_MemMap.h" /* IWYU pragma: keep */

/* Before Det_Init both lists are empty. A development error still stops
 * execution (SWS_Det_00208). Runtime reports return without dispatch
 * (SWS_Det_00024). The host replaces lists only while reporting is idle. */
static Det_ConfigType Det_Config;

/* Check before entering Det_Notify so a hook cannot re-enter the dispatcher
 * on its own thread (MISRA C:2025 R17.2). */
static DET_CONTEXT_LOCAL boolean Det_InHook;

#define DET_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Det_MemMap.h" /* IWYU pragma: keep */

#define DET_START_SEC_CODE
#include "Det_MemMap.h" /* IWYU pragma: keep */

static void Det_Notify(const Det_HookType *hooks, uint16 hookCount,
                       uint16 moduleId, uint8 instanceId, uint8 apiId,
                       uint8 errorId)
{
    Det_InHook = TRUE;
    /* Run hooks immediately in configuration order (SWS_Det_00014,
     * SWS_Det_00018), preserving the four report fields (SWS_Det_00035). */
    for (uint16 index = 0u; index < hookCount; ++index) {
        if (hooks[index] != NULL) {
            (void)hooks[index](moduleId, instanceId, apiId, errorId);
        }
    }
    Det_InHook = FALSE;
}

void Det_Init(const Det_ConfigType *ConfigPtr)
{
    Det_Config = (ConfigPtr != NULL_PTR) ? *ConfigPtr : Det_EmptyConfig;
}

void Det_Start(void)
{
    /* The host has no deferred initialization. */
}

/* MISRA C:2025 R17.11 deviation. SWS_Det_00009 requires Std_ReturnType
 * even though SWS_Det_00026 requires termination. R17.10 permits
 * _Noreturn only on the void platform stop. */
Std_ReturnType Det_ReportError(uint16 ModuleId, uint8 InstanceId, uint8 ApiId,
                               uint8 ErrorId)
{
    if (!Det_InHook && (Det_Config.ErrorHooks != NULL_PTR)) {
        Det_Notify(Det_Config.ErrorHooks, Det_Config.ErrorHookCount, ModuleId,
                   InstanceId, ApiId, ErrorId);
    }
    Aosar_DetStop();
}

Std_ReturnType Det_ReportRuntimeError(uint16 ModuleId, uint8 InstanceId,
                                      uint8 ApiId, uint8 ErrorId)
{
    if (!Det_InHook && (Det_Config.RuntimeErrorCallouts != NULL_PTR)) {
        Det_Notify(Det_Config.RuntimeErrorCallouts,
                   Det_Config.RuntimeErrorCalloutCount, ModuleId, InstanceId,
                   ApiId, ErrorId);
    }
    return E_OK;
}

#define DET_STOP_SEC_CODE
#include "Det_MemMap.h" /* IWYU pragma: keep */
