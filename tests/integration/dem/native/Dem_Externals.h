/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Dem_Externals.h
 * @brief Dem status and clear callbacks and record readers.
 */

#ifndef DEM_EXTERNALS_H
#define DEM_EXTERNALS_H

#include "Std_Types.h"

#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
#include "Rte_Dem_Type.h"

#ifdef AOSAR_DEM_GENERAL_DATA_CHANGE
/** @brief Stand in for the general event data port on the serial host. */
Std_ReturnType App_GeneralEventDataChanged(Dem_EventIdType id);
#define AOSAR_DEM_GENERAL_DATA_CALLBACK App_GeneralEventDataChanged
#endif /* defined(AOSAR_DEM_GENERAL_DATA_CHANGE) */

/** @brief Observe both members of the combined primary DTC. */
Std_ReturnType Supply_DemTriggerOnEventData(Dem_EventIdType id);
/** @brief Observe an independent primary entry. */
Std_ReturnType Bus_DemTriggerOnEventData(Dem_EventIdType id);
/** @brief Observe the same numeric DTC in user memory. */
Std_ReturnType Service_DemTriggerOnEventData(Dem_EventIdType id);
#ifdef TEST_SPARSE_DATA
#define AOSAR_DEM_DATA_CHANGE_CALLBACKS \
    { Supply_DemTriggerOnEventData, Service_DemTriggerOnEventData }
#else
#define AOSAR_DEM_DATA_CHANGE_CALLBACKS \
    { Supply_DemTriggerOnEventData, Supply_DemTriggerOnEventData, \
      Bus_DemTriggerOnEventData, Service_DemTriggerOnEventData }
#endif /* defined(TEST_SPARSE_DATA) */
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */

#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
/** @brief Evaluate the five fixture members independently. */
Std_ReturnType App_DemClearEventAllowedLow(boolean *allowed);
Std_ReturnType App_DemClearEventAllowedHigh(boolean *allowed);
Std_ReturnType App_DemClearEventAllowedBus(boolean *allowed);
Std_ReturnType App_DemClearEventAllowedUrgent(boolean *allowed);
Std_ReturnType App_DemClearEventAllowedService(boolean *allowed);
#if (AOSAR_DEM_CLEAR_ALLOWED_COUNT) == 1u
#define AOSAR_DEM_CLEAR_ALLOWED_CALLBACKS { App_DemClearEventAllowedHigh }
#else
#define AOSAR_DEM_CLEAR_ALLOWED_CALLBACKS \
    { App_DemClearEventAllowedLow, App_DemClearEventAllowedHigh, \
      App_DemClearEventAllowedBus, App_DemClearEventAllowedUrgent, \
      App_DemClearEventAllowedService }
#endif /* One or all mappings */
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */

#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
#include "Rte_Dem_Type.h"

/** @brief Observe the first clear notification. */
Std_ReturnType App_ClearDtcNotification(uint32 code, Dem_DTCFormatType format,
                                        Dem_DTCOriginType origin);
/** @brief Observe the second clear notification. */
Std_ReturnType Log_ClearDtcNotification(uint32 code, Dem_DTCFormatType format,
                                        Dem_DTCOriginType origin);
#define AOSAR_DEM_CLEAR_NOTIFY_CALLBACKS \
    { App_ClearDtcNotification, Log_ClearDtcNotification }
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */

#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
#include "Rte_Dem_Type.h"

/** @brief Record a primary DTC transition before the second listener. */
Std_ReturnType App_DemTriggerOnDTCStatus(uint32 code,
                                        Dem_UdsStatusByteType before,
                                        Dem_UdsStatusByteType after);
/** @brief Observe the same primary DTC transition in binding order. */
Std_ReturnType Log_DemTriggerOnDTCStatus(uint32 code,
                                        Dem_UdsStatusByteType before,
                                        Dem_UdsStatusByteType after);
#define AOSAR_DEM_DTC_CHANGE_CALLBACKS \
    { App_DemTriggerOnDTCStatus, Log_DemTriggerOnDTCStatus }
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */

#if defined(AOSAR_DEM_GENERAL_UDS_CHANGE) || defined(AOSAR_DEM_UDS_CHANGE_COUNT)
#include "Rte_Dem_Type.h"

/**
 * @name Event UDS status change listeners
 * @brief Read the new event byte during notification and return E_OK.
 * @see SWS_Dem_00259, SWS_Dem_91006
 * @{
 */
#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
/** @brief Observe every changed event by ID. */
Std_ReturnType App_DemGeneralTriggerOnEventUdsStatus(
    Dem_EventIdType id, Dem_UdsStatusByteType before,
    Dem_UdsStatusByteType after);
#define AOSAR_DEM_GENERAL_UDS_CALLBACK App_DemGeneralTriggerOnEventUdsStatus
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */
#ifdef AOSAR_DEM_UDS_CHANGE_COUNT
/** @brief First listener for the low voltage event. */
Std_ReturnType Supply_DemTriggerOnEventUdsStatus(Dem_UdsStatusByteType before,
                                                Dem_UdsStatusByteType after);
/** @brief Second listener for the same event. */
Std_ReturnType Log_DemTriggerOnEventUdsStatus(Dem_UdsStatusByteType before,
                                             Dem_UdsStatusByteType after);
/** @brief Monitor the user memory event independently of primary. */
Std_ReturnType Service_DemTriggerOnEventUdsStatus(Dem_UdsStatusByteType before,
                                                 Dem_UdsStatusByteType after);
#define AOSAR_DEM_UDS_CHANGE_CALLBACKS                              \
    { Supply_DemTriggerOnEventUdsStatus, Log_DemTriggerOnEventUdsStatus, \
      Service_DemTriggerOnEventUdsStatus }
#endif /* defined(AOSAR_DEM_UDS_CHANGE_COUNT) */
/** @} */
#endif /* Event UDS callbacks */

#ifdef AOSAR_DEM_GENERAL_MONITOR_CHANGE
#include "Rte_Dem_Type.h"
/** @brief Read the changed monitor by event ID. Always return E_OK. */
Std_ReturnType App_DemGeneralTriggerOnMonitorStatus(Dem_EventIdType id);
#define AOSAR_DEM_GENERAL_MONITOR_CALLBACK App_DemGeneralTriggerOnMonitorStatus
#endif /* defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) */

#ifdef AOSAR_DEM_MONITOR_CHANGE_COUNT
/** @brief Read the low voltage monitor and its current FDC. */
Std_ReturnType Supply_DemTriggerOnMonitorStatus(void);
/** @brief Observe the same event after the first binding. */
Std_ReturnType Log_DemTriggerOnMonitorStatus(void);
/** @brief Read the network timer on a monitor transition. */
Std_ReturnType Bus_DemTriggerOnMonitorStatus(void);
/** @brief Read the monitor for user event 65535. */
Std_ReturnType Service_DemTriggerOnMonitorStatus(void);
#define AOSAR_DEM_MONITOR_CHANGE_CALLBACKS                              \
    { Supply_DemTriggerOnMonitorStatus, Log_DemTriggerOnMonitorStatus,  \
      Bus_DemTriggerOnMonitorStatus, Service_DemTriggerOnMonitorStatus }
#endif /* defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) */

#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
#include "Rte_Dem_Type.h"

/**
 * @name Monitor initialization callbacks
 * @brief Record one reason per event and batch. Dem ignores the return value.
 * @see SWS_Dem_00256, SWS_Dem_01046
 * @{
 */
/** @brief Reinitialize the service monitor for event 65535. */
Std_ReturnType App_DemInitMonitorForService(Dem_InitMonitorReasonType reason);
#if (AOSAR_DEM_INIT_MONITOR_COUNT) == 1u
#define AOSAR_DEM_INIT_MONITOR_CALLBACKS { App_DemInitMonitorForService }
#else
/** @brief Reinitialize the low voltage monitor for event 1. */
Std_ReturnType App_DemInitMonitorForLow(Dem_InitMonitorReasonType reason);
/** @brief Reinitialize the high voltage monitor for event 2. */
Std_ReturnType App_DemInitMonitorForHigh(Dem_InitMonitorReasonType reason);
/** @brief Reinitialize the bus monitor for event 11. */
Std_ReturnType App_DemInitMonitorForBus(Dem_InitMonitorReasonType reason);
/** @brief Reinitialize the unmapped monitor for event 21. */
Std_ReturnType App_DemInitMonitorForLocal(Dem_InitMonitorReasonType reason);
#define AOSAR_DEM_INIT_MONITOR_CALLBACKS                         \
    { App_DemInitMonitorForLow, App_DemInitMonitorForHigh,       \
      App_DemInitMonitorForBus, App_DemInitMonitorForLocal,      \
      App_DemInitMonitorForService }
#endif /* RAM-only or mapped events */
/** @} */
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */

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
#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
#include "Rte_Dem_Type.h"
/** @brief Store the low byte of the triggering word. */
Std_ReturnType App_DemReadTrigger(uint8 *Buffer, Dem_MonitorDataType word);
/** @brief Store the high bytes or report a partial acquisition. */
Std_ReturnType App_DemReadTagged(uint8 *Buffer, Dem_MonitorDataType word);
#define AOSAR_DEM_EXTERNAL_MONITOR_READERS \
    { App_DemReadTrigger, App_DemReadTagged }
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */
#if !defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) || \
    ((AOSAR_DEM_EXTERNAL_READER_COUNT) > 2u)
#define AOSAR_DEM_EXTERNAL_READERS { App_DemReadVoltage, App_DemReadQuality }
#endif /* Ordinary readers */
/**
 * @brief Read frame quality independently of external record failures.
 * @param[out] Buffer Two quality bytes.
 * @retval E_OK Both bytes were written.
 */
Std_ReturnType App_DemReadFrameQuality(uint8 *Buffer);
#define AOSAR_DEM_FREEZE_READERS \
    { App_DemReadNetwork, App_DemReadNetwork, App_DemReadFrameQuality, \
      App_DemReadNetwork, App_DemReadNetwork }
#elif defined(AOSAR_DEM_FREEZE_MONITOR_COUNT)
#include "Rte_Dem_Type.h"
/** @brief Sample the low byte of the triggering report. */
Std_ReturnType App_DemFrameByte(uint8 *Buffer, Dem_MonitorDataType word);
/** @brief Sample two bytes or report a partial acquisition. */
Std_ReturnType App_DemFramePair(uint8 *Buffer, Dem_MonitorDataType word);
#if (AOSAR_DEM_FREEZE_MONITOR_COUNT) == 5u
#define AOSAR_DEM_FREEZE_MONITOR_READERS \
    { App_DemFrameByte, App_DemFrameByte, App_DemFramePair, \
      App_DemFrameByte, App_DemFrameByte }
#else
#define AOSAR_DEM_FREEZE_MONITOR_READERS \
    { App_DemFrameByte, App_DemFramePair, App_DemFrameByte }
#define AOSAR_DEM_FREEZE_READERS { App_DemReadVoltage, App_DemReadState }
#endif /* Monitor-only or mixed frame */
#else
#define AOSAR_DEM_FREEZE_READERS \
    { App_DemReadNetwork, App_DemReadVoltage, App_DemReadQuality, \
      App_DemReadState, App_DemReadService }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */

#endif /* DEM_EXTERNALS_H */
