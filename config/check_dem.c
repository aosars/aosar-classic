/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_dem.c
 * @brief Validate resolved Com events without calling the Dem service.
 */

#include "check_dem.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "Dem_Cfg.h"
#include "Dem_Config.h"
#ifdef AOSAR_NATIVE_DEM
#include "CanSM_NetworkConfig.h"
#endif /* defined(AOSAR_NATIVE_DEM) */
#include "Std_Types.h"

#include <stdio.h>

#if defined(AOSAR_NATIVE_DEM) || \
    ((((COM_RX_TIMEOUT_DEM) == STD_ON) || ((COM_TX_TIMEOUT_DEM) == STD_ON)) && \
     (!defined(COM_TIMEOUT_EVENT_COUNT) || ((COM_TIMEOUT_EVENT_COUNT) > 0u)))
/* Standard BSW reports from Com and CanSM carry no monitor data. */
static boolean valid_reference(uint32 id, const char *owner)
{
    if (id == 0u) {
        return TRUE;
    }
    const uint32 index = Dem_FindEvent(id);
    if (index < (AOSAR_DEM_EVENT_COUNT)) {
        const Aosar_DemEventConfigType *event = &Aosar_DemEvents[index];
        if ((event->EventKind == AOSAR_DEM_KIND_BSW) &&
            (event->ReportingType == AOSAR_DEM_STANDARD_REPORTING) &&
            Dem_ValidDebounce(event)) {
            return TRUE;
        }
    }
    (void)fprintf(stderr, "Missing or ineligible %s event %lu\n", owner,
                  (unsigned long)id);
    return FALSE;
}
#endif /* Native Dem or configured Com reporting */

boolean Aosar_CheckComDem(void)
{
#ifdef AOSAR_NATIVE_DEM
    if (!Dem_ValidConfig()) {
        (void)fprintf(stderr, "Invalid native Dem configuration\n");
        return FALSE;
    }
    for (uint32 n = 0u; n < (CANSM_NETWORK_COUNT); ++n) {
        const uint16 id = CanSM_NetworkConfigs[n].BusOffEvent;
        if (((CANSM_DEM_SUPPORT == STD_OFF) && (id != 0u)) ||
            !valid_reference(id, "CanSM Bus-off")) {
            (void)fprintf(stderr, "Invalid CanSM Dem event\n");
            return FALSE;
        }
    }
#else
    uint32 previous = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        const uint32 id = Aosar_DemEvents[i].EventId;
        if (id <= previous) {
            (void)fprintf(stderr, "Invalid Dem event ID %lu\n",
                          (unsigned long)id);
            return FALSE;
        }
        previous = id;
    }
#endif /* defined(AOSAR_NATIVE_DEM) */
#ifdef COM_TIMEOUT_EVENT_COUNT
#if (COM_TIMEOUT_EVENT_COUNT) > 0u
    for (uint32 i = 0u; i < (COM_TIMEOUT_EVENT_COUNT); ++i) {
        if (!valid_reference(Com_TimeoutEventIds[i], "Com timeout")) {
            return FALSE;
        }
    }
#endif /* (COM_TIMEOUT_EVENT_COUNT) > 0u */
#else
    /* Numeric-only Com configurations have no list to cross-check. */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
    for (uint32 i = 0u; i < (COM_RX_SIGNAL_COUNT); ++i) {
        if (!valid_reference(Com_RxPolicies[i].TimeoutEvent, "Com timeout")) {
            return FALSE;
        }
    }
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */
#if (COM_TX_TIMEOUT_DEM) == STD_ON
    for (uint32 i = 0u; i < (COM_TX_SIGNAL_COUNT); ++i) {
        if (!valid_reference(Com_TxSignalConfigs[i].TimeoutEvent,
                             "Com timeout")) {
            return FALSE;
        }
    }
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#endif /* defined(COM_TIMEOUT_EVENT_COUNT) */
    return TRUE;
}
