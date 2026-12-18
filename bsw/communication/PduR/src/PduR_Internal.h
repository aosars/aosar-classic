/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Internal.h
 * @brief Share routing availability and development reports across services.
 */

#ifndef PDUR_INTERNAL_H
#define PDUR_INTERNAL_H

#include "PduR.h"
#include "Std_Types.h"

#include "PduR_Cfg.h"

/* Terminate through Det or return from the service. Use side-effect-free
 * arguments: only the selected path is evaluated. */
#if PDUR_DEV_ERROR_DETECT == STD_ON
#include "Det.h" /* IWYU pragma: export */
#define PDUR_STOP_OR_RETURN_VOID(instance, api, error) \
    ((void)Det_ReportError(PDUR_MODULE_ID, (instance), (api), (error)))
#define PDUR_STOP_OR_RETURN(instance, api, error, value) \
    return Det_ReportError(PDUR_MODULE_ID, (instance), (api), (error))
#else
#define PDUR_STOP_OR_RETURN_VOID(instance, api, error)   return
#define PDUR_STOP_OR_RETURN(instance, api, error, value) return (value)
#endif /* PDUR_DEV_ERROR_DETECT == STD_ON */

/** @brief Set once by serial startup and read by all routing services. */
extern PduR_StateType PduR_State;

#endif /* PDUR_INTERNAL_H */
