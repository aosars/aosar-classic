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
 * @file Std_Types.h
 * @brief Define shared service results, logical states and switches.
 */

#ifndef STD_TYPES_H
#define STD_TYPES_H

#include "Platform_Types.h" /* IWYU pragma: export */

/**
 * @brief Service result with the upper two bits reserved for the RTE.
 * @see SWS_Std_00005
 */
typedef uint8 Std_ReturnType;

/* MISRA C:2025 R2.3. Publish StatusType even without a host OS.
 * Share it and E_OK in either include order (SWS_Std_00006). */
#ifndef STATUSTYPEDEFINED
#define STATUSTYPEDEFINED
/** @brief Status shared with OSEK-compatible OS interfaces. */
typedef unsigned char StatusType;
#define E_OK 0x00u     /**< Successful service completion. */
#endif                 /* !defined(STATUSTYPEDEFINED) */
#define E_NOT_OK 0x01u /**< Service failure. */

/** @name Physical signal levels
 * @see SWS_Std_00007
 * @{ */
#define STD_HIGH 0x01u
#define STD_LOW  0x00u
/** @} */

/** @name Logical states, independent of the active physical level
 * @see SWS_Std_00013
 * @{ */
#define STD_ACTIVE 0x01u
#define STD_IDLE   0x00u
/** @} */

/** @name Compile-time switches for configurable features
 * @see SWS_Std_00010
 * @{ */
#define STD_ON  0x01u
#define STD_OFF 0x00u
/** @} */

/**
 * @brief Null object pointer.
 * @see SWS_Std_00031
 */
#define NULL_PTR ((void *)0)

#endif /* STD_TYPES_H */
