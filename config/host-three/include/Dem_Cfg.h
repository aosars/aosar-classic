/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Dem_Cfg.h
 * @brief Host-three BSW events with standard reporting and Dem debouncing.
 */

#ifndef DEM_CFG_H
#define DEM_CFG_H

/* Import symbolic IDs via Dem.h, including its type for CommandState. */
#define DemConf_DemEventParameter_BatteryVoltage 1u
#define DemConf_DemEventParameter_FdPageTx       47u
#define DemConf_DemEventParameter_FdRecordTx     48u
#define DemConf_DemEventParameter_CommandState   ((Dem_EventIdType)49u)
#define DemConf_DemEventParameter_CommandByte    50u
#define DemConf_DemEventParameter_FdRecord       65535u

#endif /* DEM_CFG_H */
