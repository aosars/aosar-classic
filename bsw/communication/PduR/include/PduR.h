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
 * @file PduR.h
 * @brief Declare PduR initialization and routing states.
 */

#ifndef PDUR_H
#define PDUR_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/** @brief Reporting module ID for Det. */
#define PDUR_MODULE_ID 51u

/** @name Development errors for initialization and routing
 * @{ */
#define PDUR_E_INIT_FAILED    0x00u
#define PDUR_E_UNINIT         0x01u
#define PDUR_E_PDU_ID_INVALID 0x02u
#define PDUR_E_PARAM_POINTER  0x09u
/** @} */

/** @brief Opaque configuration type. The host uses pre-compile tables. */
typedef struct PduR_PBConfigType PduR_PBConfigType;

/**
 * @brief Availability of the fixed routing table.
 * @see SWS_PduR_00742
 */
typedef enum
{
    PDUR_UNINIT, /**< No validated routes. */
    PDUR_ONLINE  /**< All configured routes are available. */
} PduR_StateType;

/**
 * @brief Validate receive, transmit and confirmation maps before routing.
 *
 * @param[in] ConfigPtr Pass NULL_PTR to select the pre-compile table.
 * @pre Keep communication disabled and call before LSduR_Init().
 * @note Call once during serial startup. Invalid configuration leaves
 *       PduR uninitialized. Repeated initialization preserves active routes.
 *       With development detection enabled, either error stops execution.
 * @see SWS_PduR_00334
 */
void PduR_Init(const PduR_PBConfigType *ConfigPtr);

#endif /* PDUR_H */
