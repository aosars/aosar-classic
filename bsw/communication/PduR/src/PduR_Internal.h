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

#ifndef PDUR_DEV_ERROR_DETECT
#include "PduR_Cfg.h"
#endif /* !defined(PDUR_DEV_ERROR_DETECT) */

/* Arguments must be side-effect free. Disabled reports skip evaluation. */
#if PDUR_DEV_ERROR_DETECT == STD_ON
#include "Det.h" /* IWYU pragma: export */
#define PDUR_REPORT(instance, api, error) \
    ((void)Det_ReportError(PDUR_MODULE_ID, (instance), (api), (error)))
#else
#define PDUR_REPORT(instance, api, error) ((void)0)
#endif /* PDUR_DEV_ERROR_DETECT == STD_ON */

/** @brief Set once by serial startup and read by all routing services. */
extern PduR_StateType PduR_State;

#endif /* PDUR_INTERNAL_H */
