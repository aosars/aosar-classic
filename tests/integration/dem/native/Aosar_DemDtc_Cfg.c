/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_DemDtc_Cfg.c
 * @brief Select a repeated value by memory, independently of event IDs.
 */

#include "Aosar_DemDtc_Cfg.h"

#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
const uint16 Aosar_DemPrestoreEvents[AOSAR_DEM_PRESTORE_EVENT_COUNT] = {
    1u, 2u, 65535u
};
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
const uint16 Aosar_DemPrestoreNvMEvents[AOSAR_DEM_PRESTORE_NVM_COUNT] = {
#if (AOSAR_DEM_PRESTORE_NVM_COUNT) == 3u
    1u, 2u, 65535u
#else
    1u, 65535u
#endif /* All three events or a subset */
};
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */

#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
const Aosar_DemFreezeRecordType
    Aosar_DemFreezeRecords[AOSAR_DEM_FREEZE_RECORD_COUNT] = {
#ifdef TEST_FRAME_POLICIES
#ifdef TEST_FRAME_THRESHOLD
        { 0u, 1u, 16u, TRUE },
#else
        { 0u, 1u, 32u, TRUE },
#endif /* defined(TEST_FRAME_THRESHOLD) */
        { 1u, 0x10u, 1u, FALSE },  { 1u, 0x11u, 1u, TRUE },
        { 1u, 0x20u, 2u, FALSE },  { 1u, 0x21u, 2u, TRUE },
        { 1u, 0x30u, 4u, FALSE },  { 1u, 0x31u, 4u, TRUE },
        { 1u, 0x40u, 8u, FALSE },  { 1u, 0x41u, 8u, TRUE },
        { 1u, 0x50u, 32u, FALSE }, { 1u, 0x51u, 32u, TRUE },
#ifdef TEST_FRAME_THRESHOLD
        { 1u, 0x60u, 16u, FALSE }, { 1u, 0x61u, 16u, TRUE },
#endif /* defined(TEST_FRAME_THRESHOLD) */
#else
        { 0u, 0xfeu, 1u, FALSE }, { 1u, 0x80u, 8u, TRUE },
        { 1u, 1u, 1u, FALSE },    { 1u, 0x37u, 1u, TRUE },
        { 1u, 0x7fu, 2u, TRUE },  { 1u, 6u, 4u, FALSE },
#endif /* defined(TEST_FRAME_POLICIES) */
#ifdef TEST_FRAME_THRESHOLD
        { 3u, 1u, 16u, TRUE }
#elif !defined(AOSAR_DEM_FREEZE_MULTIPLE)
        { 3u, 1u, 1u, TRUE }
#endif /* Configured user record */
    };
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
const Test_DemLimitType Aosar_DemFreezeLimits[AOSAR_DEM_DTC_COUNT] = { 0u, 0u,
                                                                       0u, 2u,
                                                                       0u };
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
const Aosar_DemFreezeElementType
    Aosar_DemFreezeElements[AOSAR_DEM_FREEZE_ELEMENT_COUNT] = {
        { 0u, 0u, 0u, 1u },
        { 1u, 0xf1a1u, 1u, 1u },
        { 1u, 0xf1a1u, 2u, 2u },
        { 1u, 0x123u, 4u, 1u },
#ifdef TEST_FRAME_POLICIES
        { 3u, 0xf1a1u, AOSAR_DEM_FREEZE_BYTES - 1u, 1u }
#else
        { 3u, 0xf1a1u, 21u, 1u }
#endif /* defined(TEST_FRAME_POLICIES) */
    };
#elif defined(AOSAR_DEM_FREEZE_MULTIPLE)
const Test_DemLimitType Aosar_DemFreezeLimits[AOSAR_DEM_DTC_COUNT] = { 2u, 3u,
                                                                       0u, 255u,
                                                                       0u };
const Aosar_DemFreezeElementType
    Aosar_DemFreezeElements[AOSAR_DEM_FREEZE_ELEMENT_COUNT] = {
        { 0u, 0u, 0u, 1u },
        { 1u, 0xf1a1u, 2u, 1u },
        { 1u, 0xf1a1u, 3u, 2u },
        { 1u, 0x123u, 5u, 1u },
        { 3u, 0xf1a1u, 14u, 1u }
    };
#else
const Aosar_DemFreezeElementType
    Aosar_DemFreezeElements[AOSAR_DEM_FREEZE_ELEMENT_COUNT] = {
        { 0u, 0u, 0u, 1u },
        { 1u, 0xf1a1u, 1u, 1u },
        { 1u, 0xf1a1u, 2u, 2u },
        { 1u, 0x123u, 4u, 1u },
        { 3u, 0xf1a1u, 5u, 1u }
    };
#endif /* Configured or calculated numbering */
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */

const Aosar_DemMemoryType Aosar_DemMemories[AOSAR_DEM_DTC_MEMORY_COUNT] = {
    { FALSE, 0u, 16u, 0xffu, AOSAR_DEM_DISPLACEMENT_FULL,
      AOSAR_DEM_TRIGGER_ON_TEST_FAILED },
    { TRUE, 7u, 8u, 0x0fu, AOSAR_DEM_DISPLACEMENT_NONE,
      AOSAR_DEM_TRIGGER_ON_CONFIRMED }
};
#ifdef AOSAR_DEM_SIGNIFICANCE
const Aosar_DemDtcAttributesType
    Aosar_DemDtcAttributes[AOSAR_DEM_DTC_ATTRIBUTE_COUNT] = {
        { 0u, 255u, AOSAR_DEM_EVENT_SIGNIFICANCE_FAULT },
        { 1u, 255u, AOSAR_DEM_EVENT_SIGNIFICANCE_OCCURRENCE },
        { 0u, 1u, AOSAR_DEM_SIGNIFICANCE_UNSPECIFIED }
    };
#else
const Aosar_DemDtcAttributesType
    Aosar_DemDtcAttributes[AOSAR_DEM_DTC_ATTRIBUTE_COUNT] = { { 0u, 1u },
                                                              { 1u, 255u } };
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
const Aosar_DemDtcType Aosar_DemDtcs[AOSAR_DEM_DTC_COUNT] = { { 0x100u, 0u },
                                                              { 0x123456u, 0u },
                                                              { 0xfffffeu, 0u },
                                                              { 0x123456u, 1u },
                                                              { 0x123457u,
                                                                1u } };
const Aosar_DemEventDtcType Aosar_DemEventDtcs[AOSAR_DEM_EVENT_DTC_COUNT] = {
    { 1u, 0u, 1u },
    { 2u, 1u, 1u },
    { 11u, 2u, 0u },
    { 13u, 3u, 2u },
    { 65535u, 6u, 3u }
};

#if defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) || defined(AOSAR_DEM_NVM_ENTRY_COUNT)
const uint32 Aosar_DemDtcLayoutId = 0x12345678u;
#endif /* First occurrence or ordered entries */
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
const uint16 Aosar_DemImmediateDtcs[AOSAR_DEM_DTC_IMMEDIATE_COUNT] = { 1u, 3u };
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */

#ifdef AOSAR_DEM_DTC_AGING_COUNT
const uint32 Aosar_DemAgingLayoutId = 0x12345678u;
const Aosar_DemAgingType Aosar_DemAgingDtcs[AOSAR_DEM_DTC_AGING_COUNT] = {
    { 0u, 0u, 2u }, { 1u, 0u, 2u }, { 3u, 2u, 1u }
};
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */

#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
/* Paired NO/YES records for FDC, TF, PDTC, CDTC and PASSED. */
const uint8 Aosar_DemExternalSizes[AOSAR_DEM_EXTERNAL_READER_COUNT] = { 1u,
                                                                        2u };
const Aosar_DemExternalRecordType
    Aosar_DemExternalRecords[AOSAR_DEM_EXTERNAL_RECORD_COUNT] = {
        { 0u, 0u, 16u, FALSE },  { 1u, 1u, 16u, FALSE },
        { 2u, 2u, 16u, TRUE },   { 3u, 3u, 1u, FALSE },
        { 7u, 6u, 1u, TRUE },    { 8u, 7u, 4u, FALSE },
        { 9u, 8u, 4u, TRUE },    { 10u, 9u, 8u, FALSE },
        { 11u, 10u, 8u, TRUE },  { 12u, 11u, 64u, FALSE },
        { 13u, 12u, 64u, TRUE }, { 15u, 13u, 16u, TRUE },
        { 16u, 14u, 1u, TRUE }
    };
const Aosar_DemExtendedElementType
    Aosar_DemExtendedElements[AOSAR_DEM_EXTENDED_ELEMENT_COUNT] = {
        { 0u, 1u, 6u },  { 1u, 1u, 6u }, { 1u, 2u, 6u }, { 1u, 3u, 4u },
        { 1u, 3u, 7u },
#ifdef AOSAR_DEM_OCCURRENCE
        { 1u, 3u, 5u },
#else
        { 1u, 3u, 3u },
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
        { 1u, 3u, 6u },  { 1u, 4u, 6u }, { 1u, 5u, 6u }, { 1u, 6u, 6u },
        { 1u, 7u, 6u },  { 1u, 8u, 6u }, { 1u, 9u, 6u }, { 1u, 10u, 6u },
        { 1u, 11u, 4u }, { 3u, 1u, 6u }, { 3u, 2u, 6u }
    };
#elif defined(AOSAR_DEM_OCCURRENCE)
const Aosar_DemExtendedElementType
    Aosar_DemExtendedElements[AOSAR_DEM_EXTENDED_ELEMENT_COUNT] = {
        { 0u, 1u, 5u }, { 1u, 1u, 5u }, { 2u, 1u, 5u }, { 3u, 1u, 5u }
    };
#elif defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT)
const Aosar_DemExtendedElementType
    Aosar_DemExtendedElements[AOSAR_DEM_EXTENDED_ELEMENT_COUNT] = {
        { 0u, 0x01u, 1u }, { 0u, 0x01u, 2u }, { 1u, 0x02u, 3u },
        { 1u, 0x02u, 4u }, { 1u, 0x02u, 2u }, { 1u, 0x02u, 1u },
        { 2u, 0xefu, 4u }, { 3u, 0x02u, 3u }, { 3u, 0x02u, 2u }
    };
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
