/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file events.h
 * @brief Adapter fields read by the Com configuration checker.
 */

#ifndef AOSAR_TEST_EVENTS_H
#define AOSAR_TEST_EVENTS_H

#include "Std_Types.h"

/* Six Com IDs and an unrelated SWC event. Class indices start at zero
 * separately for each algorithm. An enabled algorithm may have no rows. */
#define AOSAR_DEM_EVENT_COUNT           7u
#define AOSAR_DEM_COUNTER_BASED_SUPPORT STD_ON
#define AOSAR_DEM_TIME_BASED_SUPPORT    STD_ON
#define AOSAR_DEM_COUNTER_CLASS_COUNT   2u
#define AOSAR_DEM_TIME_CLASS_COUNT      1u

typedef struct
{
    uint16 EventId;    /**< Sparse, ascending key, never zero. */
    uint16 ClassIndex; /**< Index within Algorithm, 65535 for internal. */
    enum
    {
        AOSAR_DEM_KIND_BSW,
        AOSAR_DEM_KIND_SWC
    } EventKind; /**< Only BSW events can receive Com reports. */
    enum
    {
        AOSAR_DEM_STANDARD_REPORTING,
        AOSAR_DEM_WITH_MONITOR_DATA
    } ReportingType; /**< Com supplies no monitor data. */
    enum
    {
        AOSAR_DEM_COUNTER_BASED,
        AOSAR_DEM_TIME_BASED,
        AOSAR_DEM_MONITOR_INTERNAL
    } Algorithm; /**< Internal debouncing has no class table. */
} Aosar_DemEventConfigType;

typedef enum
{
    AOSAR_DEM_FREEZE, /**< Preserve debounce progress when suspended. */
    AOSAR_DEM_RESET   /**< Discard progress when suspended. */
} Aosar_DemBehaviorType;

typedef struct
{
    Aosar_DemBehaviorType Behavior; /**< Action on suspension. */
    sint16 FailedThreshold;         /**< Positive counter limit. */
    sint16 PassedThreshold;         /**< Negative counter limit. */
    uint16 IncrementStepSize;       /**< PREFAILED step, 1..32767. */
    uint16 DecrementStepSize;       /**< PREPASSED step, 1..32768. */
#ifdef AOSAR_NATIVE_DEM
    boolean JumpUp;       /**< Apply JumpUpValue before incrementing. */
    sint16 JumpUpValue;   /**< Lower bound before incrementing. */
    boolean JumpDown;     /**< Apply JumpDownValue before decrementing. */
    sint16 JumpDownValue; /**< Upper bound before decrementing. */
    boolean Storage;      /**< Include this class in the configured block. */
#ifdef AOSAR_DEM_COUNTER_FDC
    sint16 FdcThreshold; /**< Raw counter threshold for early storage. */
#endif                   /* defined(AOSAR_DEM_COUNTER_FDC) */
#endif                   /* defined(AOSAR_NATIVE_DEM) */
} Aosar_DemCounterClassType;

typedef struct
{
    Aosar_DemBehaviorType Behavior; /**< Action on suspension. */
    uint32 FailedThresholdUs;       /**< Failure delay, 1 ms to 3600 s. */
    uint32 PassedThresholdUs;       /**< Recovery delay, 1 ms to 3600 s. */
#ifdef AOSAR_DEM_TIME_FDC
    uint32 FdcThresholdUs; /**< Time to trigger before qualification. */
#endif                     /* defined(AOSAR_DEM_TIME_FDC) */
} Aosar_DemTimeClassType;

extern const Aosar_DemEventConfigType Aosar_DemEvents[AOSAR_DEM_EVENT_COUNT];
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
extern const Aosar_DemCounterClassType
    Aosar_DemCounterClasses[AOSAR_DEM_COUNTER_CLASS_COUNT];
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
extern const Aosar_DemTimeClassType
    Aosar_DemTimeClasses[AOSAR_DEM_TIME_CLASS_COUNT];
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */

#endif /* AOSAR_TEST_EVENTS_H */
