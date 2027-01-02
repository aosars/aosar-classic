/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_monitor.c
 * @brief No stored counters, with or without volatile debounce classes.
 */

#include "Dem.h"
#include <Dem_Cfg.h>
#include "SchM_Dem.h"
#include "Std_Types.h"
#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
#include <Dem_Externals.h>

Std_ReturnType App_DemGetFaultDetectionCounterService(sint8 *value)
{
    *value = -128;
    return E_OK;
}
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */

#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
#include <Dem_Externals.h>

static unsigned notifications;
static Dem_InitMonitorReasonType lastReason;

Std_ReturnType App_DemInitMonitorForService(Dem_InitMonitorReasonType reason)
{
    ++notifications;
    lastReason = reason;
    return E_NOT_OK;
}
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */

#ifdef AOSAR_DEM_GENERAL_MONITOR_CHANGE
static Dem_EventIdType changedId;
static Dem_MonitorStatusType changedStatus;
static unsigned changeCount;

Std_ReturnType App_DemGeneralTriggerOnMonitorStatus(Dem_EventIdType id)
{
    ++changeCount;
    changedId = id;
    (void)Dem_GetMonitorStatus(id, &changedStatus);
    return E_OK;
}
#endif /* defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) */

#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
#include <Dem_Externals.h>
static unsigned udsChanges;
static boolean validUds;

Std_ReturnType App_DemGeneralTriggerOnEventUdsStatus(
    Dem_EventIdType id, Dem_UdsStatusByteType before,
    Dem_UdsStatusByteType after)
{
    ++udsChanges;
    validUds = (id == 65535u) && (before == 0x50u) && (after == 0x2fu);
    return E_OK;
}
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */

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
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    boolean active = TRUE;
    if (Dem_SetEventAvailable(65535u, FALSE) != E_OK) {
        return 1;
    }
    Dem_MainFunction();
    if ((Dem_GetEventAvailable(65535u, &active) != E_OK) || active ||
        (Dem_SetEventAvailable(65535u, TRUE) != E_OK)) {
        return 1;
    }
    Dem_MainFunction();
    if ((Dem_GetEventAvailable(65535u, &active) != E_OK) || !active) {
        return 1;
    }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
    if (Dem_InitAllNvmBlocksGetResult() != E_NOT_OK) {
        return 1;
    }
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
    /* RAM-only status needs neither a DTC mapping nor a storage block. */
    if ((Dem_SetEventStatus(65535u, DEM_EVENT_STATUS_FAILED) != E_NOT_OK) ||
        (Dem_GetMonitorStatus(65535u, &status) != E_OK) ||
        (status != DEM_MONITOR_STATUS_TNCTOC) ||
        (Dem_SetEnableCondition(0u, TRUE) != E_OK)) {
        return 1;
    }
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    if (notifications != 0u) {
        return 1;
    }
    Dem_MainFunction();
    if ((notifications != 1u) || (lastReason != DEM_INIT_MONITOR_REENABLED)) {
        return 1;
    }
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
    if (Dem_ResetMonitorStatus(65535u) != E_OK) {
        return 1;
    }
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    if (Dem_SetStorageCondition(0u, FALSE) != E_OK) {
        return 1;
    }
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
    if (Dem_SetEventStatus(65535u, DEM_EVENT_STATUS_FAILED) != E_OK) {
        return 1;
    }
    if (Dem_ResetMonitorStatus(65535u) != E_NOT_OK) {
        return 1;
    }
    Dem_DebouncingStateType state = 0xa5u;
    if ((Dem_GetDebouncingOfEvent(65535u, &state) != E_NOT_OK) ||
        (state != 0xa5u)) {
        return 1;
    }
    if (Dem_GetMonitorStatus(65535u, &status) != E_OK) {
        return 1;
    }
#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
    if ((Dem_GetFaultDetectionCounter(65535u, &fdc) != E_OK) ||
        (fdc != -128)) {
        return 1;
    }
    fdc = 21;
    const Dem_EventIdType unbound = 65534u;
#else
    const Dem_EventIdType unbound = 65535u;
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */
    if (Dem_GetFaultDetectionCounter(unbound, &fdc) != DEM_E_NO_FDC_AVAILABLE) {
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
#ifdef AOSAR_DEM_GENERAL_MONITOR_CHANGE
    if ((changeCount != 1u) || (changedId != 65535u) ||
        (changedStatus != DEM_MONITOR_STATUS_TF)) {
        return 1;
    }
#endif /* defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) */
#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
    if (udsChanges != 0u) {
        return 1;
    }
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    Dem_MainFunction();
    uint8 bits = 0u;
    if ((Dem_GetEventUdsStatus(65535u, &bits) != E_OK) || (bits != 0x23u)) {
        return 1;
    }
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
    Dem_Shutdown();
#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
    if ((udsChanges != 1u) || !validUds) {
        return 1;
    }
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */
    return 0;
}
