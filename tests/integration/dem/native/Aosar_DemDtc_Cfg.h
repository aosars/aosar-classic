/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_DemDtc_Cfg.h
 * @brief Subset of generated DTC fields consumed by the status profile.
 */

#ifndef AOSAR_DEMDTC_CFG_H
#define AOSAR_DEMDTC_CFG_H

#include "Std_Types.h"
#ifdef AOSAR_NATIVE_DEM_NVM
#include "Aosar_DemNvM_Cfg.h"
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
extern const uint16 Aosar_DemPrestoreEvents[AOSAR_DEM_PRESTORE_EVENT_COUNT];
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */

#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
extern const uint16 Aosar_DemPrestoreNvMEvents[AOSAR_DEM_PRESTORE_NVM_COUNT];
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */

#define AOSAR_DEM_DTC_MEMORY_COUNT    2u
#define AOSAR_DEM_DTC_ATTRIBUTE_COUNT 2u
#define AOSAR_DEM_DTC_COUNT           5u
#define AOSAR_DEM_EVENT_DTC_COUNT     5u
#define AOSAR_DEM_COMBINE_ON_STORAGE  STD_ON
#define AOSAR_DEM_DTC_TRANSLATION     1u

typedef enum
{
    AOSAR_DEM_DISPLACEMENT_NONE,    /**< Keep every resident. */
    AOSAR_DEM_DISPLACEMENT_FULL,    /**< Prefer passive victims. */
    AOSAR_DEM_DISPLACEMENT_PRIO_OCC /**< Ignore active status. */
} Aosar_DemDisplacementType;

typedef enum
{
    AOSAR_DEM_TRIGGER_ON_CONFIRMED,     /**< First confirmed trip. */
    AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD, /**< First FDC crossing. */
    AOSAR_DEM_TRIGGER_ON_TEST_FAILED    /**< First failed monitor result. */
} Aosar_DemStorageTriggerType;

#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
typedef struct
{
    uint16 DtcIndex;    /**< Owning memory-specific DTC. */
    uint8 RecordNumber; /**< Non-OBD number in INDEX order. */
    uint8 Trigger;      /**< One UDS edge, FDC (16) or each failure (32). */
    boolean Update;     /**< Replace the record on every trigger. */
} Aosar_DemFreezeRecordType;
extern const Aosar_DemFreezeRecordType
    Aosar_DemFreezeRecords[AOSAR_DEM_FREEZE_RECORD_COUNT];
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
typedef uint8 Test_DemLimitType;
extern const Test_DemLimitType Aosar_DemFreezeLimits[AOSAR_DEM_DTC_COUNT];
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
typedef enum
{
    AOSAR_DEM_FF_RECNUM_CALCULATED, /**< Number entries in capture order. */
    AOSAR_DEM_FF_RECNUM_CONFIGURED  /**< Dedicated record numbers. */
} Aosar_DemNumerationType;

typedef struct
{
    uint16 DtcIndex; /**< Owner in the DTC table. */
    uint16 DataId;   /**< DID in reference order. */
    uint16 Offset;   /**< First byte in the packed frame array. */
    uint8 Size;      /**< Width of this reader's output. */
} Aosar_DemFreezeElementType;
extern const Aosar_DemFreezeElementType
    Aosar_DemFreezeElements[AOSAR_DEM_FREEZE_ELEMENT_COUNT];
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */

#ifdef AOSAR_DEM_OCCURRENCE
typedef enum
{
    AOSAR_DEM_PROCESS_OCCCTR_CDTC, /**< Require confirmation on a TF edge. */
    AOSAR_DEM_PROCESS_OCCCTR_TF    /**< Accept every TF edge. */
} Aosar_DemOccurrenceType;
#endif /* defined(AOSAR_DEM_OCCURRENCE) */

typedef struct
{
    boolean UserDefined; /**< FALSE for primary. */
    uint8 Identifier;    /**< User memory ID. */
    uint8 Capacity;      /**< Configured maximum entries. */
    uint8 StatusMask;    /**< Status bits visible to diagnostic clients. */
    Aosar_DemDisplacementType Displacement; /**< Full-memory policy. */
    Aosar_DemStorageTriggerType Trigger;    /**< First-occurrence condition. */
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    Aosar_DemNumerationType Numeration; /**< Freeze frame numbering. */
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#ifdef AOSAR_DEM_OCCURRENCE
    Aosar_DemOccurrenceType Occurrence; /**< Resident counter policy. */
#endif                                  /* defined(AOSAR_DEM_OCCURRENCE) */
} Aosar_DemMemoryType;

#ifdef AOSAR_DEM_SIGNIFICANCE
typedef enum
{
    AOSAR_DEM_SIGNIFICANCE_UNSPECIFIED,       /**< No classification. */
    AOSAR_DEM_EVENT_SIGNIFICANCE_FAULT,       /**< ECU fault. */
    AOSAR_DEM_EVENT_SIGNIFICANCE_OCCURRENCE   /**< Additional information. */
} Aosar_DemSignificanceType;
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */

typedef struct
{
    uint8 MemoryIndex; /**< Storage destination row. */
    uint8 Priority;    /**< One is highest. */
#ifdef AOSAR_DEM_SIGNIFICANCE
    Aosar_DemSignificanceType Significance; /**< Static classification. */
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
} Aosar_DemDtcAttributesType;

typedef struct
{
    uint32 Value;           /**< Three-byte UDS code. */
    uint16 AttributesIndex; /**< Index of the attributes row. */
} Aosar_DemDtcType;

typedef struct
{
    uint16 EventId;    /**< Sparse key. */
    uint16 EventIndex; /**< Event row. */
    uint16 DtcIndex;   /**< DTC row. */
} Aosar_DemEventDtcType;

extern const Aosar_DemMemoryType Aosar_DemMemories[AOSAR_DEM_DTC_MEMORY_COUNT];
extern const Aosar_DemDtcAttributesType
    Aosar_DemDtcAttributes[AOSAR_DEM_DTC_ATTRIBUTE_COUNT];
extern const Aosar_DemDtcType Aosar_DemDtcs[AOSAR_DEM_DTC_COUNT];
extern const Aosar_DemEventDtcType
    Aosar_DemEventDtcs[AOSAR_DEM_EVENT_DTC_COUNT];

#if defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT) || defined(AOSAR_DEM_NVM_ENTRY_COUNT)
extern const uint32 Aosar_DemDtcLayoutId;
#endif /* First occurrence or ordered entries */
#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT
#define AOSAR_DEM_DTC_IMMEDIATE_COUNT 2u
extern const uint16 Aosar_DemImmediateDtcs[AOSAR_DEM_DTC_IMMEDIATE_COUNT];
#endif /* defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT) */
#ifdef AOSAR_DEM_NVM_AGING_COUNT
#define AOSAR_DEM_DTC_AGING_COUNT   3u
#define AOSAR_DEM_AGING_TESTED      TRUE
#define AOSAR_DEM_AGING_NOT_FAILED  TRUE
#define AOSAR_DEM_AGING_CLEAR_TFSLC TRUE
typedef struct
{
    uint16 DtcIndex;  /**< Memory-specific DTC row. */
    uint8 CycleIndex; /**< Aging cycle, independent of event cycle. */
    uint8 Threshold;  /**< Eligible cycles until removal. */
} Aosar_DemAgingType;
extern const uint32 Aosar_DemAgingLayoutId;
extern const Aosar_DemAgingType Aosar_DemAgingDtcs[AOSAR_DEM_DTC_AGING_COUNT];
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */

#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
typedef struct
{
    uint16 First;   /**< First extended element row, including internal data. */
    uint16 Offset;  /**< First stored byte, excluding internal data. */
    uint8 Trigger;  /**< Single edge for the whole record. */
    boolean Update; /**< Replace an existing sample on a new trigger. */
} Aosar_DemExternalRecordType;
extern const Aosar_DemExternalRecordType
    Aosar_DemExternalRecords[AOSAR_DEM_EXTERNAL_RECORD_COUNT];
extern const uint8 Aosar_DemExternalSizes[AOSAR_DEM_EXTERNAL_READER_COUNT];
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */

#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
typedef struct
{
    uint16 DtcIndex; /**< DTC with an associated identification element. */
    uint16 Value;    /**< Static identifier shared by its mapped events. */
} Aosar_DemAssociatedIdType;
extern const Aosar_DemAssociatedIdType
    Aosar_DemAssociatedIds[AOSAR_DEM_ASSOCIATED_ID_COUNT];
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */

#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
typedef struct
{
    uint16 DtcIndex;    /**< Memory-specific DTC row. */
    uint8 RecordNumber; /**< Event API record number. */
    uint8 Element;      /**< Element selector in reference order. */
} Aosar_DemExtendedElementType;
extern const Aosar_DemExtendedElementType
    Aosar_DemExtendedElements[AOSAR_DEM_EXTENDED_ELEMENT_COUNT];
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */

#endif /* AOSAR_DEMDTC_CFG_H */
