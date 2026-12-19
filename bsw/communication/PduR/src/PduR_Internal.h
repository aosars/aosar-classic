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
 * @file PduR_Internal.h
 * @brief Share routing availability and development reports across services.
 */

#ifndef PDUR_INTERNAL_H
#define PDUR_INTERNAL_H

#include "PduR.h"
#include "Std_Types.h"

#include "PduR_Cfg.h"

/* MISRA C:2025 D4.9 deviation for the DET-on void report. Keep one
 * call form: DET off must return from the caller without evaluating
 * diagnostics. Use side-effect-free arguments on both paths. */
#if (PDUR_DEV_ERROR_DETECT) == STD_ON
#include "Det.h" /* IWYU pragma: export */
_Static_assert((PDUR_DEV_ERROR_DETECT) == STD_ON,
               "Invalid PDUR_DEV_ERROR_DETECT");
#define PDUR_STOP_OR_RETURN_VOID(instance, api, error) \
    ((void)Det_ReportError(PDUR_MODULE_ID, (instance), (api), (error)))
#define PDUR_STOP_OR_RETURN(instance, api, error, value) \
    return Det_ReportError(PDUR_MODULE_ID, (instance), (api), (error))
#elif (PDUR_DEV_ERROR_DETECT) == STD_OFF
_Static_assert((PDUR_DEV_ERROR_DETECT) == STD_OFF,
               "Invalid PDUR_DEV_ERROR_DETECT");
#define PDUR_STOP_OR_RETURN_VOID(instance, api, error)   return
#define PDUR_STOP_OR_RETURN(instance, api, error, value) return (value)
#else
#error "Invalid PDUR_DEV_ERROR_DETECT"
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_ON */

/** @brief Set once by serial startup and read by all routing services. */
extern PduR_StateType PduR_State;

#endif /* PDUR_INTERNAL_H */
