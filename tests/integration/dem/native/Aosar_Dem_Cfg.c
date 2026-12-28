/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_Dem_Cfg.c
 * @brief Sparse events with shared classes and signed limits.
 */

#include "Dem_Cfg.h"

const Aosar_DemEventConfigType Aosar_DemEvents[AOSAR_DEM_EVENT_COUNT] = {
#if (AOSAR_DEM_EVENT_COUNT) > 2u
    { 1u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_COUNTER_BASED },
    { 2u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_COUNTER_BASED },
    { 11u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_TIME_BASED },
    { 13u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_TIME_BASED },
    { 21u, 1u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_COUNTER_BASED },
#endif /* (AOSAR_DEM_EVENT_COUNT) > 2u */
    { 65534u, AOSAR_DEM_NO_CLASS, AOSAR_DEM_KIND_SWC,
      AOSAR_DEM_WITH_MONITOR_DATA, AOSAR_DEM_MONITOR_INTERNAL },
    { 65535u, AOSAR_DEM_NO_CLASS, AOSAR_DEM_KIND_SWC,
      AOSAR_DEM_STANDARD_REPORTING, AOSAR_DEM_MONITOR_INTERNAL }
};

#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
const Aosar_DemCounterClassType
    Aosar_DemCounterClasses[AOSAR_DEM_COUNTER_CLASS_COUNT] = {
        { AOSAR_DEM_RESET, 3, -2, 1u, 1u, TRUE, 0, TRUE, -1, TRUE },
        { AOSAR_DEM_FREEZE, 32767, -32768, 32767u, 32768u, FALSE, 0, FALSE, 0,
          TRUE }
    };
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */

#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
const Aosar_DemTimeClassType
    Aosar_DemTimeClasses[AOSAR_DEM_TIME_CLASS_COUNT] = { { AOSAR_DEM_FREEZE,
                                                           2500u, 1500u } };
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
