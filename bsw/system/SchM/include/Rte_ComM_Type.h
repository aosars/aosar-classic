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
 * @file Rte_ComM_Type.h
 * @brief Provide the hand-written ComM mode type for the host RTE binding.
 */

#ifndef RTE_COMM_TYPE_H
#define RTE_COMM_TYPE_H

#include "Rte_Type.h" /* IWYU pragma: export */
#include "Platform_Types.h"

/**
 * @brief Communication mode of a ComM channel.
 * @see SWS_ComM_00672
 */
typedef uint8 ComM_ModeType;

/**
 * @brief IDs 0 through 65534 identify individual users.
 * @see SWS_ComM_00670
 */
typedef uint16 ComM_UserHandleType;
#define COMM_NOT_USED_USER_ID 65535u

#define COMM_NO_COMMUNICATION     0u
#define COMM_SILENT_COMMUNICATION 1u
#define COMM_FULL_COMMUNICATION   2u
/* MISRA C:2025 R2.5. Keep the ComM encoding even without wakeup requests. */
#define COMM_FULL_COMMUNICATION_WITH_WAKEUP_REQUEST 3u

#endif /* RTE_COMM_TYPE_H */
