/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Dem.h
 * @brief Observe host diagnostic events from CanSM and Com.
 */

#ifndef DEM_H
#define DEM_H

#include "Std_Types.h"

typedef uint16 Dem_EventIdType;
typedef uint8 Dem_EventStatusType;

/* Only the host-three fixture imports symbolic events through Dem.h. */
#ifdef AOSAR_TEST_DEM_CFG
#include "Dem_Cfg.h" /* IWYU pragma: export */
#endif               /* defined(AOSAR_TEST_DEM_CFG) */

#define DEM_EVENT_STATUS_PASSED    0u
#define DEM_EVENT_STATUS_PREPASSED 2u
#define DEM_EVENT_STATUS_PREFAILED 3u

/**
 * @brief Observe a report attempt and check notification order.
 * @param[in] EventId Event handle in the fixture.
 * @param[in] EventStatus Status reported by the module.
 * @retval E_OK The fixture accepted the report.
 * @retval E_NOT_OK The fixture rejected the report.
 */
Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus);

#endif /* DEM_H */
