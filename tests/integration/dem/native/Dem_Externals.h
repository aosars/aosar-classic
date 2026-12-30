/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Dem_Externals.h
 * @brief Synchronous readers for Dem records and monitor counters.
 */

#ifndef DEM_EXTERNALS_H
#define DEM_EXTERNALS_H

#include "Std_Types.h"

#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
/** @brief Read event 2 into the borrowed signed byte. */
Std_ReturnType App_DemGetFaultDetectionCounterSupply(sint8 *value);
/** @brief Read event 65535 independently of the primary memory. */
Std_ReturnType App_DemGetFaultDetectionCounterService(sint8 *value);
#if (AOSAR_DEM_MONITOR_FDC_COUNT) == 1u
#define AOSAR_DEM_MONITOR_FDC_READERS { App_DemGetFaultDetectionCounterService }
#else
#define AOSAR_DEM_MONITOR_FDC_READERS                  \
    { App_DemGetFaultDetectionCounterSupply,           \
      App_DemGetFaultDetectionCounterService }
#endif /* Monitor-only binding */
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */

/**
 * @name Synchronous readers for Dem main processing and shutdown
 * @brief The caller lends each reader a non-null writable buffer for
 *        the duration of the call. Readers run serially in task context.
 * @{
 */

/**
 * @brief Sample network status.
 * @param[out] Buffer One byte for network status.
 * @retval E_OK The byte was written.
 */
Std_ReturnType App_DemReadNetwork(uint8 *Buffer);

/**
 * @brief Sample the supply voltage.
 * @param[out] Buffer One byte for voltage.
 * @retval E_OK The byte was written.
 */
Std_ReturnType App_DemReadVoltage(uint8 *Buffer);

/**
 * @brief Check read isolation and simulate partial acquisition.
 * @param[out] Buffer Two bytes for quality.
 * @retval E_OK Both bytes were written.
 * @retval E_NOT_OK Only the first byte was written. Discard both.
 */
Std_ReturnType App_DemReadQuality(uint8 *Buffer);

/**
 * @brief Sample the second DID in the primary frame.
 * @param[out] Buffer One byte for state.
 * @retval E_OK The byte was written.
 */
Std_ReturnType App_DemReadState(uint8 *Buffer);

/**
 * @brief Sample the user memory DID.
 * @param[out] Buffer One byte for service status.
 * @retval E_OK The byte was written.
 */
Std_ReturnType App_DemReadService(uint8 *Buffer);

/** @} */

#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
#define AOSAR_DEM_EXTERNAL_READERS { App_DemReadVoltage, App_DemReadQuality }
/**
 * @brief Read frame quality independently of external record failures.
 * @param[out] Buffer Two quality bytes.
 * @retval E_OK Both bytes were written.
 */
Std_ReturnType App_DemReadFrameQuality(uint8 *Buffer);
#define AOSAR_DEM_FREEZE_READERS \
    { App_DemReadNetwork, App_DemReadNetwork, App_DemReadFrameQuality, \
      App_DemReadNetwork, App_DemReadNetwork }
#else
#define AOSAR_DEM_FREEZE_READERS \
    { App_DemReadNetwork, App_DemReadVoltage, App_DemReadQuality, \
      App_DemReadState, App_DemReadService }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */

#endif /* DEM_EXTERNALS_H */
