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
 * @file LSduR.h
 * @brief Declare LSduR initialization and routing states.
 */

#ifndef LSDUR_H
#define LSDUR_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/** @brief Reporting module ID for Det. */
#define LSDUR_MODULE_ID 132u

/** @name Development errors for initialization and routing
 * @{ */
#define LSDUR_E_INIT_FAILED    0x00u
#define LSDUR_E_UNINIT         0x01u
#define LSDUR_E_PDU_ID_INVALID 0x02u
#define LSDUR_E_PARAM_POINTER  0x03u
/** @} */

/** @brief Opaque configuration type. The host uses pre-compile tables. */
typedef struct LSduR_PBConfigType LSduR_PBConfigType;

/**
 * @brief Availability of the fixed routing table.
 * @see CP_SWS_LSduR_91005
 */
typedef enum
{
    LSDUR_UNINIT, /**< No validated routes. */
    LSDUR_ONLINE  /**< All configured routes are available. */
} LSduR_StateType;

/**
 * @brief Validate receive, transmit and confirmation maps before routing.
 *
 * @param[in] ConfigPtr Pass NULL_PTR to select the pre-compile table.
 * @pre Initialize PduR first. Keep communication disabled.
 * @note Call once during serial startup. Invalid configuration leaves
 *       LSduR uninitialized. Repeated initialization preserves active routes.
 *       With development detection enabled, either error stops execution.
 * @see CP_SWS_LSduR_91006
 */
void LSduR_Init(const LSduR_PBConfigType *ConfigPtr);

#endif /* LSDUR_H */
