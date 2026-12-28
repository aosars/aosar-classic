/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_Dem_Cfg.c
 * @brief Independent keys for six Com owners and one unrelated event.
 */

#include "Dem_Cfg.h"

const Aosar_DemEventConfigType Aosar_DemEvents[AOSAR_DEM_EVENT_COUNT] = {
    { 1u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_COUNTER_BASED },
    { 2u, 65535u, AOSAR_DEM_KIND_SWC, AOSAR_DEM_WITH_MONITOR_DATA,
      AOSAR_DEM_MONITOR_INTERNAL },
    { 47u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_TIME_BASED },
    { 48u, 1u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_COUNTER_BASED },
    { 49u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_TIME_BASED },
    { 50u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_COUNTER_BASED },
    { 65535u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,
      AOSAR_DEM_TIME_BASED },
};

#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
const Aosar_DemCounterClassType
    Aosar_DemCounterClasses[AOSAR_DEM_COUNTER_CLASS_COUNT] = {
        { AOSAR_DEM_RESET, 1, -1, 32767u, 32768u },
        { AOSAR_DEM_FREEZE, 3, -2, 1u, 1u },
    };
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
const Aosar_DemTimeClassType
    Aosar_DemTimeClasses[AOSAR_DEM_TIME_CLASS_COUNT] = {
        { AOSAR_DEM_FREEZE, 1000u, 3600000000u },
    };
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
