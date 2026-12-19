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
 * @file Det.h
 * @brief Declare synchronous development and runtime error reporting.
 */

#ifndef DET_H
#define DET_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "Std_Types.h"

/** @brief Module identifier assigned to Det. */
#define DET_MODULE_ID 15u

/**
 * @brief Observe one report synchronously in the reporting context.
 *
 * @param[in] ModuleId Reporting module.
 * @param[in] InstanceId Instance selected by the reporting service.
 * @param[in] ApiId Service that detected the error.
 * @param[in] ErrorId Error code in the reporting module.
 * @return Hook result, ignored by the dispatcher.
 * @note Hooks run in the caller's context. Keep them nonblocking and
 *       reentrant if reports can overlap. A hook must not call its own
 *       reporting service directly or indirectly. Reports of the other
 *       class skip dispatch while the hook runs.
 */
typedef Std_ReturnType (*Det_HookType)(uint16 ModuleId, uint8 InstanceId,
                                       uint8 ApiId, uint8 ErrorId);

/* MISRA C:2025 D4.8. Det_Init callers construct this table even though
 * reporting modules only need the service declarations. */
/**
 * @brief Ordered hook arrays borrowed until the next Det_Init().
 *
 * Each non-null array must hold at least the declared number of entries.
 * A null array disables that list. Null entries are skipped.
 */
typedef struct
{
    const Det_HookType *ErrorHooks;           /**< Development errors. */
    uint16 ErrorHookCount;                    /**< Entries in ErrorHooks. */
    const Det_HookType *RuntimeErrorCallouts; /**< Runtime errors. */
    uint16 RuntimeErrorCalloutCount;          /**< Runtime list length. */
} Det_ConfigType;

/**
 * @brief Replace the active hook lists.
 *
 * @param[in] ConfigPtr Configuration to copy, or NULL_PTR to clear both lists.
 *                      Keep referenced arrays alive and immutable until
 *                      replaced.
 * @pre No reports or other initialization calls are in progress.
 * @note Non-reentrant. The host task owns initialization and teardown.
 * @see SWS_Det_00008
 */
void Det_Init(const Det_ConfigType *ConfigPtr);

/**
 * @brief Finish startup after Det_Init().
 *
 * @note Non-reentrant. Call from the host task after each Det_Init() that
 *       installs the startup configuration. No deferred work is needed.
 * @see SWS_Det_00010
 */
void Det_Start(void);

/**
 * @brief Notify development hooks and stop execution.
 *
 * @param[in] ModuleId Reporting module.
 * @param[in] InstanceId Reporting instance.
 * @param[in] ApiId Service that detected the error.
 * @param[in] ErrorId Module-specific development error.
 * @note Reentrant. Hooks run in the reporting context before termination.
 * @warning The host terminates even before initialization or during a hook.
 *          The caller never receives a return value.
 * @see SWS_Det_00009
 * @see SWS_Det_00026
 */
Std_ReturnType Det_ReportError(uint16 ModuleId, uint8 InstanceId, uint8 ApiId,
                               uint8 ErrorId);

/**
 * @brief Notify runtime callouts synchronously.
 *
 * @param[in] ModuleId Reporting module.
 * @param[in] InstanceId Reporting instance.
 * @param[in] ApiId Service that detected the error.
 * @param[in] ErrorId Module-specific runtime error.
 * @retval E_OK Reporting completed, including when no callout ran.
 * @note Reentrant. Callouts run in the reporting context, except before
 *       initialization or from inside a hook. E_OK describes reporting only.
 * @see SWS_Det_01001
 */
Std_ReturnType Det_ReportRuntimeError(uint16 ModuleId, uint8 InstanceId,
                                      uint8 ApiId, uint8 ErrorId);

#endif /* DET_H */
