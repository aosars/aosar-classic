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

#ifndef LSDUR_DEV_ERROR_DETECT
#include "LSduR_Cfg.h"
#endif /* !defined(LSDUR_DEV_ERROR_DETECT) */

/* Arguments must be side-effect free. Disabled reports skip evaluation. */
#if LSDUR_DEV_ERROR_DETECT == STD_ON
#include "Det.h" /* IWYU pragma: export */
#define LSDUR_REPORT(instance, api, error) \
    ((void)Det_ReportError(LSDUR_MODULE_ID, (instance), (api), (error)))
#else
#define LSDUR_REPORT(instance, api, error) ((void)0)
#endif /* LSDUR_DEV_ERROR_DETECT == STD_ON */

/** @brief Set once by serial startup and read by all routing services. */
extern LSduR_StateType LSduR_State;

#endif /* LSDUR_INTERNAL_H */
