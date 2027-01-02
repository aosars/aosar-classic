/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_metadata.c
 * @brief Check ECU types, metadata and pull bindings in all builds.
 */

#include "ComStack_Types.h"
#include "CanIf_Cfg.h"
#include "Com_Cfg.h"
#include "Com.h"
#include "LSduR_Cfg.h"
#include "LSduR_CanTp.h"
#include "PduR_Cfg.h"
#include "PduR_CanTp.h"
#include "PduR_Com.h"
#include "Std_Types.h"
#include "check_type.h"
#ifdef AOSAR_DEM_API
#include "Dem.h"
#endif /* defined(AOSAR_DEM_API) */
#ifdef AOSAR_NATIVE_DEM
#include "Dem_Config.h"
#endif /* defined(AOSAR_NATIVE_DEM) */
#ifdef AOSAR_DEM_TABLES
#include "Dem_Cfg.h"
#endif /* defined(AOSAR_DEM_TABLES) */
#ifdef AOSAR_NATIVE_COMM
#include "ComM_Cfg.h"
#endif /* defined(AOSAR_NATIVE_COMM) */
#ifdef AOSAR_CHECK_TARGET_COM
#include "CanIf_Config.h"
#include "CanSM_Cfg.h"
#include "Com_Config.h"
#ifdef AOSAR_NATIVE_COMM
#include "ComM_Config.h"
#endif /* defined(AOSAR_NATIVE_COMM) */
#include "Aosar_CheckedCom.h"
#endif /* defined(AOSAR_CHECK_TARGET_COM) */

#include <stddef.h>

/* SWS_CANIF_CONSTR_00017. Both stock CAN interfaces borrow the payload.
 * Reject even a target-only override before a route can retain it. */
#ifdef COM_RX_RETAINED_COUNT
_Static_assert((COM_RX_RETAINED_COUNT) == 0u,
               "Retained buffers require a different lower interface");
#endif /* defined(COM_RX_RETAINED_COUNT) */
#ifdef COM_TX_RETAINED_COUNT
_Static_assert((COM_TX_RETAINED_COUNT) == 0u,
               "Retained buffers require a different lower interface");
#endif /* defined(COM_TX_RETAINED_COUNT) */
#ifdef PDUR_COM_RELEASE_RX_BUFFER
_Static_assert((PDUR_COM_RELEASE_RX_BUFFER) == STD_OFF,
               "Retained buffers require a different lower interface");
#endif /* defined(PDUR_COM_RELEASE_RX_BUFFER) */

#ifdef AOSAR_DEM_TABLES
#ifdef AOSAR_NATIVE_DEM
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
_Static_assert(
    AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].JumpUpValue, const sint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].JumpDownValue,
                      const sint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].Storage, const boolean *) &&
        AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].JumpUp, const boolean *) &&
        AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].JumpDown, const boolean *),
    "Invalid Dem counter types");
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#ifdef AOSAR_EXPECTED_DEM_DET
_Static_assert((DEM_DEV_ERROR_DETECT) == AOSAR_EXPECTED_DEM_DET,
               "Invalid DEM_DEV_ERROR_DETECT override");
#if (DEM_DEV_ERROR_DETECT) != (AOSAR_EXPECTED_DEM_DET)
#error "Inconsistent DEM_DEV_ERROR_DETECT"
#endif /* (DEM_DEV_ERROR_DETECT) != (AOSAR_EXPECTED_DEM_DET) */
#endif /* defined(AOSAR_EXPECTED_DEM_DET) */
#ifdef AOSAR_EXPECTED_NVM_DET
_Static_assert((NVM_DEV_ERROR_DETECT) == AOSAR_EXPECTED_NVM_DET,
               "Invalid NVM_DEV_ERROR_DETECT override");
#if (NVM_DEV_ERROR_DETECT) != (AOSAR_EXPECTED_NVM_DET)
#error "Inconsistent NVM_DEV_ERROR_DETECT"
#endif /* (NVM_DEV_ERROR_DETECT) != (AOSAR_EXPECTED_NVM_DET) */
#endif /* defined(AOSAR_EXPECTED_NVM_DET) */
#ifdef AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemInitialUnavailableIndices[0],
                             const uint16 *),
               "Invalid Dem initial availability index type");
#endif /* defined(AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT) */
#ifdef AOSAR_DEM_UNAVAILABLE_EVENT_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemUnavailableEvents[0], const uint16 *),
               "Invalid Dem unavailable event type");
#endif /* defined(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) */
#ifdef AOSAR_DEM_UNAVAILABLE_DTC_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemUnavailableDtcs[0], const uint16 *),
               "Invalid Dem unavailable DTC type");
#endif /* defined(AOSAR_DEM_UNAVAILABLE_DTC_COUNT) */
#ifdef AOSAR_NATIVE_DEM_STATUS
#ifdef AOSAR_DEM_UDS_CHANGE_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemUdsChangeIndices[0], const uint16 *),
               "Invalid Dem UDS change index type");
#endif /* defined(AOSAR_DEM_UDS_CHANGE_COUNT) */
#ifdef AOSAR_DEM_MONITOR_CHANGE_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemMonitorChangeIndices[0], const uint16 *),
               "Invalid Dem monitor change index type");
#endif /* defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) */
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemDataChangeIndices[0], const uint16 *),
               "Invalid Dem data change index type");
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemClearAllowedIndices[0], const uint16 *),
               "Invalid Dem clear permission index type");
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemInitMonitorIndices[0], const uint16 *),
               "Invalid Dem monitor initialization index type");
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemEnableMasks[0], const uint32 *),
               "Invalid Dem enable mask type");
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemStorageMasks[0], const uint32 *),
               "Invalid Dem storage mask type");
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_COUNTER_FDC
_Static_assert(((AOSAR_DEM_COUNTER_FDC) == STD_ON) &&
                   AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].FdcThreshold,
                                 const sint16 *),
               "Invalid Dem counter FDC");
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
#ifdef AOSAR_DEM_TIME_FDC
_Static_assert(((AOSAR_DEM_TIME_FDC) == STD_ON) &&
                   AOSAR_TYPE_IS(&Aosar_DemTimeClasses[0].FdcThresholdUs,
                                 const uint32 *),
               "Invalid Dem time FDC");
#endif /* defined(AOSAR_DEM_TIME_FDC) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemAgingDtcs[0].DtcIndex, const uint16 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemAgingDtcs[0].CycleIndex,
                                 const uint8 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemAgingDtcs[0].Threshold,
                                 const uint8 *),
               "Invalid Dem aging types");
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemIndicatorIds[0], const uint8 *),
               "Invalid Dem indicator IDs");
#endif /* defined(AOSAR_DEM_INDICATOR_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
_Static_assert(
    AOSAR_TYPE_IS(&Aosar_DemIndicatorBindings[0].EventIndex, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemIndicatorBindings[0].IndicatorIndex,
                      const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemIndicatorBindings[0].FailureThreshold,
                      const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemIndicatorBindings[0].HealingThreshold,
                      const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemIndicatorBindings[0].Behaviour,
                      const Aosar_DemIndicatorModeType *),
    "Invalid Dem indicator types");
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#ifdef DEM_HAS_IMMEDIATE
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemImmediateDtcs[0], const uint16 *),
               "Invalid Dem first occurrence index");
#endif /* defined(DEM_HAS_IMMEDIATE) */
_Static_assert(
    AOSAR_TYPE_IS(&Aosar_DemCycles[0].Id, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemCycles[0].Dependent, const boolean *) &&
        AOSAR_TYPE_IS(&Aosar_DemCycles[0].LeadingIndex, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemEventCycles[0].EventId, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemEventCycles[0].CycleIndex, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemEventCycles[0].Adaptable, const boolean *) &&
        AOSAR_TYPE_IS(&Aosar_DemEventCycles[0].Recoverable, const boolean *) &&
        AOSAR_TYPE_IS(&Aosar_DemEventCycles[0].ConfirmationThreshold,
                      const uint8 *),
    "Invalid Dem cycle types");
#ifdef AOSAR_NATIVE_DEM_DTC
#ifdef AOSAR_DEM_SEVERITY_NO_SEVERITY
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemDtcs[0].Severity, const uint8 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemDtcs[0].HasSeverity,
                                 const boolean *),
               "Invalid Dem severity types");
#endif /* defined(AOSAR_DEM_SEVERITY_NO_SEVERITY) */
#ifdef AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemDtcs[0].FunctionalUnit, const uint8 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemDtcs[0].HasFunctionalUnit,
                                 const boolean *),
               "Invalid Dem functional unit types");
#endif /* defined(AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY) */
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
_Static_assert(
    AOSAR_TYPE_IS(&Aosar_DemMemories[0].Numeration,
                  const Aosar_DemNumerationType *) &&
        AOSAR_TYPE_IS(&Aosar_DemFreezeElements[0].DtcIndex, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemFreezeElements[0].DataId, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemFreezeElements[0].Offset, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemFreezeElements[0].Size, const uint8 *),
    "Invalid Dem freeze frame types");
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemPrestoreEvents[0], const uint16 *),
               "Invalid Dem prestorage event type");
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemPrestoreNvMEvents[0], const uint16 *),
               "Invalid Dem nonvolatile prestorage event type");
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
_Static_assert(
    AOSAR_TYPE_IS(&Aosar_DemFreezeRecords[0].DtcIndex, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemFreezeRecords[0].RecordNumber, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemFreezeRecords[0].Trigger, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemFreezeRecords[0].Update, const boolean *),
    "Invalid Dem freeze frame record types");
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemFreezeLimits[0], const uint8 *),
               "Invalid Dem freeze frame limit type");
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
#ifdef AOSAR_DEM_OCCURRENCE
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemMemories[0].Occurrence,
                             const Aosar_DemOccurrenceType *),
               "Invalid Dem occurrence type");
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
_Static_assert(
    AOSAR_TYPE_IS(&Aosar_DemExternalRecords[0].First, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemExternalRecords[0].Offset, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemExternalRecords[0].Trigger, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemExternalRecords[0].Update, const boolean *) &&
        AOSAR_TYPE_IS(&Aosar_DemExternalSizes[0], const uint8 *),
    "Invalid Dem external record types");
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemFreezeMonitorIndices[0], const uint16 *),
               "Invalid Dem monitor frame index type");
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemMonitorDataIndices[0], const uint16 *),
               "Invalid Dem monitor data index type");
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemAssociatedIds[0].DtcIndex,
                             const uint16 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemAssociatedIds[0].Value,
                                 const uint16 *),
               "Invalid Dem associated ID fields");
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
#ifdef AOSAR_DEM_SIGNIFICANCE
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemDtcAttributes[0].Significance,
                             const Aosar_DemSignificanceType *) &&
                   (AOSAR_DEM_SIGNIFICANCE_UNSPECIFIED == 0) &&
                   (AOSAR_DEM_EVENT_SIGNIFICANCE_FAULT == 1) &&
                   (AOSAR_DEM_EVENT_SIGNIFICANCE_OCCURRENCE == 2),
               "Invalid Dem significance encoding");
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemExtendedElements[0].DtcIndex,
                             const uint16 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemExtendedElements[0].RecordNumber,
                                 const uint8 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemExtendedElements[0].Element,
                                 const uint8 *),
               "Invalid Dem extended element types");
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
_Static_assert(
    AOSAR_TYPE_IS(&Aosar_DemDtcs[0].Value, const uint32 *) &&
        AOSAR_TYPE_IS(&Aosar_DemDtcs[0].AttributesIndex, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemDtcAttributes[0].MemoryIndex, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemDtcAttributes[0].Priority, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemMemories[0].UserDefined, const boolean *) &&
        AOSAR_TYPE_IS(&Aosar_DemMemories[0].Capacity, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemMemories[0].StatusMask, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemMemories[0].Identifier, const uint8 *) &&
        AOSAR_TYPE_IS(&Aosar_DemMemories[0].Displacement,
                      const Aosar_DemDisplacementType *) &&
        AOSAR_TYPE_IS(&Aosar_DemMemories[0].Trigger,
                      const Aosar_DemStorageTriggerType *) &&
        AOSAR_TYPE_IS(&Aosar_DemEventDtcs[0].EventId, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemEventDtcs[0].EventIndex, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_DemEventDtcs[0].DtcIndex, const uint16 *),
    "Invalid Dem DTC types");
#if defined(AOSAR_DEM_NVM_ENTRY_COUNT) || defined(DEM_HAS_IMMEDIATE)
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemDtcLayoutId, const uint32 *),
               "Invalid Dem entry layout ID");
#endif /* Ordered entries or first occurrence */
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
#ifdef DEM_HAS_COUNTER_SLOTS
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemNvMSlots[0].EventId, const uint16 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemNvMSlots[0].EventIndex,
                                 const uint16 *),
               "Invalid Dem storage slot types");
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#endif /* defined(AOSAR_NATIVE_DEM) */
/* Check the generated index domain in both the native and target ABI.
 * An enabled algorithm may have no classes. Index 65535 means no class. */
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemEvents[0].EventId, const uint16 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemEvents[0].ClassIndex,
                                 const uint16 *),
               "Invalid Dem adapter key types");
_Static_assert(((AOSAR_DEM_EVENT_COUNT) > 0u) &&
                   ((AOSAR_DEM_EVENT_COUNT) ==
                    (sizeof(Aosar_DemEvents) / sizeof(Aosar_DemEvents[0]))) &&
                   ((uint64)(AOSAR_DEM_EVENT_COUNT) <= 65535u) &&
                   ((uint64)(AOSAR_DEM_COUNTER_CLASS_COUNT) <= 65535u) &&
                   ((uint64)(AOSAR_DEM_TIME_CLASS_COUNT) <= 65535u),
               "Invalid Dem adapter counts");
/* The adapter and its callers may select the algorithm with #if. */
#if (AOSAR_DEM_COUNTER_BASED_SUPPORT) == STD_ON
_Static_assert((AOSAR_DEM_COUNTER_BASED_SUPPORT) == STD_ON,
               "Invalid Dem debounce support");
#elif (AOSAR_DEM_COUNTER_BASED_SUPPORT) == STD_OFF
_Static_assert(((AOSAR_DEM_COUNTER_BASED_SUPPORT) == STD_OFF) &&
                   ((AOSAR_DEM_COUNTER_CLASS_COUNT) == 0u),
               "Invalid Dem debounce support");
#else
#error "Invalid Dem debounce support"
#endif /* (AOSAR_DEM_COUNTER_BASED_SUPPORT) == STD_ON */
#if (AOSAR_DEM_TIME_BASED_SUPPORT) == STD_ON
_Static_assert((AOSAR_DEM_TIME_BASED_SUPPORT) == STD_ON,
               "Invalid Dem debounce support");
#elif (AOSAR_DEM_TIME_BASED_SUPPORT) == STD_OFF
_Static_assert(((AOSAR_DEM_TIME_BASED_SUPPORT) == STD_OFF) &&
                   ((AOSAR_DEM_TIME_CLASS_COUNT) == 0u),
               "Invalid Dem debounce support");
#else
#error "Invalid Dem debounce support"
#endif /* (AOSAR_DEM_TIME_BASED_SUPPORT) == STD_ON */
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
/* The sign checks in check_dem.c rely on the generated 16-bit limits
 * (ECUC_Dem_00618, ECUC_Dem_00636). The decrement may reach 32768. */
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].FailedThreshold,
                             const sint16 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].PassedThreshold,
                                 const sint16 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].IncrementStepSize,
                                 const uint16 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemCounterClasses[0].DecrementStepSize,
                                 const uint16 *),
               "Invalid Dem counter class types");
_Static_assert((AOSAR_DEM_COUNTER_CLASS_COUNT) ==
                   (sizeof(Aosar_DemCounterClasses) /
                    sizeof(Aosar_DemCounterClasses[0])),
               "Invalid Dem counter class count");
#else
_Static_assert((AOSAR_DEM_COUNTER_CLASS_COUNT) == 0u,
               "Invalid Dem counter class count");
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
/* The adapter stores both time thresholds in whole microseconds. */
_Static_assert(AOSAR_TYPE_IS(&Aosar_DemTimeClasses[0].FailedThresholdUs,
                             const uint32 *) &&
                   AOSAR_TYPE_IS(&Aosar_DemTimeClasses[0].PassedThresholdUs,
                                 const uint32 *),
               "Invalid Dem time class types");
_Static_assert((AOSAR_DEM_TIME_CLASS_COUNT) ==
                   (sizeof(Aosar_DemTimeClasses) /
                    sizeof(Aosar_DemTimeClasses[0])),
               "Invalid Dem time class count");
#else
_Static_assert((AOSAR_DEM_TIME_CLASS_COUNT) == 0u,
               "Invalid Dem time class count");
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
#endif /* defined(AOSAR_DEM_TABLES) */

#ifdef AOSAR_NATIVE_COMM
/* Check before ComM_User or ComM_Member could narrow a generated ID. */
#ifdef AOSAR_COMM_CHANNEL_COUNT
#define AOSAR_COMM_ROW Aosar_ComMChannels[0]
_Static_assert(
    AOSAR_TYPE_IS(&Aosar_ComMUsers[0], const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_ComMMembers[0], const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_ComMChannels[0].FirstMember, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_ComMChannels[0].MemberCount, const uint16 *) &&
        AOSAR_TYPE_IS(&Aosar_ComMChannels[0].FullNm, const boolean *),
    "Invalid ComM membership types");
#else
#define AOSAR_COMM_ROW Aosar_ComMChannel
_Static_assert(AOSAR_TYPE_IS(&Aosar_ComMChannel.Users[0], const uint16 *),
               "Invalid ComM user ID type");
#endif /* defined(AOSAR_COMM_CHANNEL_COUNT) */
_Static_assert(
    AOSAR_TYPE_IS(&AOSAR_COMM_ROW.Channel, const NetworkHandleType *) &&
        AOSAR_TYPE_IS(&AOSAR_COMM_ROW.MinFullTicks, const uint32 *) &&
        AOSAR_TYPE_IS(&AOSAR_COMM_ROW.LightTimeoutTicks, const uint32 *),
    "Invalid ComM handle or timing types");
#ifdef AOSAR_EXPECTED_COMM_DET
_Static_assert((COMM_DEV_ERROR_DETECT) == AOSAR_EXPECTED_COMM_DET,
               "Invalid COMM_DEV_ERROR_DETECT override in ComM_Cfg.h");
#if (COMM_DEV_ERROR_DETECT) != (AOSAR_EXPECTED_COMM_DET)
#error "Inconsistent COMM_DEV_ERROR_DETECT in ComM_Cfg.h"
#endif /* (COMM_DEV_ERROR_DETECT) != (AOSAR_EXPECTED_COMM_DET) */
#endif /* defined(AOSAR_EXPECTED_COMM_DET) */
#endif /* defined(AOSAR_NATIVE_COMM) */

#ifdef AOSAR_EXPECTED_COM_DET
_Static_assert((COM_DEV_ERROR_DETECT) == AOSAR_EXPECTED_COM_DET,
               "Invalid COM_DEV_ERROR_DETECT override in Com_Cfg.h");
#endif /* defined(AOSAR_EXPECTED_COM_DET) */

/* SWS_COMTYPE_00005, SWS_COMTYPE_00008, SWS_COMTYPE_00038,
 * SWS_COMTYPE_91001. Take addresses so generic selection retains
 * the qualifiers of each ECU type and structure member. */
_Static_assert(AOSAR_TYPE_IS(&((NetworkHandleType){ 0 }), uint8 *),
               "NetworkHandleType must match uint8");
_Static_assert(AOSAR_TYPE_IS(&((CbkHandleIdType){ 0 }), uint16 *),
               "CbkHandleIdType must match uint16");
_Static_assert(AOSAR_TYPE_IS(&((PduIdType){ 0 }), uint16 *),
               "PduIdType must match uint16");
_Static_assert(AOSAR_TYPE_IS(&((PduLengthType){ 0 }), uint32 *),
               "PduLengthType must match uint32");

/* SWS_Comtype_00004, SWS_COMTYPE_00011. Use the current compiler's
 * layout for positional C99 callers. An inserted member can consume
 * padding and shift SduLength without increasing the total size. */
typedef struct
{
    uint8 *SduDataPtr;       /**< First payload byte. */
    uint8 *MetaDataPtr;      /**< First metadata byte or NULL_PTR. */
    PduLengthType SduLength; /**< Payload bytes excluding metadata. */
} Aosar_PduLayoutType;

_Static_assert(AOSAR_TYPE_IS(&((PduInfoType){ 0 }).SduDataPtr, uint8 **) &&
                   AOSAR_TYPE_IS(&((PduInfoType){ 0 }).MetaDataPtr, uint8 **),
               "SduDataPtr and MetaDataPtr must match uint8 *");
_Static_assert(AOSAR_TYPE_IS(&((PduInfoType){ 0 }).SduLength, PduLengthType *),
               "SduLength must match PduLengthType");
_Static_assert(offsetof(PduInfoType, SduDataPtr) == 0u &&
                   offsetof(PduInfoType, MetaDataPtr) ==
                       offsetof(Aosar_PduLayoutType, MetaDataPtr) &&
                   offsetof(PduInfoType, SduLength) ==
                       offsetof(Aosar_PduLayoutType, SduLength) &&
                   sizeof((PduInfoType){ NULL_PTR, NULL_PTR, 1u }) ==
                       sizeof(Aosar_PduLayoutType) &&
                   _Alignof(PduInfoType) == _Alignof(Aosar_PduLayoutType),
               "PDU field layout");

/* SWS_COMTYPE_00012, SWS_COMTYPE_00027, SWS_COMTYPE_00031.
 * Check the codes independently of the ECU typedefs, even without TP
 * routes. Each unqualified type must also preserve its own code 2.
 * This catches boolean aliases without fixing the enum storage width. */
_Static_assert(!AOSAR_TYPE_IS(&((BufReq_ReturnType){ 0 }),
                              const BufReq_ReturnType *) &&
                   !AOSAR_TYPE_IS(&((BufReq_ReturnType){ 0 }),
                                  volatile BufReq_ReturnType *) &&
                   (uint32)(BufReq_ReturnType)BUFREQ_E_BUSY == 2u &&
                   (uint32)BUFREQ_OK == 0u && (uint32)BUFREQ_E_NOT_OK == 1u &&
                   (uint32)BUFREQ_E_BUSY == 2u && (uint32)BUFREQ_E_OVFL == 3u,
               "Transport buffer results");
_Static_assert(
    !AOSAR_TYPE_IS(&((TPParameterType){ 0 }), const TPParameterType *) &&
        !AOSAR_TYPE_IS(&((TPParameterType){ 0 }), volatile TPParameterType *) &&
        (uint32)(TPParameterType)TP_BC == 2u && (uint32)TP_STMIN == 0u &&
        (uint32)TP_BS == 1u && (uint32)TP_BC == 2u,
    "Transport parameter selectors");
_Static_assert(!AOSAR_TYPE_IS(&((TpDataStateType){ 0 }),
                              const TpDataStateType *) &&
                   !AOSAR_TYPE_IS(&((TpDataStateType){ 0 }),
                                  volatile TpDataStateType *) &&
                   (uint32)(TpDataStateType)TP_CONFPENDING == 2u &&
                   (uint32)TP_DATACONF == 0u && (uint32)TP_DATARETRY == 1u &&
                   (uint32)TP_CONFPENDING == 2u,
               "Transport data states");

/* SWS_COMTYPE_00037. Retry requests use the ECU compiler's enum layout. */
typedef struct
{
    TpDataStateType TpDataState; /**< Disposition of previously copied data. */
    PduLengthType TxTpDataCnt;   /**< Bytes to rewind for TP_DATARETRY. */
} Aosar_RetryLayoutType;

_Static_assert(AOSAR_TYPE_IS(&((RetryInfoType){ 0 }).TpDataState,
                             TpDataStateType *) &&
                   AOSAR_TYPE_IS(&((RetryInfoType){ 0 }).TxTpDataCnt,
                                 PduLengthType *),
               "Transport retry field types");
_Static_assert(offsetof(RetryInfoType, TpDataState) == 0u &&
                   offsetof(RetryInfoType, TxTpDataCnt) ==
                       offsetof(Aosar_RetryLayoutType, TxTpDataCnt) &&
                   sizeof((RetryInfoType){ TP_DATARETRY, 1u }) ==
                       sizeof(Aosar_RetryLayoutType) &&
                   _Alignof(RetryInfoType) == _Alignof(Aosar_RetryLayoutType),
               "Transport retry field layout");

/* Both routers have the same NORMAL count for each direction.
 * Check the table guards and the C extents on the target as well as
 * the host. Only a zero extent permits the corresponding map to vanish. */
#if ((LSDUR_RX_ROUTE_COUNT) != (PDUR_RX_ROUTE_COUNT)) || \
    ((LSDUR_TX_ROUTE_COUNT) != (PDUR_TX_ROUTE_COUNT))
#error "Inconsistent NORMAL route counts"
#endif /* NORMAL route pairs */
_Static_assert(((LSDUR_RX_ROUTE_COUNT) == (PDUR_RX_ROUTE_COUNT)) &&
                   ((LSDUR_TX_ROUTE_COUNT) == (PDUR_TX_ROUTE_COUNT)),
               "Inconsistent NORMAL route counts");
#if (LSDUR_RX_ROUTE_COUNT) > 0u
_Static_assert(((LSDUR_RX_ROUTE_COUNT) > 0u) &&
                   ((uint64)(LSDUR_RX_ROUTE_COUNT) <= 65536u),
               "Invalid NORMAL Rx count");
#else
_Static_assert((LSDUR_RX_ROUTE_COUNT) == 0u, "Invalid NORMAL Rx count");
#endif /* (LSDUR_RX_ROUTE_COUNT) > 0u */
#if (LSDUR_TX_ROUTE_COUNT) > 0u
_Static_assert(((LSDUR_TX_ROUTE_COUNT) > 0u) &&
                   ((uint64)(LSDUR_TX_ROUTE_COUNT) <= 65536u),
               "Invalid NORMAL Tx count");
#else
_Static_assert((LSDUR_TX_ROUTE_COUNT) == 0u, "Invalid NORMAL Tx count");
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */

/* Frame routes also carry reverse FC on a one-way connection.
 * @see SWS_CanTp_00147 */
#if !defined(AOSAR_CANTP_TABLES)
#if ((LSDUR_TP_RX_ROUTE_COUNT) != 0) || ((LSDUR_TP_TX_ROUTE_COUNT) != 0)
#error "Transport frame routes require CanTp configuration"
#endif /* Nonzero transport frame count */
_Static_assert(((LSDUR_TP_RX_ROUTE_COUNT) == 0) &&
                   ((LSDUR_TP_TX_ROUTE_COUNT) == 0),
               "Transport frame routes require CanTp configuration");
#else
/* CanIf addresses the entire LSduR input or confirmation table with
 * one PduIdType. Reserve IF and NM handles before counting TP slots.
 * @see SWS_CanTp_00147, ECUC_CanTp_00258, ECUC_CanTp_00273,
 *      ECUC_CanTp_00286, ECUC_CanTp_00287 */
_Static_assert((uint64)(LSDUR_NM_ROUTE_COUNT) <= 65536u &&
                   (uint64)(LSDUR_RX_ROUTE_COUNT) <=
                       (65536u - (LSDUR_NM_ROUTE_COUNT)) &&
                   (uint64)(LSDUR_TP_RX_ROUTE_COUNT) <=
                       (65536u - (LSDUR_NM_ROUTE_COUNT) -
                        (LSDUR_RX_ROUTE_COUNT)),
               "LSduR inputs exceed the CanIf handle range");
_Static_assert((uint64)(LSDUR_NM_ROUTE_COUNT) <= 65536u &&
                   (uint64)(LSDUR_TX_ROUTE_COUNT) <=
                       (65536u - (LSDUR_NM_ROUTE_COUNT)) &&
                   (uint64)(LSDUR_TP_TX_ROUTE_COUNT) <=
                       (65536u - (LSDUR_NM_ROUTE_COUNT) -
                        (LSDUR_TX_ROUTE_COUNT)),
               "LSduR confirmations exceed the CanIf handle range");
#endif /* !defined(AOSAR_CANTP_TABLES) */

/* Check the selected compiler's complete topology. Reverse FC and NM
 * occupy CanIf slots independently of the number of Com senders.
 * @see SWS_CanTp_00147, SWS_CanTp_00076, SWS_CanTp_00078 */
_Static_assert(((PDUR_TP_RX_ROUTE_COUNT) == (COM_RX_TP_COUNT)) &&
                   (((uint64)(PDUR_RX_ROUTE_COUNT) + (COM_RX_TP_COUNT)) ==
                    (COM_RX_IPDU_COUNT)) &&
                   (((uint64)(LSDUR_RX_ROUTE_COUNT) + (LSDUR_NM_ROUTE_COUNT) +
                     (LSDUR_TP_RX_ROUTE_COUNT)) == (CANIF_RX_PDU_COUNT)),
               "Incomplete Rx routes");
_Static_assert(((PDUR_TP_TX_ROUTE_COUNT) == (COM_TX_TP_COUNT)) &&
                   (((uint64)(PDUR_TX_ROUTE_COUNT) + (COM_TX_TP_COUNT)) ==
                    (COM_TX_IPDU_COUNT)) &&
                   (((uint64)(LSDUR_TX_ROUTE_COUNT) + (LSDUR_NM_ROUTE_COUNT) +
                     (LSDUR_TP_TX_ROUTE_COUNT)) == (CANIF_TX_PDU_COUNT)),
               "Incomplete Tx routes");

/* Both ends of a NORMAL path agree on no items or one CAN_ID_32.
 * Buffered TP uses its own SDU address binding.
 * SWS_PduR_00828, CP_SWS_LSduR_00009. */
#if ((PDUR_META_DATA_SUPPORT) != (COM_META_DATA_SUPPORT)) || \
    ((LSDUR_META_DATA_SUPPORT) != (COM_META_DATA_SUPPORT)) || \
    ((CANIF_META_DATA_SUPPORT) != (COM_META_DATA_SUPPORT))
#error "Inconsistent metadata switches"
#endif /* Host metadata profile */
_Static_assert(((PDUR_META_DATA_SUPPORT) == (COM_META_DATA_SUPPORT)) &&
                   ((LSDUR_META_DATA_SUPPORT) == (COM_META_DATA_SUPPORT)) &&
                   ((CANIF_META_DATA_SUPPORT) == (COM_META_DATA_SUPPORT)),
               "Inconsistent metadata switches");

/* NORMAL singlecast on this host binds both sides of PduR, LSduR and the
 * single HTH together. Compare preprocessor and C values in cross builds. */
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
#define HOST_PULL_SUPPORT STD_ON
/* CanIf needs the LSduR pull callback (SWS_CANIF_00885). This host
 * provides it only for NORMAL transmission. TP and NM write directly. */
_Static_assert(((CANIF_TX_PDU_COUNT) == 0u) || ((LSDUR_TX_ROUTE_COUNT) > 0u),
               "TriggerTransmit requires a NORMAL Tx route");
#elif (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_OFF
#define HOST_PULL_SUPPORT STD_OFF
#else
#error "Invalid CanIfTriggerTransmitSupport"
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
#if ((CAN_TRIGGER_TRANSMIT_ENABLE) != HOST_PULL_SUPPORT) || \
    ((LSDUR_TRIGGER_TRANSMIT_SUPPORT) != HOST_PULL_SUPPORT) || \
    ((PDUR_TRIGGER_TRANSMIT_SUPPORT) != HOST_PULL_SUPPORT) || \
    ((COM_TRIGGER_TRANSMIT_SUPPORT) != HOST_PULL_SUPPORT)
#error "Inconsistent pull support"
#endif /* Host pull bindings */
_Static_assert(((CANIF_TRIGGER_TRANSMIT_SUPPORT) == HOST_PULL_SUPPORT) &&
                   ((CAN_TRIGGER_TRANSMIT_ENABLE) == HOST_PULL_SUPPORT) &&
                   ((LSDUR_TRIGGER_TRANSMIT_SUPPORT) == HOST_PULL_SUPPORT) &&
                   ((PDUR_TRIGGER_TRANSMIT_SUPPORT) == HOST_PULL_SUPPORT) &&
                   ((COM_TRIGGER_TRANSMIT_SUPPORT) == HOST_PULL_SUPPORT),
               "Inconsistent pull support");

/* SWS_PduR_CONSTR_00842, SWS_LSduR_CONSTR_00001 (draft). */
_Static_assert(((COM_TX_PARTITION) == (PDUR_TX_PARTITION)) &&
                   ((PDUR_TX_PARTITION) == (LSDUR_TX_PARTITION)) &&
                   ((LSDUR_TX_PARTITION) == (CANIF_TX_PARTITION)),
               "Cross-partition transmission is unsupported");
