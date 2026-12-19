/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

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

#define COMM_NO_COMMUNICATION     0u
#define COMM_SILENT_COMMUNICATION 1u
#define COMM_FULL_COMMUNICATION   2u
/* MISRA C:2025 R2.5. Keep the ComM encoding even without wakeup requests. */
#define COMM_FULL_COMMUNICATION_WITH_WAKEUP_REQUEST 3u

#endif /* RTE_COMM_TYPE_H */
