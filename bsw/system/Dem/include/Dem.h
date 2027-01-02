/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file Dem.h
 * @brief Serial event qualification and counter persistence.
 */

#ifndef DEM_H
#define DEM_H

#ifdef AOSAR_NATIVE_DEM_STATUS
#include <Aosar_DemCycle_Cfg.h>
#endif                     /* defined(AOSAR_NATIVE_DEM_STATUS) */
#include "Aosar_Version.h" /* IWYU pragma: export */
#include "Rte_Dem_Type.h"
#include "Std_Types.h"

/** @brief Diagnostic Event Manager module identifier. */
#define DEM_MODULE_ID 54u

/** @brief Development errors.
 * @see SWS_Dem_00173
 */
#define DEM_E_WRONG_CONFIGURATION 0x10u
#define DEM_E_PARAM_POINTER       0x11u
#define DEM_E_PARAM_DATA          0x12u
#define DEM_E_INIT_FAILED         0x14u
#define DEM_E_UNINIT              0x20u
#define DEM_E_WRONG_CONDITION     0x40u

/** @brief A data reader failed during snapshot capture. */
#define DEM_E_NODATAAVAILABLE 0x30u

/** @brief Extended service results (SWS_Dem_91201). */
#define DEM_PENDING            0x04u
#define DEM_CLEAR_FAILED       0x07u
#define DEM_WRONG_DTC          0x08u
#define DEM_WRONG_DTCORIGIN    0x09u
#define DEM_E_NO_DTC_AVAILABLE 0x0au
#define DEM_E_NO_FDC_AVAILABLE 0x0eu
#define DEM_BUFFER_TOO_SMALL   0x15u
#define DEM_BUSY               0x16u
#define DEM_NO_SUCH_ELEMENT    0x30u

/** @brief All configured DTCs in one selected origin. */
#define DEM_DTC_GROUP_ALL_DTCS 0xffffffu

/** @brief Reserved for a future selectable configuration. */
typedef struct Dem_Config Dem_ConfigType;

/**
 * @brief Start volatile monitoring and clear debounce progress.
 * @note Serialize all Dem and NvM calls. Retry a failed shutdown first.
 * @see SWS_Dem_00179
 */
void Dem_PreInit(void);

/**
 * @brief Request initialization of the whole Dem block during Dem_Init.
 * @retval E_OK Accepted between PreInit and Init for a fully owned block.
 * @retval E_NOT_OK Outside the window or no block under exclusive ownership.
 * @note Serialized requests before Init share one asynchronous write.
 * @warning With DET on, a call after shutdown stops in Det.
 * @see SWS_Dem_91199
 */
Std_ReturnType Dem_InitAllNvmBlocks(void);

/**
 * @brief Query the initialization write while Dem is active.
 * @retval E_OK The default image was stored.
 * @retval DEM_PENDING The write is still queued.
 * @retval E_NOT_OK No request, failed write or Dem inactive.
 * @note Polling does not advance NvM. Serialize with the main functions.
 * @warning With DET on, a query outside active operation stops in Det.
 * @see SWS_Dem_91200
 */
Std_ReturnType Dem_InitAllNvmBlocksGetResult(void);

/**
 * @brief Restore or initialize storage while retaining early reports.
 * @param[in] ConfigPtr NULL_PTR selects the precompiled ECU.
 * @note Initialize NvM first when Dem accesses a block.
 * @see SWS_Dem_00181
 */
void Dem_Init(const Dem_ConfigType *ConfigPtr);

/**
 * @brief Save pending data. Repeat after a failed write to retry.
 * @see SWS_Dem_00182
 */
void Dem_Shutdown(void);

#if defined(AOSAR_NATIVE_DEM_STATUS) && \
    defined(AOSAR_DEM_ENABLE_CONDITION_COUNT)
/**
 * @brief Set one enable condition for subsequent event reports.
 * @param[in] EnableConditionID Zero-based condition index.
 * @param[in] ConditionFulfilled TRUE to fulfill the condition.
 * @retval E_OK The change took effect during this serial call.
 * @retval E_NOT_OK Dem is inactive or the condition is unknown.
 * @note A frozen timer resumes only on a new accepted report.
 * @see SWS_Dem_00201, SWS_Dem_00447, SWS_Dem_00449, SWS_Dem_00450
 */
Std_ReturnType Dem_SetEnableCondition(uint8 EnableConditionID,
                                      boolean ConditionFulfilled);
#endif /* Native status with enable conditions */

#if defined(AOSAR_NATIVE_DEM_STATUS) && \
    defined(AOSAR_DEM_STORAGE_CONDITION_COUNT)
/**
 * @brief Set one condition for subsequent storage decisions.
 * @param[in] StorageConditionID Zero-based storage condition index.
 * @param[in] ConditionFulfilled TRUE to permit storage under this condition.
 * @retval E_OK Condition set during this serial call.
 * @retval E_NOT_OK Dem is inactive or the condition is unknown.
 * @note A blocked result still updates the monitor and test status.
 * @see SWS_Dem_00556, SWS_Dem_00455, SWS_Dem_01309, SWS_Dem_01113
 */
Std_ReturnType Dem_SetStorageCondition(uint8 StorageConditionID,
                                       boolean ConditionFulfilled);
#endif /* Native status with storage conditions */

/**
 * @brief Update the monitor and defer optional UDS processing.
 * @param[in] EventId Configured event key.
 * @param[in] EventStatus PASSED, FAILED or a supported preliminary result.
 * @retval E_OK The report was accepted.
 * @retval E_NOT_OK Invalid event, result or phase, or reporting blocked.
 * @note Bound monitor change callbacks run synchronously while active.
 * @see SWS_Dem_00183, SWS_Dem_00626, SWS_Dem_00449, SWS_Dem_01282
 */
Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus);

#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
/**
 * @brief Report a result with live data for extended records.
 * @param[in] EventId Event configured for reporting with monitor data.
 * @param[in] EventStatus Same results as for Dem_SetEventStatus.
 * @param[in] monitorData0 First unsigned monitor word.
 * @param[in] monitorData1 Second unsigned monitor word.
 * @retval E_OK Report accepted.
 * @retval E_NOT_OK Invalid event, phase, reporting type or result, or blocked.
 * @note Serialize calls. The latest accepted member report supplies both
 *       words of a combined DTC. The words are volatile.
 * @see SWS_Dem_91037, SWS_Dem_01333
 */
Std_ReturnType Dem_SetEventStatusWithMonitorData(
    Dem_EventIdType EventId, Dem_EventStatusType EventStatus,
    Dem_MonitorDataType monitorData0, Dem_MonitorDataType monitorData1);
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */

#ifdef AOSAR_DEM_EVENT_AVAILABILITY
/**
 * @brief Queue an availability change from PreInit through active operation.
 * @param[in] EventId Runtime-configurable event key.
 * @param[in] AvailableStatus TRUE to enable, FALSE to disable.
 * @retval E_OK Request accepted. Read the result after the next active task.
 * @retval E_NOT_OK Invalid phase, excluded key, stored entry or protected status.
 * @note The last accepted request wins. A new fault can prevent deactivation.
 * @note The switch is volatile even when event history uses ordered NvM.
 * @see SWS_Dem_01080, SWS_Dem_01109, SWS_Dem_01302
 */
Std_ReturnType Dem_SetEventAvailable(Dem_EventIdType EventId,
                                     boolean AvailableStatus);
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */

/**
 * @brief Read the committed availability of an event.
 * @param[in] EventId Configured event key, including a static exclusion.
 * @param[out] AvailableStatus Non-null destination, unchanged on failure.
 * @retval E_OK TRUE for an available event or FALSE for a known exclusion.
 * @retval E_NOT_OK Not initialized, unknown event or null destination.
 * @note Enable conditions, DTC setting and suppression do not change this value.
 * @see SWS_Dem_91040, SWS_Dem_01346
 */
Std_ReturnType Dem_GetEventAvailable(Dem_EventIdType EventId,
                                     boolean *AvailableStatus);

/**
 * @brief Read the last qualified monitor status.
 * @param[in] EventID Configured event key.
 * @param[out] MonitorStatus Non-null destination, unchanged on failure.
 * @retval E_OK The monitor status was written.
 * @retval E_NOT_OK Invalid key, destination or lifecycle phase.
 * @see SWS_Dem_91007
 */
Std_ReturnType Dem_GetMonitorStatus(Dem_EventIdType EventID,
                                    Dem_MonitorStatusType *MonitorStatus);

/**
 * @brief Clear the monitor failure and debounce progress before testing.
 * @param[in] EventId Configured event key.
 * @retval E_OK The monitor remains untested for the current cycle.
 * @retval E_NOT_OK Invalid phase, unknown event or monitor already tested.
 * @note Leaves UDS status and prestored freeze frames intact.
 * @see SWS_Dem_91196 (draft), SWS_Dem_01390, SWS_Dem_01401
 */
Std_ReturnType Dem_ResetMonitorStatus(Dem_EventIdType EventId);

/**
 * @brief Read the current debounce state without advancing the event.
 * @param[in] EventId Configured counter-based or time-based event.
 * @param[out] DebouncingState Non-null destination, unchanged on failure.
 * @retval E_OK State derived from the current signed FDC.
 * @retval E_NOT_OK Invalid phase, key, pointer or monitor-internal event.
 * @note Unfulfilled enable conditions preclude DTR updates.
 * @see SWS_Dem_00730, SWS_Dem_00844, SWS_Dem_01000
 */
Std_ReturnType Dem_GetDebouncingOfEvent(Dem_EventIdType EventId,
                                         Dem_DebouncingStateType *DebouncingState);

/**
 * @brief Read the signed fault detection counter in the range -128 to 127.
 * @param[in] EventId Configured event key.
 * @param[out] FaultDetectionCounter Non-null destination, unchanged on error.
 * @retval E_OK The scaled or monitor-supplied counter was written.
 * @retval DEM_E_NO_FDC_AVAILABLE Monitor-internal event without an FDC.
 * @retval E_NOT_OK Invalid key, destination or lifecycle phase.
 * @return A failing synchronous monitor callback returns its own error.
 * @see SWS_Dem_00203, SWS_Dem_00204, SWS_Dem_00439
 */
Std_ReturnType Dem_GetFaultDetectionCounter(Dem_EventIdType EventId,
                                            sint8 *FaultDetectionCounter);

/**
 * @brief Control debounce progress without changing the monitor result.
 * @param[in] EventId Configured event key.
 * @param[in] DebounceResetStatus Freeze or reset command.
 * @retval E_OK The command was accepted.
 * @retval E_NOT_OK Invalid key, command or lifecycle phase.
 * @see SWS_Dem_00683
 */
Std_ReturnType
Dem_ResetEventDebounceStatus(Dem_EventIdType EventId,
                             Dem_DebounceResetStatusType DebounceResetStatus);

#ifdef AOSAR_NATIVE_DEM_STATUS
/**
 * @brief Read raw event status after the last scheduled UDS update.
 * @param[in] EventId Configured event ID.
 * @param[out] UDSStatusByte Non-null destination, unchanged on failure.
 * @retval E_OK The status was copied.
 * @retval E_NOT_OK Invalid phase, key or pointer.
 * @note A change callback can read the new byte while the event is available.
 * @see SWS_Dem_91008, SWS_Dem_00016, SWS_Dem_01426
 */
Std_ReturnType Dem_GetEventUdsStatus(Dem_EventIdType EventId,
                                     Dem_UdsStatusByteType *UDSStatusByte);

/**
 * @brief Qualify a dependent cycle for its leader's next restart.
 * @param[in] OperationCycleId Sparse dependent cycle ID.
 * @retval E_OK Qualification set.
 * @retval E_NOT_OK Invalid phase or cycle.
 * @see SWS_Dem_91001
 */
Std_ReturnType Dem_SetCycleQualified(uint8 OperationCycleId);

/**
 * @brief Read a dependent cycle's current qualification.
 * @param[in] OperationCycleId Sparse dependent cycle ID.
 * @param[out] isQualified Non-null destination, unchanged on failure.
 * @retval E_OK Qualification returned.
 * @retval E_NOT_OK Invalid phase, cycle or pointer.
 * @see SWS_Dem_00740
 */
Std_ReturnType Dem_GetCycleQualified(uint8 OperationCycleId,
                                     boolean *isQualified);

/**
 * @brief Request a new confirmation limit after PreInit.
 * @param[in] EventId Configured adaptable event.
 * @param[in] FailureCycleCounterThreshold Failed cycles, 1 through 255.
 * @retval E_OK Accepted for asynchronous processing.
 * @retval E_NOT_OK Invalid phase, event, threshold, policy or setting off.
 * @see SWS_Dem_91004
 */
Std_ReturnType
Dem_SetEventConfirmationThresholdCounter(Dem_EventIdType EventId,
                                         uint8 FailureCycleCounterThreshold);

#ifdef AOSAR_DEM_INDICATOR_COUNT
/**
 * @brief Read the highest priority active mode of an ordinary indicator.
 * @param[in] IndicatorId Configured identifier, independent of table order.
 * @param[out] IndicatorStatus Non-null destination, unchanged on failure.
 * @retval E_OK Mode returned, including OFF for an inactive indicator.
 * @retval E_NOT_OK Invalid phase, ID or pointer.
 * @note Non-reentrant. Serialize with reporting and the main function.
 *       With DET enabled invalid arguments or state stop the host.
 * @see SWS_Dem_00205, SWS_Dem_01361
 */
Std_ReturnType Dem_GetIndicatorStatus(uint8 IndicatorId,
                                      Dem_IndicatorStatusType *IndicatorStatus);
#endif /* defined(AOSAR_DEM_INDICATOR_COUNT) */

/**
 * @brief Request an external warning indicator status update.
 * @param[in] EventId Configured event ID.
 * @param[in] WIRStatus TRUE latches the external request until FALSE or
 *                      ECU restart. It selects no physical lamp mode.
 * @retval E_OK Accepted for asynchronous processing.
 * @retval E_NOT_OK Invalid phase or event, or DTC setting disabled.
 * @see SWS_Dem_00839
 */
Std_ReturnType Dem_SetWIRStatus(Dem_EventIdType EventId, boolean WIRStatus);

#ifdef AOSAR_NATIVE_DEM_DTC
/**
 * @brief Stop new reports for the client's affected event memories.
 * @param[in] ClientId Serial host client 0.
 * @retval E_OK Setting disabled. Existing queued reports remain accepted.
 * @retval E_NOT_OK Invalid phase or client.
 * @note Completes in this call. Reset or freeze follows each debounce class.
 * @see SWS_Dem_00242, SWS_Dem_01290, SWS_Dem_00079, SWS_Dem_00626
 */
Std_ReturnType Dem_DisableDTCSetting(uint8 ClientId);

/**
 * @brief Accept new reports for the client's event memories.
 * @param[in] ClientId Serial host client 0.
 * @retval E_OK Setting enabled. A frozen timer awaits its next report.
 * @retval E_NOT_OK Invalid phase or client.
 * @note Completes in this call. Optional monitor callbacks run later.
 * @see SWS_Dem_00243, SWS_Dem_00080, SWS_Dem_00656
 */
Std_ReturnType Dem_EnableDTCSetting(uint8 ClientId);

/**
 * @brief Read a DID from the resident entry's freeze frame.
 * @param[in] EventId Configured event ID, independent of client selection.
 * @param[in] RecordNumber Configured number or calculated ordinal.
 *        Only calculated numbering accepts 0xFF for the latest sample.
 * @param[in] DataId DID in the event's freeze frame.
 * @param[out] DestBuffer Non-null writable bytes, separate from BufSize.
 * @param[in,out] BufSize Non-null capacity in bytes, then bytes written.
 * @retval E_OK Returned the raw DID elements in reference order.
 * @retval DEM_NO_SUCH_ELEMENT No such record, DID or captured frame.
 * @retval DEM_BUFFER_TOO_SMALL The complete DID does not fit.
 * @retval E_NOT_OK Invalid phase, ID, pointer or capture in progress.
 * @note Both outputs stay unchanged on failure. Serialize with Dem updates.
 *       With DET enabled invalid arguments or state stop the host.
 * @see SWS_Dem_01191, SWS_Dem_00479, SWS_Dem_00991, SWS_Dem_01194
 */
Std_ReturnType Dem_GetEventFreezeFrameDataEx(Dem_EventIdType EventId,
                                             uint8 RecordNumber, uint16 DataId,
                                             uint8 *DestBuffer,
                                             uint16 *BufSize);

/**
 * @brief Read stored external and live internal data for a resident DTC.
 * @param[in] EventId Configured event ID, independent of client selection.
 * @param[in] RecordNumber Extended record number from 0x01 through 0xEF.
 * @param[out] DestBuffer Non-null writable bytes, separate from BufSize.
 * @param[in,out] BufSize Non-null capacity in bytes, then bytes written.
 * @retval E_OK Returned the raw elements in configuration order.
 * @retval DEM_NO_SUCH_ELEMENT Missing entry, record or required sample.
 * @retval DEM_BUFFER_TOO_SMALL The complete record does not fit.
 * @retval E_NOT_OK Invalid call, busy record or no valid current FDC.
 * @note Both outputs stay unchanged on failure. Serialize with Dem updates.
 *       With DET enabled invalid arguments or state stop the host.
 * @see SWS_Dem_01190, SWS_Dem_00477, SWS_Dem_00989, SWS_Dem_01062
 */
Std_ReturnType Dem_GetEventExtendedDataRecordEx(Dem_EventIdType EventId,
                                                uint8 RecordNumber,
                                                uint8 *DestBuffer,
                                                uint16 *BufSize);

/**
 * @brief Read the overflow latch of one event memory.
 * @param[in] ClientId Host client zero.
 * @param[in] DTCOrigin Primary memory or 0x0100 plus user memory ID.
 * @param[out] OverflowIndication Non-null output, unchanged on failure.
 * @retval E_OK Returned the latch set by insertion at capacity.
 * @retval E_NOT_OK Invalid phase, client, origin or pointer.
 * @note Serialize with the main function. With DET enabled invalid
 *       arguments or state stop the host.
 * @see SWS_Dem_00398, SWS_Dem_00559
 */
Std_ReturnType Dem_GetEventMemoryOverflow(uint8 ClientId,
                                          Dem_DTCOriginType DTCOrigin,
                                          boolean *OverflowIndication);

/**
 * @brief Count allocated entries, including preliminary entries.
 * @param[in] ClientId Host client zero.
 * @param[in] DTCOrigin Primary memory or 0x0100 plus user memory ID.
 * @param[out] NumberOfEventMemoryEntries Non-null, unchanged on failure.
 * @retval E_OK Returned a count from zero through the configured capacity.
 * @retval E_NOT_OK Invalid phase, client, origin or pointer.
 * @note Serialize with the main function. With DET enabled invalid
 *       arguments or state stop the host.
 * @see SWS_Dem_00651, SWS_Dem_00652
 */
Std_ReturnType
Dem_GetNumberOfEventMemoryEntries(uint8 ClientId, Dem_DTCOriginType DTCOrigin,
                                  uint8 *NumberOfEventMemoryEntries);

/**
 * @brief Resolve a mapped event to its UDS code.
 * @param[in] EventId Configured event ID.
 * @param[in] DTCFormat DEM_DTC_FORMAT_UDS.
 * @param[out] DTCOfEvent Non-null destination, unchanged on failure.
 * @retval E_OK The code was copied.
 * @retval DEM_E_NO_DTC_AVAILABLE No mapping in the requested format.
 * @retval E_NOT_OK Invalid phase, event or pointer.
 * @see SWS_Dem_00198
 */
Std_ReturnType Dem_GetDTCOfEvent(Dem_EventIdType EventId,
                                 Dem_DTCFormatType DTCFormat,
                                 uint32 *DTCOfEvent);

/**
 * @brief Select one UDS code or all codes for the next operation.
 * @param[in] ClientId Serial host client 0.
 * @param[in] DTC UDS value or DEM_DTC_GROUP_ALL_DTCS.
 * @param[in] DTCFormat Requested format.
 * @param[in] DTCOrigin Primary memory or 0x0100 plus user memory ID.
 * @retval E_OK Selection recorded. The next operation checks its validity.
 * @retval DEM_BUSY A clear operation is still executing.
 * @retval E_NOT_OK Invalid client or lifecycle phase.
 * @see SWS_Dem_91016
 */
Std_ReturnType Dem_SelectDTC(uint8 ClientId, uint32 DTC,
                             Dem_DTCFormatType DTCFormat,
                             Dem_DTCOriginType DTCOrigin);

/**
 * @brief Check the current DTC selection without consuming it.
 * @param[in] ClientId Serial host client 0.
 * @retval E_OK A configured UDS code or the all-DTC group is selected.
 * @retval DEM_WRONG_DTC Missing selection, invalid code or format.
 * @retval DEM_WRONG_DTCORIGIN Unknown memory.
 * @retval DEM_BUSY A clear operation is pending.
 * @retval E_NOT_OK Invalid phase or client.
 * @see SWS_Dem_91023, SWS_Dem_01256, SWS_Dem_01257, SWS_Dem_01258
 */
Std_ReturnType Dem_GetDTCSelectionResult(uint8 ClientId);

/**
 * @brief Check the selection against the configured clear scope.
 * @param[in] ClientId Serial host client 0.
 * @retval E_OK The selection is in scope. A lock can still block clearing.
 * @retval DEM_WRONG_DTC Missing, invalid or out-of-scope selection.
 * @retval DEM_WRONG_DTCORIGIN Unknown memory.
 * @retval DEM_BUSY A clear operation is pending.
 * @retval E_NOT_OK Invalid phase or client.
 * @see SWS_Dem_91020, SWS_Dem_01296
 */
Std_ReturnType Dem_GetDTCSelectionResultForClearDTC(uint8 ClientId);

#ifdef AOSAR_DEM_DTC_SUPPRESSION
/**
 * @brief Hide or reveal the selected DTC in diagnostic output.
 * @param[in] ClientId Serial host client 0.
 * @param[in] SuppressionStatus TRUE to hide the code, FALSE to reveal it.
 * @retval E_OK Visibility updated without changing event processing.
 * @retval E_NOT_OK Invalid client or phase.
 * @retval DEM_WRONG_DTC Missing, invalid or group selection.
 * @retval DEM_WRONG_DTCORIGIN Unknown memory.
 * @retval DEM_BUSY A clear operation is pending.
 * @see SWS_Dem_01047, SWS_Dem_01315
 */
Std_ReturnType Dem_SetDTCSuppression(uint8 ClientId, boolean SuppressionStatus);

/**
 * @brief Read the explicit suppression flag of the selected DTC.
 * @param[in] ClientId Serial host client 0.
 * @param[out] SuppressionStatus Non-null destination, unchanged on failure.
 * @retval E_OK Flag returned independently of event mappings or storage.
 * @retval E_NOT_OK Invalid client, phase or pointer.
 * @retval DEM_WRONG_DTC Missing, invalid or group selection.
 * @retval DEM_WRONG_DTCORIGIN Unknown memory.
 * @retval DEM_BUSY A clear operation is pending.
 * @see SWS_Dem_91025, SWS_Dem_01307
 */
Std_ReturnType Dem_GetDTCSuppression(uint8 ClientId, boolean *SuppressionStatus);
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */

/**
 * @brief Read the masked status of the selected DTC.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DTCStatus Non-null destination, unchanged on failure.
 * @retval E_OK The status was copied.
 * @retval E_NOT_OK Invalid phase, client or pointer.
 * @retval DEM_WRONG_DTC Missing, invalid or suppressed selection.
 * @retval DEM_WRONG_DTCORIGIN Unknown memory.
 * @retval DEM_NO_SUCH_ELEMENT No event assigned to the DTC.
 * @retval DEM_BUSY A clear operation is pending.
 * @see SWS_Dem_00212
 */
Std_ReturnType Dem_GetStatusOfDTC(uint8 ClientId, uint8 *DTCStatus);

/** @brief Occurrence in primary memory (SWS_Dem_00935). */
typedef uint8 Dem_DTCRequestType;
#define DEM_FIRST_FAILED_DTC           0x01u
#define DEM_MOST_RECENT_FAILED_DTC     0x02u
#define DEM_FIRST_DET_CONFIRMED_DTC    0x03u
#define DEM_MOST_REC_DET_CONFIRMED_DTC 0x04u

/**
 * @brief Find a resident primary DTC by failure or confirmation order.
 * @param[in] ClientId Serial host client 0.
 * @param[in] DTCRequest First or most recent failure or confirmation.
 * @param[out] DTC Non-null UDS code destination, unchanged on failure.
 * @retval E_OK A matching DTC was returned.
 * @retval DEM_NO_SUCH_ELEMENT No qualifying resident.
 * @retval E_NOT_OK Invalid phase, client, request or pointer.
 * @note After restart, existing images seed both orders from slot order.
 * @see SWS_Dem_00218, SWS_Dem_00219, SWS_Dem_00221
 */
Std_ReturnType Dem_GetDTCByOccurrenceTime(uint8 ClientId,
                                         Dem_DTCRequestType DTCRequest,
                                         uint32 *DTC);

/** @brief DTC translation identifier reported to Dcm (SWS_Dem_00936). */
typedef uint8 Dem_DTCTranslationFormatType;
#define DEM_DTC_TRANSLATION_ISO15031_6        0x00u
#define DEM_DTC_TRANSLATION_ISO14229_1        0x01u
#define DEM_DTC_TRANSLATION_SAEJ1939_73       0x02u
#define DEM_DTC_TRANSLATION_ISO11992_4        0x03u
#define DEM_DTC_TRANSLATION_J2012DA_FORMAT_04 0x04u

/**
 * @brief Read the configured translation for the client's event memory set.
 * @param[in] ClientId Serial host client 0.
 * @return ISO 14229-1 for this profile, or 0xFF on invalid phase or client
 *         when development error detection is off.
 * @see SWS_Dem_00230, SWS_Dem_00231
 */
Dem_DTCTranslationFormatType Dem_GetTranslationType(uint8 ClientId);

/** @brief UDS severity and class bits (SWS_Dem_00937). */
typedef uint8 Dem_DTCSeverityType;
#define DEM_SEVERITY_NO_SEVERITY           0x00u
#define DEM_SEVERITY_WWHOBD_CLASS_NO_CLASS 0x01u
#define DEM_SEVERITY_WWHOBD_CLASS_A        0x02u
#define DEM_SEVERITY_WWHOBD_CLASS_B1       0x04u
#define DEM_SEVERITY_WWHOBD_CLASS_B2       0x08u
#define DEM_SEVERITY_WWHOBD_CLASS_C        0x10u
#define DEM_SEVERITY_MAINTENANCE_ONLY      0x20u
#define DEM_SEVERITY_CHECK_AT_NEXT_HALT    0x40u
#define DEM_SEVERITY_CHECK_IMMEDIATELY     0x80u

/**
 * @brief Read the union of configured severities of mapped DTCs in all
 *        memories of the client's set. No DTC selection is required.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DTCSeverityMask Non-null destination, unchanged on failure.
 * @retval E_OK Mask returned, zero if no severity bits are supported.
 * @retval E_NOT_OK Invalid phase, client or pointer.
 * @see SWS_Dem_01168, SWS_Dem_01181, SWS_Dem_01182
 */
Std_ReturnType
Dem_GetDTCSeverityAvailabilityMask(uint8 ClientId,
                                   Dem_DTCSeverityType *DTCSeverityMask);

/**
 * @brief Read the selected DTC severity, zero if not configured.
 * @param[out] DTCSeverity Non-null destination, unchanged on failure.
 * @param[in] ClientId Serial host client 0.
 * @retval E_OK Severity returned.
 * @retval E_NOT_OK Invalid phase, client or pointer.
 * @retval DEM_WRONG_DTC Missing, invalid or suppressed selection.
 * @retval DEM_WRONG_DTCORIGIN Unknown memory.
 * @retval DEM_BUSY A clear operation is pending.
 * @see SWS_Dem_00232
 */
Std_ReturnType Dem_GetSeverityOfDTC(Dem_DTCSeverityType *DTCSeverity,
                                    uint8 ClientId);

/**
 * @brief Read the selected DTC functional unit, zero if not configured.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DTCFunctionalUnit Non-null destination, unchanged on failure.
 * @retval E_OK Functional unit returned.
 * @retval E_NOT_OK Invalid phase, client or pointer.
 * @retval DEM_WRONG_DTC Missing, invalid or suppressed selection.
 * @retval DEM_WRONG_DTCORIGIN Unknown memory.
 * @retval DEM_BUSY A clear operation is pending.
 * @see SWS_Dem_00594
 */
Std_ReturnType Dem_GetFunctionalUnitOfDTC(uint8 ClientId,
                                          uint8 *DTCFunctionalUnit);

/**
 * @brief Start or replace the status filter independently of record reads.
 * @param[in] ClientId Serial host client 0.
 * @param[in] DTCStatusMask Any matching supported bit, zero for all mapped DTCs.
 * @param[in] DTCFormat DEM_DTC_FORMAT_UDS.
 * @param[in] DTCOrigin Primary memory or 0x0100 plus user memory ID.
 * @param[in] FilterWithSeverity Also require matching severity bits.
 * @param[in] DTCSeverityMask Ignored unless FilterWithSeverity is TRUE.
 * @param[in] FilterForFaultDetectionCounter Restrict the maximum FDC to 1..126.
 * @retval E_OK Filter accepted and iteration restarted.
 * @retval E_NOT_OK Invalid client, phase, format or origin.
 * @see SWS_Dem_00208
 */
Std_ReturnType Dem_SetDTCFilter(uint8 ClientId, uint8 DTCStatusMask,
                                Dem_DTCFormatType DTCFormat,
                                Dem_DTCOriginType DTCOrigin,
                                boolean FilterWithSeverity,
                                Dem_DTCSeverityType DTCSeverityMask,
                                boolean FilterForFaultDetectionCounter);

/**
 * @brief Count current matches without advancing the DTC filter.
 * @param[in] ClientId Serial host client 0.
 * @param[out] NumberOfFilteredDTC Total matches on success.
 * @retval E_OK Count returned.
 * @retval E_NOT_OK Invalid client, phase, pointer or missing filter.
 * @see SWS_Dem_00214
 */
Std_ReturnType Dem_GetNumberOfFilteredDTC(uint8 ClientId,
                                          uint16 *NumberOfFilteredDTC);

/**
 * @brief Return one matching UDS DTC and its full available status.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DTC Three-byte UDS code on success.
 * @param[out] DTCStatus Combined status masked by the memory on success.
 * @retval E_OK One pair returned.
 * @retval DEM_NO_SUCH_ELEMENT End of the filtered list.
 * @retval E_NOT_OK Invalid client, phase, pointer or missing filter.
 * @see SWS_Dem_00215
 */
Std_ReturnType Dem_GetNextFilteredDTC(uint8 ClientId, uint32 *DTC,
                                      uint8 *DTCStatus);

/**
 * @brief Advance the DTC cursor with fault detection counter filtering on.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DTC Three-byte UDS code on success.
 * @param[out] DTCFaultDetectionCounter Highest member FDC, from 1 to 126.
 * @retval E_OK One matching DTC returned.
 * @retval DEM_NO_SUCH_ELEMENT End of the filtered list.
 * @retval E_NOT_OK Invalid client, phase, pointer or no active FDC filter.
 * @see SWS_Dem_00227
 */
Std_ReturnType Dem_GetNextFilteredDTCAndFDC(uint8 ClientId, uint32 *DTC,
                                            sint8 *DTCFaultDetectionCounter);

/**
 * @brief Advance the status filter set by Dem_SetDTCFilter.
 * @note A supported-record filter is rejected without advancing it.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DTC Three-byte UDS code on success.
 * @param[out] DTCStatus Combined status masked by the memory on success.
 * @param[out] DTCSeverity Configured severity or zero.
 * @param[out] DTCFunctionalUnit Configured functional unit or zero.
 * @retval E_OK One matching DTC returned.
 * @retval DEM_NO_SUCH_ELEMENT End of the filtered list.
 * @retval E_NOT_OK Invalid client, phase, pointer or missing filter.
 * @see SWS_Dem_00281
 */
Std_ReturnType
Dem_GetNextFilteredDTCAndSeverity(uint8 ClientId, uint32 *DTC, uint8 *DTCStatus,
                                  Dem_DTCSeverityType *DTCSeverity,
                                  uint8 *DTCFunctionalUnit);

/**
 * @brief Restart enumeration of stored UDS snapshots in primary memory.
 * @param[in] ClientId Serial host client 0.
 * @param[in] DTCFormat DEM_DTC_FORMAT_UDS.
 * @retval E_OK Filter set independently of the selected DTC and its lock.
 * @retval E_NOT_OK Invalid client, phase or unsupported format.
 * @note An unsupported format invalidates this client's previous filter.
 * @see SWS_Dem_00209
 */
Std_ReturnType Dem_SetFreezeFrameRecordFilter(uint8 ClientId,
                                              Dem_DTCFormatType DTCFormat);

/**
 * @brief Count the entire live primary snapshot set without advancing.
 * @param[in] ClientId Serial host client 0.
 * @param[out] NumberOfFilteredRecords Stored record count on success.
 * @retval E_OK Count returned, including zero when no records are stored.
 * @retval DEM_PENDING Capture in progress. Retry after the callback.
 * @retval E_NOT_OK Invalid client, phase, pointer or missing filter.
 * @see SWS_Dem_91191
 */
Std_ReturnType
Dem_GetNumberOfFreezeFrameRecords(uint8 ClientId,
                                  uint16 *NumberOfFilteredRecords);

/**
 * @brief Return the next primary DTC and stored snapshot number.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DTC UDS code on success.
 * @param[out] RecordNumber Calculated or configured number on success.
 * @retval E_OK One pair returned in DTC table and record slot order.
 * @retval DEM_NO_SUCH_ELEMENT End of the sequence.
 * @retval DEM_PENDING Capture in progress. Retry after the callback.
 * @retval E_NOT_OK Invalid client, phase, pointer or missing filter.
 * @note Reset the filter to revisit slots after changes to event memory.
 * @see SWS_Dem_00224
 */
Std_ReturnType Dem_GetNextFilteredRecord(uint8 ClientId, uint32 *DTC,
                                         uint8 *RecordNumber);

/**
 * @brief Protect the selected DTC's stored frames and extended records.
 * @param[in] ClientId Serial host client 0.
 * @retval E_OK Protected until release, including repeated locks of this DTC.
 * @retval E_NOT_OK Invalid client, phase, missing selection or a different lock.
 * @retval DEM_WRONG_DTC Invalid code, format or group.
 * @retval DEM_WRONG_DTCORIGIN Invalid memory.
 * @retval DEM_BUSY A clear operation is pending.
 * @note Serialize calls. UDS status and internal elements remain live.
 * @see SWS_Dem_00233
 */
Std_ReturnType Dem_DisableDTCRecordUpdate(uint8 ClientId);

/**
 * @brief Release this client's lock even after selecting another DTC.
 * @param[in] ClientId Serial host client 0.
 * @retval E_OK Released. Future triggers can update records.
 * @retval E_NOT_OK Invalid client, phase or no active lock.
 * @see SWS_Dem_00234
 */
Std_ReturnType Dem_EnableDTCRecordUpdate(uint8 ClientId);

/**
 * @brief Select a snapshot on one DTC without changing extended data selection.
 * @param[in] ClientId Serial host client 0.
 * @param[in] RecordNumber Calculated or configured number, 0xFF for all.
 * @retval E_OK Record support will be checked on size or read.
 * @retval DEM_WRONG_DTC Missing, invalid or suppressed selection.
 * @retval DEM_WRONG_DTCORIGIN Invalid memory.
 * @retval DEM_BUSY A clear operation is pending.
 * @retval E_NOT_OK Invalid client or phase.
 * @note Lock the DTC before measuring if processing can occur between calls.
 * @see SWS_Dem_91015
 */
Std_ReturnType Dem_SelectFreezeFrameData(uint8 ClientId, uint8 RecordNumber);

/**
 * @brief Measure all selected stored snapshots without advancing the cursor.
 * @param[in] ClientId Serial host client 0.
 * @param[out] SizeOfFreezeFrame Total bytes including record and DID headers.
 * @retval E_OK Size returned, zero for an empty selection.
 * @retval DEM_NO_SUCH_ELEMENT Unsupported record number.
 * @retval DEM_WRONG_DTC The selected DTC is suppressed.
 * @retval E_NOT_OK Missing selection, invalid client, phase, pointer or busy reader.
 * @see SWS_Dem_00238
 */
Std_ReturnType Dem_GetSizeOfFreezeFrameSelection(uint8 ClientId,
                                                 uint32 *SizeOfFreezeFrame);

/**
 * @brief Read one snapshot in slot order, skipping gaps for 0xFF.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DestBuffer Number, DID count, then big-endian DIDs and data.
 * @param[in,out] BufSize Capacity on entry, bytes written on success.
 * @retval E_OK Record returned, zero bytes for an absent single record.
 * @retval DEM_BUFFER_TOO_SMALL No partial write or cursor movement.
 * @retval DEM_NO_SUCH_ELEMENT Unsupported number or end of selection.
 * @retval DEM_WRONG_DTC The selected DTC is suppressed.
 * @retval E_NOT_OK Missing selection, invalid client, phase, pointer or busy reader.
 * @see SWS_Dem_00236
 */
Std_ReturnType Dem_GetNextFreezeFrameData(uint8 ClientId, uint8 *DestBuffer,
                                          uint16 *BufSize);

/**
 * @brief Select extended data on the current single DTC. Lock before
 * measuring if status processing can occur between record reads.
 * @param[in] ClientId Serial host client 0.
 * @param[in] ExtendedDataNumber Record, 0xFF for all, or 0xFE in primary
 * memory for records 0x90 through 0x9F.
 * @retval E_OK Record support will be checked on size or read.
 * @retval DEM_WRONG_DTC Missing, invalid or suppressed selection.
 * @retval DEM_WRONG_DTCORIGIN Invalid memory.
 * @retval DEM_BUSY A clear operation is pending.
 * @retval E_NOT_OK Invalid client or phase.
 * @see SWS_Dem_91017
 */
Std_ReturnType Dem_SelectExtendedDataRecord(uint8 ClientId,
                                            uint8 ExtendedDataNumber);

/**
 * @brief Measure all selected stored records without advancing the cursor.
 * @param[in] ClientId Serial host client 0.
 * @param[out] SizeOfExtendedDataRecord Byte count including record numbers.
 * @retval E_OK Size returned, zero for an empty selection.
 * @retval DEM_NO_SUCH_ELEMENT Unsupported record number.
 * @retval DEM_WRONG_DTC The selected DTC is suppressed.
 * @retval E_NOT_OK Missing selection, invalid client, phase or pointer.
 * @see SWS_Dem_00240
 */
Std_ReturnType
Dem_GetSizeOfExtendedDataRecordSelection(uint8 ClientId,
                                         uint32 *SizeOfExtendedDataRecord);

/**
 * @brief Read one complete record in ascending order, number first.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DestBuffer Non-null storage, unchanged on error.
 * @param[in,out] BufSize Capacity then bytes written, unchanged on error.
 * @retval E_OK Record returned, zero bytes for an absent single record.
 * @retval DEM_NO_SUCH_ELEMENT Unsupported number or end of selection.
 * @retval DEM_BUFFER_TOO_SMALL Retry with a larger buffer.
 * @retval DEM_WRONG_DTC The selected DTC is suppressed.
 * @retval E_NOT_OK Missing selection, invalid call, busy reader or no live FDC.
 * @see SWS_Dem_00239
 */
Std_ReturnType Dem_GetNextExtendedDataRecord(uint8 ClientId, uint8 *DestBuffer,
                                             uint16 *BufSize);

/**
 * @brief Read the status mask of one memory.
 * @param[in] ClientId Serial host client 0.
 * @param[out] DTCStatusMask Non-null destination, unchanged on error.
 * @param[in] DTCOrigin Primary memory or 0x0100 plus user memory ID.
 * @retval E_OK The status mask was copied.
 * @retval E_NOT_OK Invalid phase, client, origin or pointer.
 * @see SWS_Dem_00213
 */
Std_ReturnType
Dem_GetDTCStatusAvailabilityMask(uint8 ClientId,
                                 Dem_UdsStatusByteType *DTCStatusMask,
                                 Dem_DTCOriginType DTCOrigin);

/**
 * @brief Request or poll a volatile clear of all selected members.
 * @param[in] ClientId Serial host client 0.
 * @retval DEM_PENDING Call again after Dem_MainFunction.
 * @retval E_OK Cleared in RAM. A group may retain individual denied DTCs.
 * @retval DEM_CLEAR_FAILED Every selected DTC was denied.
 * @retval E_NOT_OK Invalid phase or client.
 * @retval DEM_WRONG_DTC Invalid, suppressed or out-of-scope selection.
 * @retval DEM_WRONG_DTCORIGIN Unknown memory.
 * @retval DEM_BUSY The clear would include a protected DTC.
 * @see SWS_Dem_00665
 */
Std_ReturnType Dem_ClearDTC(uint8 ClientId);
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */

#endif /* DEM_H */
