/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_Internal.h
 * @brief Share routing availability and development reports across services.
 */

#ifndef LSDUR_INTERNAL_H
#define LSDUR_INTERNAL_H

#include "LSduR.h"
#include "Std_Types.h"

#include "LSduR_Cfg.h"

/* MISRA C:2025 D4.9 deviation for the DET-on void report. Keep one
 * call form: DET off must return from the caller without evaluating
 * diagnostics. Use side-effect-free arguments on both paths. */
#if (LSDUR_DEV_ERROR_DETECT) == STD_ON
#include "Det.h" /* IWYU pragma: export */
_Static_assert((LSDUR_DEV_ERROR_DETECT) == STD_ON,
               "Invalid LSDUR_DEV_ERROR_DETECT");
#define LSDUR_STOP_OR_RETURN_VOID(instance, api, error) \
    ((void)Det_ReportError(LSDUR_MODULE_ID, (instance), (api), (error)))
#define LSDUR_STOP_OR_RETURN(instance, api, error, value) \
    return Det_ReportError(LSDUR_MODULE_ID, (instance), (api), (error))
#elif (LSDUR_DEV_ERROR_DETECT) == STD_OFF
_Static_assert((LSDUR_DEV_ERROR_DETECT) == STD_OFF,
               "Invalid LSDUR_DEV_ERROR_DETECT");
#define LSDUR_STOP_OR_RETURN_VOID(instance, api, error)   return
#define LSDUR_STOP_OR_RETURN(instance, api, error, value) return (value)
#else
#error "Invalid LSDUR_DEV_ERROR_DETECT"
#endif /* (LSDUR_DEV_ERROR_DETECT) == STD_ON */

/** @brief Set once by serial startup and read by all routing services. */
extern LSduR_StateType LSduR_State;

#endif /* LSDUR_INTERNAL_H */
