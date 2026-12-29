/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_monitor.c
 * @brief No stored counters, with or without volatile debounce classes.
 */

#include "Dem.h"
#include <Dem_Cfg.h>
#include "Std_Types.h"

/* Return zero on success and one on any unexpected result. */
int main(void)
{
    Dem_MonitorStatusType status = 0u;
    sint8 fdc = 21;
    Dem_PreInit();
    if (Dem_InitAllNvmBlocks() != E_NOT_OK) {
        return 1;
    }
    Dem_Init(NULL_PTR);
    if (Dem_InitAllNvmBlocksGetResult() != E_NOT_OK) {
        return 1;
    }
    if (Dem_SetEventStatus(65535u, DEM_EVENT_STATUS_FAILED) != E_OK) {
        return 1;
    }
    if (Dem_GetMonitorStatus(65535u, &status) != E_OK) {
        return 1;
    }
    if (Dem_GetFaultDetectionCounter(65535u, &fdc) != DEM_E_NO_FDC_AVAILABLE) {
        return 1;
    }
    if ((status != DEM_MONITOR_STATUS_TF) || (fdc != 21)) {
        return 1;
    }
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    if (Dem_SetEventStatus(1u, DEM_EVENT_STATUS_PREFAILED) != E_OK) {
        return 1;
    }
    if ((Dem_GetFaultDetectionCounter(1u, &fdc) != E_OK) || (fdc != 42)) {
        return 1;
    }
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
    Dem_Shutdown();
    return 0;
}
