/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_status.c
 * @brief Verify cycle, UDS and storage boundaries through the public host APIs.
 */

#include "Dem.h"
#include "Dem_Dcm.h"
#include "Aosar_Dem.h"
#include <Aosar_DemDtc_Cfg.h>
#include "Aosar_DemNvM.h"
#include <Aosar_DemNvM_Cfg.h>
#include <Dem_Cfg.h>
#if defined(AOSAR_DEM_MONITOR_FDC_COUNT) || defined(AOSAR_DEM_INIT_MONITOR_COUNT)
#include <Dem_Externals.h>
#endif /* Monitor callbacks */
#include "Aosar_HostCan.h"
#include "BswM_CanSM.h"
#include "Can.h"
#include "CanIf.h"
#include "CanSM.h"
#include "Com.h"
#include <Com_Cfg.h>
#include "ComM.h"
#include "Det.h"
#include "LSduR.h"
#include "NvM.h"
#include "PduR.h"
#include "SchM_CanSM.h"
#include "SchM_Com.h"
#include "SchM_Dem.h"
#include "SchM_NvM.h"
#include "Std_Types.h"
#include "host_det.h"
#include "status_crc.h"
#include "unity.h"

#include <string.h>

#define PRIMARY 0x0001u
#define SERVICE 0x0107u
#define VOLTAGE 0x123456u
#if (AOSAR_DEM_DTC_COUNT) == 65535u
#define UNMAPPED 0x123455u
#else
#define UNMAPPED 0x123457u
#endif /* Sparse table ends with a mapped DTC */
#define CYCLES  (14u + (4u * AOSAR_DEM_NVM_COUNT))
#define HISTORY (CYCLES + 6u)
#define FIRST   (HISTORY + 35u)

/* This status fixture expands the counter-only ECU before compilation. */
#ifdef AOSAR_DEM_NVM_FDC_BASE
#define STATUS_BYTES 128u
#elif defined(AOSAR_DEM_NVM_AGING_COUNT) || \
    defined(AOSAR_DEM_NVM_INDICATOR_COUNT)
#define STATUS_BYTES 112u
#else
#define STATUS_BYTES 80u
#endif /* Status fixture block size */
#if (AOSAR_DEM_NVM_BYTES) != STATUS_BYTES
#error "Unexpected Dem status fixture size"
#endif /* (AOSAR_DEM_NVM_BYTES) != STATUS_BYTES */

static uint8 block[STATUS_BYTES];
static uint8 attempted[sizeof(block)];
static unsigned writes;
/* One-based write attempt to reject, or zero for no selective failure. */
static unsigned rejectWrite;
static boolean fail;
static boolean failRead;

Std_ReturnType Aosar_DemNvM_ReadBlock(uint16 id, uint8 *data, uint16 length)
{
    if (failRead || (id != 42u) || (length != sizeof(block)) ||
        (data == NULL_PTR)) {
        return E_NOT_OK;
    }
    (void)memcpy(data, block, sizeof(block));
    return E_OK;
}

Std_ReturnType Aosar_DemNvM_WriteBlock(uint16 id, const uint8 *data,
                                       uint16 length)
{
    if ((id != 42u) || (length != sizeof(block)) || (data == NULL_PTR)) {
        return E_NOT_OK;
    }
    ++writes;
    (void)memcpy(attempted, data, sizeof(block));
    if (fail || (writes == rejectWrite)) {
        return E_NOT_OK;
    }
    (void)memcpy(block, data, sizeof(block));
    return E_OK;
}

void BswM_CanSM_CurrentState(NetworkHandleType Network,
                             CanSM_BswMCurrentStateType CurrentState)
{
    (void)Network;
    (void)CurrentState;
}

void ComM_CanSM_ModeIndication(NetworkHandleType Channel, ComM_ModeType ComMode)
{
    (void)Channel;
    (void)ComMode;
}

void setUp(void)
{
    (void)memset(block, 0, sizeof(block));
    failRead = FALSE;
    fail = FALSE;
    writes = 0u;
    rejectWrite = 0u;
    NvM_Init(NULL_PTR);
    Dem_PreInit();
}

void tearDown(void)
{
}

static void boot(void)
{
    Dem_PreInit();
    Dem_Init(NULL_PTR);
}

static void event(uint16 key, uint8 expected)
{
    uint8 actual = 0xffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(key, &actual));
    TEST_ASSERT_EQUAL_UINT8(expected, actual);
}

static void monitor(uint16 key, uint8 expected)
{
    uint8 actual = 0xffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetMonitorStatus(key, &actual));
    TEST_ASSERT_EQUAL_UINT8(expected, actual);
}

static void counter(uint16 key, sint8 expected)
{
    sint8 actual = 0;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(key, &actual));
    TEST_ASSERT_EQUAL_INT8(expected, actual);
}

static void report(uint16 key, uint8 result)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventStatus(key, result));
}

static void select_code(uint16 origin, uint32 value)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SelectDTC(0u, value, DEM_DTC_FORMAT_UDS, origin));
}

static void dtc(uint16 origin, uint8 expected)
{
    uint8 value = 0xffu;
    select_code(origin, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &value));
    TEST_ASSERT_EQUAL_UINT8(expected, value);
}

static void restart(uint8 cycle)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(cycle));
    Dem_MainFunction();
}

static void clear(uint16 origin, uint32 value)
{
    uint8 bits = 0x55u;
    select_code(origin, value);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x55u, bits);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_SelectDTC(0u, VOLTAGE, 1u, SERVICE));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
}

static Std_ReturnType filter_record(uint8 number)
{
    return Dem_SetDTCFilterByExtendedDataRecordNumber(0u, DEM_DTC_FORMAT_UDS,
                                                      number);
}

#if (STATUS_BYTES == 112u)
#if (DEM_DEV_ERROR_DETECT == STD_OFF) && \
    (defined(AOSAR_DEM_COUNTER_FDC) || \
     (defined(AOSAR_DEM_NVM_AGING_COUNT) && \
      defined(AOSAR_DEM_NVM_INDICATOR_COUNT)))
/* Compare each batching schedule against a main function after every
 * report. A restart must read the entire resulting block without repair. */
static void seed_trace(uint32 seed)
{
    (void)memset(block, 0, sizeof(block));
    boot();
#ifdef AOSAR_DEM_COUNTER_FDC
    if (seed >= 1u) {
        report(2u, DEM_EVENT_STATUS_PREFAILED);
        Dem_MainFunction();
    }
    if (seed >= 2u) {
        report(1u, DEM_EVENT_STATUS_PASSED);
        Dem_MainFunction();
    }
    if (seed == 3u) {
        restart(0u);
    }
#else
    if (seed >= 1u) {
        report(11u, DEM_EVENT_STATUS_FAILED);
        restart(7u);
    }
    if (seed >= 2u) {
        report(11u, DEM_EVENT_STATUS_FAILED);
        Dem_MainFunction();
    }
    if (seed == 3u) {
        restart(7u);
    }
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
}

static void trace_action(uint32 action)
{
#ifdef AOSAR_DEM_COUNTER_FDC
    static const uint8 results[] = { DEM_EVENT_STATUS_PREFAILED,
                                     DEM_EVENT_STATUS_PASSED,
                                     DEM_EVENT_STATUS_FAILED };
    report((action % 2u) == 0u ? 1u : 2u, results[action / 2u]);
#else
    if (action < 2u) {
        report(11u, (action == 0u) ? DEM_EVENT_STATUS_FAILED
                                   : DEM_EVENT_STATUS_PASSED);
    } else {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(11u, action == 2u));
    }
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
}

static void test_batching(void)
{
#ifdef AOSAR_DEM_COUNTER_FDC
    const uint32 length = 4u;
    const uint32 radix = 6u;
#else
    const uint32 length = 6u;
    const uint32 radix = 4u;
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
    uint32 words = 1u;
    for (uint32 i = 0u; i < length; ++i) {
        words *= radix;
    }
    uint8 reference[sizeof(block)] = { 0u };
    for (uint32 seed = 0u; seed < 4u; ++seed) {
        for (uint32 word = 0u; word < words; ++word) {
            for (uint32 mode = 0u; mode < 4u; ++mode) {
                seed_trace(seed);
                uint32 steps = word;
                for (uint32 i = 0u; i < length; ++i) {
                    trace_action(steps % radix);
                    steps /= radix;
                    if ((mode == 0u) || (mode == (2u + (i % 2u)))) {
                        Dem_MainFunction();
                    }
                }
                Dem_MainFunction();
                restart(0u);
                Dem_Shutdown();
                if (mode == 0u) {
                    (void)memcpy(reference, block, sizeof(block));
                }
                const unsigned saved = writes;
                boot();
                Dem_Shutdown();
                if ((saved != writes) ||
                    (memcmp(reference, block, sizeof(block)) != 0)) {
                    UNITY_PRINT_EOL();
                    UnityPrint("seed, word, schedule ");
                    UnityPrintNumberUnsigned(seed);
                    UnityPrint(" ");
                    UnityPrintNumberUnsigned(word);
                    UnityPrint(" ");
                    UnityPrintNumberUnsigned(mode);
                    UNITY_PRINT_EOL();
                    TEST_ASSERT_EQUAL_UINT(saved, writes);
                    TEST_ASSERT_EQUAL_UINT8_ARRAY(reference, block,
                                                  sizeof(block));
                }
            }
        }
    }
}
#endif /* Deferred FDC or aging with indicators, DET off */

/* Fixed fixture offsets are independent of the implementation's layout. */
#ifdef AOSAR_DEM_NVM_AGING_COUNT
#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT
#define AGES 76u
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
#define LAMPS 82u
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
#else
#define AGES (HISTORY + 42u)
#endif /* defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT) */
#else
#define LAMPS 67u
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */

static void aging(uint16 origin, uint32 code, boolean stored, uint8 up,
                  uint8 down)
{
    Aosar_DemAgingStatusType value = { FALSE, 99u, 99u };
    select_code(origin, code);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Aosar_Dem_GetAging(&value));
    TEST_ASSERT_EQUAL_UINT8(stored, value.Stored);
    TEST_ASSERT_EQUAL_UINT8(up, value.Up);
    TEST_ASSERT_EQUAL_UINT8(down, value.Down);
}

#if (DEM_DEV_ERROR_DETECT) == STD_OFF
static void rejected_aging(void)
{
    Aosar_DemAgingStatusType value = { TRUE, 97u, 99u };
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Aosar_Dem_GetAging(&value));
    TEST_ASSERT_TRUE(value.Stored);
    TEST_ASSERT_EQUAL_UINT8(97u, value.Up);
    TEST_ASSERT_EQUAL_UINT8(99u, value.Down);
}

static void test_rejected_queries(void)
{
    uint8 data = 99u;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetEventExtendedDataRecordEx(1u, 1u, &data, &size));
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetEventExtendedDataRecordEx(0u, 1u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetEventExtendedDataRecordEx(1u, 0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetEventExtendedDataRecordEx(1u, 0xf0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetEventExtendedDataRecordEx(1u, 1u, NULL_PTR, &size));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetEventExtendedDataRecordEx(1u, 1u, &data, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventExtendedDataRecordEx(1u, 1u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(99u, data);
    TEST_ASSERT_EQUAL_UINT16(1u, size);
    rejected_aging();
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    rejected_aging();
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Aosar_Dem_GetAging(NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    rejected_aging();
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
    Dem_IndicatorStatusType mode = DEM_INDICATOR_FAST_FLASH;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetIndicatorStatus(1u, &mode));
    TEST_ASSERT_EQUAL_UINT8(DEM_INDICATOR_FAST_FLASH, mode);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetIndicatorStatus(0u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetIndicatorStatus(0u, &mode));
    TEST_ASSERT_EQUAL_UINT8(DEM_INDICATOR_OFF, mode);
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
    Dem_Shutdown();
}
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */

/* Corrupt a single field without invalidating the CRC. Even an unrelated
 * member of the same NvM block must fall back to its initial state. */
static void corrupt(uint32 offset, uint8 byte)
{
    uint8 saved[STATUS_BYTES];
    (void)memcpy(saved, block, sizeof(saved));
    TEST_ASSERT_LESS_THAN_UINT32(STATUS_BYTES - 4u, offset);
    TEST_ASSERT_NOT_EQUAL(block[offset], byte);
    block[offset] = byte;
    status_crc(block);
    boot();
    event(1u, 0x50u);
    event(65535u, 0x50u);
    Dem_Shutdown();
    (void)memcpy(block, saved, sizeof(block));
}

#ifdef AOSAR_DEM_NVM_AGING_COUNT
/* With relaxed aging, even an idle cycle advances a passed entry.
 * Neither changing nor repeating a threshold counts as a pass. */
static void test_reset_limit(void)
{
    Dem_Init(NULL_PTR);
    for (uint8 failures = 1u; failures <= 2u; ++failures) {
        clear(PRIMARY, VOLTAGE);
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Dem_SetEventConfirmationThresholdCounter(1u, 2u));
        for (uint8 i = 0u; i < failures; ++i) {
            report(1u, DEM_EVENT_STATUS_FAILED);
            restart(0u);
        }
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
        Dem_MainFunction();
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Dem_SetEventConfirmationThresholdCounter(1u, failures));
        Dem_MainFunction();
        event(1u, 0x6cu);
        Dem_Shutdown();
        boot();
        event(1u, 0x6cu);
        restart(0u);
        restart(0u);
        aging(PRIMARY, VOLTAGE, TRUE, 0u, 1u);
        event(1u, 0x6cu);
        report(1u, DEM_EVENT_STATUS_PASSED);
        restart(0u);
        aging(PRIMARY, VOLTAGE, FALSE, 1u, 0u);
    }
    /* A real prior pass must still qualify admission by confirmation. */
    clear(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetEventConfirmationThresholdCounter(1u, 2u));
    report(1u, DEM_EVENT_STATUS_FAILED);
    restart(0u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    restart(0u);
    aging(PRIMARY, VOLTAGE, FALSE, 1u, 0u);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */

#ifdef AOSAR_DEM_COUNTER_FDC
/* FDC-only admission can precede a failure. Only a later qualified pass
 * starts aging. Relaxed rules permit untested and recovered failed cycles. */
static void test_fdc_aging(void)
{
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    restart(0u);
    aging(PRIMARY, VOLTAGE, TRUE, 0u, 1u);
    restart(0u);
    aging(PRIMARY, VOLTAGE, TRUE, 0u, 1u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    aging(PRIMARY, VOLTAGE, FALSE, 1u, 0u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    aging(PRIMARY, VOLTAGE, FALSE, 1u, 0u);
    event(1u, 0x64u);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    Dem_Shutdown();
    corrupt(HISTORY + 5u, 0u);
    boot();
    event(1u, 0x64u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0x27u);
    clear(PRIMARY, VOLTAGE);
    aging(PRIMARY, VOLTAGE, FALSE, 0u, 1u);

    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    aging(PRIMARY, 0x100u, FALSE, 0u, 255u);
    Dem_MainFunction();
    aging(PRIMARY, 0x100u, TRUE, 0u, 255u);
    report(11u, DEM_EVENT_STATUS_PASSED);
    restart(7u);
    for (uint32 i = 1u; i < 255u; ++i) {
        restart(0u);
        aging(PRIMARY, 0x100u, TRUE, (uint8)i, (uint8)(255u - i));
    }
    Dem_Shutdown();
    boot();
    aging(PRIMARY, 0x100u, TRUE, 254u, 1u);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    restart(0u);
    aging(PRIMARY, 0x100u, FALSE, 255u, 0u);
    Dem_MainFunction();
    aging(PRIMARY, 0x100u, FALSE, 255u, 0u);
    Dem_Shutdown();
}

/* Swap the member that crosses FDC. Only a later pass admits aging,
 * with or without a scheduled update between the two reports. */
static void test_combined_order(void)
{
    Dem_Init(NULL_PTR);
    for (uint16 fault = 1u; fault <= 2u; ++fault) {
        const uint16 other = (fault == 1u) ? 2u : 1u;
        for (uint8 split = 0u; split < 2u; ++split) {
            report(other, DEM_EVENT_STATUS_PASSED);
            if (split != 0u) {
                Dem_MainFunction();
            }
            report(fault, DEM_EVENT_STATUS_PREFAILED);
            restart(0u);
            aging(PRIMARY, VOLTAGE, TRUE, 0u, 1u);
            Dem_Shutdown();
            boot();
            aging(PRIMARY, VOLTAGE, TRUE, 0u, 1u);
            clear(PRIMARY, VOLTAGE);

            report(fault, DEM_EVENT_STATUS_PREFAILED);
            if (split != 0u) {
                Dem_MainFunction();
            }
            report(other, DEM_EVENT_STATUS_PASSED);
            restart(0u);
            aging(PRIMARY, VOLTAGE, FALSE, 1u, 0u);
            clear(PRIMARY, VOLTAGE);
        }
    }
    Dem_Shutdown();
}

static void test_falling_counter(void)
{
    Dem_Init(NULL_PTR);
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    aging(PRIMARY, VOLTAGE, FALSE, 1u, 0u);
    counter(2u, 84);
    report(2u, DEM_EVENT_STATUS_PREPASSED);
    Dem_MainFunction();
    counter(2u, 42);
    aging(PRIMARY, VOLTAGE, FALSE, 1u, 0u);
    report(2u, DEM_EVENT_STATUS_PREPASSED);
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    aging(PRIMARY, VOLTAGE, TRUE, 0u, 1u);
    Dem_Shutdown();
}
#else
static void clean(void)
{
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(2u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
}

/* Clearing TF is not a qualified pass. A waiting entry or an active
 * zero-healing lamp must survive the same image as the untested status. */
static void test_reset_history(void)
{
    Dem_Init(NULL_PTR);
    for (uint8 i = 0u; i < 2u; ++i) {
        report(11u, DEM_EVENT_STATUS_FAILED);
        restart(7u);
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(11u));
    Dem_MainFunction();
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
    const uint8 expected = 0xecu;
#else
    const uint8 expected = 0x6cu;
#endif
    event(11u, expected);
    monitor(11u, 3u);
    Dem_Shutdown();
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    /* A completed pass cannot leave these waiting or lit states.
     * Recompute the CRC to exercise the semantic checks. */
    uint8 saved[STATUS_BYTES];
    (void)memcpy(saved, block, sizeof(saved));
#ifdef AOSAR_DEM_NVM_AGING_COUNT
    const uint32 offset = HISTORY + 14u;
#else
    const uint32 offset = HISTORY + 12u;
#endif
    TEST_ASSERT_EQUAL_UINT8(0x6cu, block[offset]);
    block[offset] = 0x2cu;
    status_crc(block);
    boot();
    event(11u, 0x50u);
    Dem_Shutdown();
    (void)memcpy(block, saved, sizeof(saved));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    boot();
    event(11u, expected);
    monitor(11u, 2u);
    report(11u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    event(11u, 0x2cu);
    Dem_Shutdown();
}

#ifdef AOSAR_DEM_NVM_AGING_COUNT
/* TF and WIR are both clear. Only TFTOC blocks the first aging cycle. */
static void test_strict_cycle(void)
{
    Dem_Init(NULL_PTR);
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    event(11u, 0x2eu);
    aging(PRIMARY, 0x100u, TRUE, 0u, 2u);
    restart(7u);
    report(11u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    aging(PRIMARY, 0x100u, TRUE, 1u, 1u);
    Dem_Shutdown();
}

static void test_aging(void)
{
    Dem_Init(NULL_PTR);
    aging(PRIMARY, VOLTAGE, FALSE, 0u, 2u);
    aging(PRIMARY, 0xfffffeu, FALSE, 0u, 255u);
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(0x27u, block[HISTORY + 2u]);
    TEST_ASSERT_EQUAL_UINT8(0x2fu, block[HISTORY + 8u]);
    TEST_ASSERT_EQUAL_UINT8(0x50u, block[HISTORY + 14u]);
    TEST_ASSERT_EQUAL_UINT8(0u, block[AGES]);
    TEST_ASSERT_EQUAL_UINT8(1u, block[AGES + 2u]);
    aging(PRIMARY, VOLTAGE, TRUE, 0u, 2u);
    aging(PRIMARY, 0x100u, TRUE, 0u, 2u);
    restart(7u);
    report(11u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    aging(PRIMARY, 0x100u, TRUE, 1u, 1u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    aging(PRIMARY, 0x100u, FALSE, 2u, 0u);
    event(11u, 0x04u);
    aging(PRIMARY, VOLTAGE, TRUE, 0u, 2u);
    Dem_Shutdown();
    corrupt(HISTORY + 17u, 0u);
    corrupt(AGES, 4u);
    corrupt(AGES + 1u, 1u);
    corrupt(AGES - 2u, 0u);
    boot();
    event(11u, 0x04u);
    restart(7u);
    event(11u, 0x40u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, TRUE));
    clean();
    clean();
    aging(PRIMARY, VOLTAGE, TRUE, 0u, 2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, FALSE));
    clean();
    aging(PRIMARY, VOLTAGE, TRUE, 1u, 1u);
    Dem_Shutdown();
    corrupt(AGES + 3u, 2u);
    boot();
    aging(PRIMARY, VOLTAGE, TRUE, 1u, 1u);
    restart(0u);
    aging(PRIMARY, VOLTAGE, TRUE, 1u, 1u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    restart(0u);
    aging(PRIMARY, VOLTAGE, TRUE, 0u, 2u);
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
    clean();
    aging(PRIMARY, VOLTAGE, TRUE, 0u, 2u);
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
    clean();
    clean();
    aging(PRIMARY, VOLTAGE, FALSE, 2u, 0u);
    event(1u, 0x40u);
    event(2u, 0x40u);
    const unsigned before = writes;
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
    aging(PRIMARY, VOLTAGE, TRUE, 0u, 2u);
    clear(PRIMARY, VOLTAGE);
    aging(PRIMARY, VOLTAGE, FALSE, 0u, 2u);
    Dem_Shutdown();
}

/* Identical UDS values in two memories use different triggers and cycles. */
static void test_qualified(void)
{
    Dem_Init(NULL_PTR);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    aging(SERVICE, VOLTAGE, TRUE, 0u, 1u);
    aging(PRIMARY, VOLTAGE, FALSE, 0u, 2u);
    restart(0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    restart(0u);
    report(65535u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    aging(SERVICE, VOLTAGE, TRUE, 0u, 1u);
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    restart(0u);
    aging(SERVICE, VOLTAGE, TRUE, 0u, 1u);
    report(65535u, DEM_EVENT_STATUS_PASSED);
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    restart(0u);
    aging(SERVICE, VOLTAGE, FALSE, 1u, 0u);
    dtc(SERVICE, 0u);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */

#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
static void lamp(uint8 id, Dem_IndicatorStatusType expected)
{
    Dem_IndicatorStatusType actual = 0xffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetIndicatorStatus(id, &actual));
    TEST_ASSERT_EQUAL_UINT8(expected, actual);
}

static void test_lamps(void)
{
    Dem_Init(NULL_PTR);
    lamp(0u, DEM_INDICATOR_OFF);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    lamp(0u, DEM_INDICATOR_OFF);
    lamp(7u, DEM_INDICATOR_FAST_FLASH);
    event(1u, 0xa7u);
    restart(0u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    lamp(0u, DEM_INDICATOR_CONTINUOUS);
    report(11u, DEM_EVENT_STATUS_FAILED);
    restart(7u);
    lamp(0u, DEM_INDICATOR_CONTINUOUS);
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    lamp(0u, DEM_INDICATOR_BLINKING);
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    lamp(0u, DEM_INDICATOR_BLINK_CONT);
    lamp(255u, DEM_INDICATOR_CONTINUOUS);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, FALSE));
    restart(0u);
    event(1u, 0xedu);
    clean();
    lamp(7u, DEM_INDICATOR_OFF);
    lamp(0u, DEM_INDICATOR_BLINKING);
    report(11u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    event(11u, 0x2eu);
    lamp(0u, DEM_INDICATOR_CONTINUOUS);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(2u, block[LAMPS]);
    TEST_ASSERT_EQUAL_UINT8(1u, block[LAMPS + 1u]);
    corrupt(HISTORY + 2u, 0xe8u);
    corrupt(LAMPS, 3u);
    corrupt(LAMPS + 1u, 2u);
    corrupt(LAMPS + 3u, 1u);
    corrupt(LAMPS + 6u, 2u);
    corrupt(LAMPS + 10u, 0u);
    boot();
    event(1u, 0xe8u);
    lamp(0u, DEM_INDICATOR_CONTINUOUS);
    lamp(255u, DEM_INDICATOR_CONTINUOUS);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, TRUE));
    clean();
    lamp(0u, DEM_INDICATOR_OFF);
    event(1u, 0xe8u);
    clear(PRIMARY, VOLTAGE);
    event(1u, 0xd0u);
    dtc(PRIMARY, 0xd0u);
    lamp(255u, DEM_INDICATOR_CONTINUOUS);
    clear(SERVICE, VOLTAGE);
    lamp(255u, DEM_INDICATOR_OFF);
    Dem_Shutdown();
    boot();
    event(1u, 0x50u);
    Dem_Shutdown();
}

/* The pass extinguishes an active lamp before the next failure.
 * Check both a prior activation and one in the same batch. */
static void test_immediate_healing(void)
{
    Dem_Init(NULL_PTR);
    for (uint8 split = 0u; split < 3u; ++split) {
        report(11u, DEM_EVENT_STATUS_FAILED);
        restart(7u);
        report(11u, DEM_EVENT_STATUS_FAILED);
        if (split != 0u) {
            Dem_MainFunction();
            lamp(0u, DEM_INDICATOR_BLINKING);
        }
        report(11u, DEM_EVENT_STATUS_PASSED);
        if (split == 2u) {
            Dem_MainFunction();
        }
        report(11u, DEM_EVENT_STATUS_FAILED);
        Dem_MainFunction();
        lamp(0u, DEM_INDICATOR_OFF);
        event(11u, 0x2fu);
        Dem_Shutdown();
        TEST_ASSERT_EQUAL_UINT8(1u, block[LAMPS + 6u]);
        boot();
        lamp(0u, DEM_INDICATOR_OFF);
        event(11u, 0x2fu);
        clear(PRIMARY, 0x100u);
    }
    Dem_Shutdown();
}

static void test_partial_lamp(void)
{
    Dem_Init(NULL_PTR);
    report(13u, DEM_EVENT_STATUS_FAILED);
    restart(255u);
    report(13u, DEM_EVENT_STATUS_PASSED);
    restart(255u);
    event(13u, 0x60u);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0u, block[LAMPS + 8u]);
    corrupt(LAMPS + 8u, 254u);
    corrupt(LAMPS + 8u, 255u);
    boot();
    event(13u, 0x60u);
    event(65535u, 0xafu);
    Dem_Shutdown();
}

static void test_long_healing(void)
{
    Dem_Init(NULL_PTR);
    aging(PRIMARY, 0xfffffeu, FALSE, 0u, 255u);
    for (uint32 i = 1u; i <= 255u; ++i) {
        report(13u, DEM_EVENT_STATUS_FAILED);
        restart(255u);
        lamp(7u, (i < 255u) ? DEM_INDICATOR_OFF : DEM_INDICATOR_SLOW_FLASH);
    }
    Dem_Shutdown();
    boot();
    for (uint32 i = 1u; i <= 255u; ++i) {
        report(13u, DEM_EVENT_STATUS_PASSED);
        restart(255u);
        lamp(7u, (i < 255u) ? DEM_INDICATOR_SLOW_FLASH : DEM_INDICATOR_OFF);
    }
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
#else
#if !defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT) && (DEM_DEV_ERROR_DETECT == STD_OFF)
/* Independent single-event model. Enumerate all five-action prefixes and
 * observe each explicit boundary plus the final main function. */
static void test_sequences(void)
{
    uint32 checked = 0u;
    for (uint32 code = 0u; code < 59049u; ++code) {
        uint32 steps = code;
        uint8 limit = 2u;
        uint8 trips = 0u;
        uint8 bits = 0x50u;
        (void)memset(block, 0, sizeof(block));
        boot();
        event(1u, 0x50u);
        for (uint32 step = 0u; step < 6u; ++step) {
            const uint32 action = (step == 5u) ? 4u : (steps % 9u);
            steps /= 9u;
            if (action < 2u) {
                report(1u, (action == 0u) ? DEM_EVENT_STATUS_FAILED
                                          : DEM_EVENT_STATUS_PASSED);
                bits &= 0xafu;
                if (action == 0u) {
                    if ((bits & 2u) == 0u) {
                        ++trips;
                    }
                    bits |= 0x27u;
                } else {
                    bits &= 0xfeu;
                }
            } else if (action < 4u) {
                limit = (action == 2u) ? 1u : 3u;
                TEST_ASSERT_EQUAL_UINT8(
                    E_OK, Dem_SetEventConfirmationThresholdCounter(1u, limit));
            } else if (action == 5u) {
                TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
                if ((bits & 0x42u) == 0u) {
                    trips = 0u;
                    bits &= 0xfbu;
                }
                bits = (bits | 0x40u) & 0xfdu;
            } else if (action == 6u) {
                Dem_Shutdown();
                boot();
                bits &= 0x7fu;
            } else if (action >= 7u) {
                TEST_ASSERT_EQUAL_UINT8(E_OK,
                                        Dem_SetWIRStatus(1u, action == 7u));
                bits = (action == 7u) ? (bits | 0x80u) : (bits & 0x7fu);
            } else {
                /* The remaining action is a main function without input. */
            }
            if (trips >= limit) {
                bits |= 8u;
            }
            if ((action >= 4u) && (action <= 6u)) {
                if (action != 6u) {
                    Dem_MainFunction();
                }
                event(1u, bits);
                ++checked;
            }
        }
        Dem_Shutdown();
    }
    TEST_ASSERT_EQUAL_UINT32(157464u, checked);
}
#endif /* Shutdown-only v2 without DET */

#if defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT) && !defined(AOSAR_DEM_COUNTER_FDC)
static void request(NvM_RequestResultType expected)
{
    NvM_RequestResultType actual = NVM_REQ_PENDING;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            NvM_GetErrorStatus(AOSAR_DEM_NVM_ID, &actual));
    TEST_ASSERT_EQUAL_UINT8(expected, actual);
}

/* A temporary destination owns the pending read. Dem cannot replace it
 * or mutate the frozen shutdown bytes while retrying the subsequent write. */
static void test_pending_read(void)
{
    static uint8 temporary[STATUS_BYTES];
    static uint8 saved[STATUS_BYTES];
    static uint8 frozen[STATUS_BYTES];
    for (uint32 mask = 0u; mask < 8u; ++mask) {
        (void)memset(block, 0, sizeof(block));
        boot();
        Dem_Shutdown();
        boot();
        writes = 0u;
        (void)memcpy(saved, block, sizeof(saved));
        (void)memset(temporary, 0x55, sizeof(temporary));
        TEST_ASSERT_EQUAL_UINT8(E_OK,
                                NvM_ReadBlock(AOSAR_DEM_NVM_ID, temporary));
        request(NVM_REQ_PENDING);
        report(1u, DEM_EVENT_STATUS_FAILED);
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, TRUE));
        if ((mask & 1u) != 0u) {
            Dem_MainFunction();
            event(1u, 0xa7u);
        }
        Dem_Shutdown();
        request(NVM_REQ_PENDING);
        TEST_ASSERT_EQUAL_UINT(0u, writes);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, block, sizeof(saved));
        TEST_ASSERT_EACH_EQUAL_UINT8(0x55u, temporary, sizeof(temporary));
        failRead = (mask & 2u) != 0u;
        NvM_MainFunction();
        if (failRead) {
            request(NVM_REQ_NOT_OK);
            TEST_ASSERT_EACH_EQUAL_UINT8(0x55u, temporary, sizeof(temporary));
        } else {
            request(NVM_REQ_OK);
            TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, temporary, sizeof(saved));
        }
        failRead = FALSE;
        fail = TRUE;
        Dem_Shutdown();
        request(NVM_REQ_NOT_OK);
        TEST_ASSERT_EQUAL_UINT(1u, writes);
        (void)memcpy(frozen, attempted, sizeof(frozen));
        if ((mask & 4u) != 0u) {
            Dem_Shutdown();
            request(NVM_REQ_NOT_OK);
            TEST_ASSERT_EQUAL_UINT(2u, writes);
            TEST_ASSERT_EQUAL_UINT8_ARRAY(frozen, attempted, sizeof(frozen));
        }
        fail = FALSE;
        Dem_Shutdown();
        request(NVM_REQ_OK);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(frozen, block, sizeof(block));
        boot();
        event(1u, 0x27u);
        const unsigned before = writes;
        Dem_Shutdown();
        TEST_ASSERT_EQUAL_UINT(before, writes);
    }
}
#endif /* First-write v3 without FDC triggers */

static void test_status(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_RestartOperationCycle(7u));
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    monitor(65535u, 1u);
    event(65535u, 0x50u);
    Dem_MainFunction();
    event(65535u, 0x2fu);
    dtc(SERVICE, 0x0fu);
    report(1u, DEM_EVENT_STATUS_FAILED);
    monitor(1u, 1u);
    event(1u, 0x50u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    monitor(1u, 0u);
    Dem_MainFunction();
    event(1u, 0x26u);
    dtc(PRIMARY, 0x26u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, TRUE));
    event(1u, 0x26u);
    Dem_MainFunction();
    dtc(PRIMARY, 0xa6u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, FALSE));
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0x27u);
    restart(7u);
    event(1u, 0x27u);
    restart(0u);
    event(1u, 0x65u);
    monitor(1u, 3u);
    counter(1u, 0);
    restart(0u);
    event(1u, 0x65u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0x2fu);
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_PREPASSED);
    monitor(2u, 1u);
    counter(2u, -128);
    Dem_MainFunction();
    event(2u, 0x2fu);
    restart(0u);
    report(2u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    event(2u, 0x2cu);
    restart(0u);
    event(2u, 0x68u);
    clear(PRIMARY, VOLTAGE);
    event(1u, 0x50u);
    monitor(1u, 2u);
    counter(1u, 0);
    event(2u, 0x50u);
    event(65535u, 0x2fu);
    dtc(SERVICE, 0x0fu);
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    event(65535u, 0x50u);
    Dem_Shutdown();
}

/* External WIR requests are volatile. An older, valid DMC image may
 * include the bit. Validate the original record before dropping it. */
static void test_indicator(void)
{
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, TRUE));
    Dem_MainFunction();
    event(1u, 0xd0u);
    clear(PRIMARY, VOLTAGE);
    event(1u, 0xd0u);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0x50u, block[HISTORY + 2u]);
    boot();
    event(1u, 0x50u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(65535u, TRUE));
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0xa7u);
    event(65535u, 0xafu);
#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT
    TEST_ASSERT_EQUAL_UINT8(0x27u, block[HISTORY + 2u]);
#endif /* defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT) */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0x2fu, block[HISTORY + 32u]);
    block[HISTORY + 32u] = 0xafu;
    status_crc(block);
    boot();
    event(1u, 0x27u);
    event(65535u, 0x2fu);
    boolean qualified = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetCycleQualified(255u, &qualified));
    TEST_ASSERT_TRUE(qualified);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0x2fu, block[HISTORY + 32u]);
    block[HISTORY + 32u] = 0xffu;
    status_crc(block);
    boot();
    event(1u, 0x50u);
    event(65535u, 0x50u);
    Dem_Shutdown();
}

static void test_record_lock(void)
{
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_EnableDTCRecordUpdate(0u));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_DisableDTCRecordUpdate(1u));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    select_code(7u, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTCORIGIN,
                            Dem_DisableDTCRecordUpdate(0u));
    select_code(SERVICE, 0x100u);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_DisableDTCRecordUpdate(0u));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_DisableDTCRecordUpdate(0u));
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    select_code(SERVICE, VOLTAGE);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_EnableDTCRecordUpdate(1u));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_DisableDTCRecordUpdate(0u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    select_code(SERVICE, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_EnableDTCRecordUpdate(0u));
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
    Dem_Shutdown();
}

static void set_filter(uint16 origin, uint8 mask)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetDTCFilter(0u, mask, DEM_DTC_FORMAT_UDS,
                                             origin, FALSE, 0xffu, FALSE));
}

static void dtc_count(uint16 expected)
{
    uint16 count = 0xffffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNumberOfFilteredDTC(0u, &count));
    TEST_ASSERT_EQUAL_UINT16(expected, count);
}

static void next_dtc(uint32 expected, uint8 bits)
{
    uint32 code = 0u;
    uint8 status = 0xffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTC(0u, &code, &status));
    TEST_ASSERT_EQUAL_UINT32(expected, code);
    TEST_ASSERT_EQUAL_UINT8(bits, status);
}

static void no_dtc(Std_ReturnType expected)
{
    uint32 code = 17u;
    uint8 status = 42u;
    TEST_ASSERT_EQUAL_UINT8(expected,
                            Dem_GetNextFilteredDTC(0u, &code, &status));
    TEST_ASSERT_EQUAL_UINT32(17u, code);
    TEST_ASSERT_EQUAL_UINT8(42u, status);
}

/* Expected values are independent of the ECU's presence flags. */
#if defined(TEST_CATALOG_SEVERITY)
static const uint8 levels[] = { 0u, 0x80u, 0x40u, 0x40u, 0x20u };
#elif defined(AOSAR_DEM_SEVERITY_NO_SEVERITY) && !defined(TEST_ZERO_SEVERITY)
static const uint8 levels[] = { 0u, 0x80u, 0x20u, 0x40u, 0u };
#else
static const uint8 levels[] = { 0u, 0u, 0u, 0u, 0u };
#endif /* Configured severity */

#if defined(TEST_ALT_UNITS)
static const uint8 units[] = { 0u, 254u, 1u, 2u, 33u };
#elif defined(AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY) && !defined(TEST_NO_UNITS)
static const uint8 units[] = { 0u, 17u, 255u, 0u, 33u };
#else
static const uint8 units[] = { 0u, 0u, 0u, 0u, 0u };
#endif /* Configured functional units */

static void severity_mask(void)
{
    Dem_DTCSeverityType mask = 0xffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetDTCSeverityAvailabilityMask(0u, &mask));
    TEST_ASSERT_EQUAL_UINT8(levels[1] | levels[2] | levels[3], mask);
}

#ifdef AOSAR_DEM_SEVERITY_NO_SEVERITY
/* Compare membership and returned status against individual DTC reads.
 * The extra iteration disables severity, distinct from a zero mask. */
static void check_masks(uint16 origin)
{
    const uint32 codes[] = { 0x100u, VOLTAGE, 0xfffffeu, VOLTAGE };
    const unsigned first = (origin == PRIMARY) ? 0u : 3u;
    const unsigned end = (origin == PRIMARY) ? 3u : 4u;
    uint8 bits[4];
    for (unsigned i = first; i < end; ++i) {
        select_code(origin, codes[i]);
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits[i]));
    }
    for (unsigned mask = 0u; mask < 256u; ++mask) {
        /* Sweep the eight status bits on the sparse boundary table.
         * The small profiles also cross every severity mask. */
        const unsigned start = ((AOSAR_DEM_DTC_COUNT) == 65535u) ? 256u : 0u;
        for (unsigned level = start; level <= 256u; ++level) {
            uint16 count = 0u;
            boolean wanted[4];
            for (unsigned i = first; i < end; ++i) {
                wanted[i] = ((mask == 0u) || ((bits[i] & mask) != 0u)) &&
                            ((level == 256u) || ((levels[i] & level) != 0u));
                if (wanted[i]) {
                    ++count;
                }
            }
            TEST_ASSERT_EQUAL_UINT8(
                E_OK,
                Dem_SetDTCFilter(0u, (uint8)mask, DEM_DTC_FORMAT_UDS, origin,
                                 level != 256u, (uint8)(level & 0xffu), FALSE));
            dtc_count(count);
            for (uint16 j = 0u; j < count; ++j) {
                uint32 code = 0u;
                uint8 value = 0u;
                uint8 actual = 0xffu;
                uint8 unit = 0xffu;
                TEST_ASSERT_EQUAL_UINT8(
                    E_OK, Dem_GetNextFilteredDTCAndSeverity(0u, &code, &value,
                                                            &actual, &unit));
                unsigned i = first;
                while ((i < end) && (code != codes[i])) {
                    ++i;
                }
                TEST_ASSERT_TRUE(i < end);
                TEST_ASSERT_TRUE(wanted[i]);
                TEST_ASSERT_EQUAL_UINT8(bits[i], value);
                TEST_ASSERT_EQUAL_UINT8(levels[i], actual);
                TEST_ASSERT_EQUAL_UINT8(units[i], unit);
                wanted[i] = FALSE;
                dtc_count(count);
            }
            no_dtc(DEM_NO_SUCH_ELEMENT);
            no_dtc(DEM_NO_SUCH_ELEMENT);
        }
    }
}

static void test_filter_matrix(void)
{
    Dem_Init(NULL_PTR);
    check_masks(PRIMARY);
    check_masks(SERVICE);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    severity_mask();
    check_masks(PRIMARY);
    check_masks(SERVICE);
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    check_masks(PRIMARY);
    check_masks(SERVICE);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    check_masks(PRIMARY);
    check_masks(SERVICE);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_SEVERITY_NO_SEVERITY) */

static void attributes(Std_ReturnType expected, uint8 severity, uint8 unit)
{
    Dem_DTCSeverityType actual = 0xa5u;
    uint8 function = 0x5au;
    TEST_ASSERT_EQUAL_UINT8(expected, Dem_GetSeverityOfDTC(&actual, 0u));
    TEST_ASSERT_EQUAL_UINT8(expected,
                            Dem_GetFunctionalUnitOfDTC(0u, &function));
    TEST_ASSERT_EQUAL_UINT8((expected == E_OK) ? severity : 0xa5u, actual);
    TEST_ASSERT_EQUAL_UINT8((expected == E_OK) ? unit : 0x5au, function);
}

/* Selected attributes need no stored entry or event status. The two
 * forms of GetNext share a cursor but never replace that selection. */
static void test_dtc_attributes(void)
{
    Dem_Init(NULL_PTR);
    severity_mask();
    select_code(PRIMARY, 0x100u);
    attributes(E_OK, 0u, 0u);
    select_code(SERVICE, UNMAPPED);
    attributes(E_OK, levels[4], units[4]);
    select_code(PRIMARY, VOLTAGE);
    attributes(E_OK, levels[1], units[1]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    select_code(SERVICE, VOLTAGE);
    attributes(E_OK, levels[3], units[3]);
    set_filter(PRIMARY, 0u);
    next_dtc(0x100u, 0x50u);
    severity_mask();
    uint32 code = 0u;
    uint8 status = 0u;
    Dem_DTCSeverityType severity = 0xffu;
    uint8 unit = 0xffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTCAndSeverity(
                                      0u, &code, &status, &severity, &unit));
    TEST_ASSERT_EQUAL_UINT32(VOLTAGE, code);
    TEST_ASSERT_EQUAL_UINT8(0x50u, status);
    TEST_ASSERT_EQUAL_UINT8(levels[1], severity);
    TEST_ASSERT_EQUAL_UINT8(units[1], unit);
    attributes(E_OK, levels[3], units[3]);
    dtc_count(3u);
    next_dtc(0xfffffeu, 0x50u);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFilteredDTCAndSeverity(
                                0u, &code, &status, &severity, &unit));
    TEST_ASSERT_EQUAL_UINT32(VOLTAGE, code);
    TEST_ASSERT_EQUAL_UINT8(0x50u, status);
    TEST_ASSERT_EQUAL_UINT8(levels[1], severity);
    TEST_ASSERT_EQUAL_UINT8(units[1], unit);
    /* The last match can occupy row 65535. Both readers stay at end. */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetDTCFilter(0u, 0u, DEM_DTC_FORMAT_UDS,
                                             SERVICE, TRUE, 0x40u, FALSE));
    dtc_count((levels[3] == 0u) ? 0u : 1u);
    if (levels[3] != 0u) {
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Dem_GetNextFilteredDTCAndSeverity(0u, &code, &status,
                                                    &severity, &unit));
        TEST_ASSERT_EQUAL_UINT32(VOLTAGE, code);
        TEST_ASSERT_EQUAL_UINT8(0u, status);
        TEST_ASSERT_EQUAL_UINT8(levels[3], severity);
        TEST_ASSERT_EQUAL_UINT8(units[3], unit);
    }
    no_dtc(DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFilteredDTCAndSeverity(
                                0u, &code, &status, &severity, &unit));
    select_code(PRIMARY, 0xfffffeu);
    attributes(E_OK, levels[2], units[2]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    attributes(DEM_BUSY, 0u, 0u);
    severity_mask();
    Dem_MainFunction();
    severity_mask();
    attributes(E_OK, levels[2], units[2]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    attributes(DEM_WRONG_DTC, 0u, 0u);
    select_code(PRIMARY, UNMAPPED);
    attributes(DEM_WRONG_DTC, 0u, 0u);
    select_code(7u, VOLTAGE);
    attributes(DEM_WRONG_DTCORIGIN, 0u, 0u);
    Dem_Shutdown();
}

#if (DEM_DEV_ERROR_DETECT) == STD_OFF
static void test_attribute_errors(void)
{
    uint32 code = 75u;
    uint8 status = 56u;
    Dem_DTCSeverityType severity = 34u;
    uint8 unit = 12u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetDTCByOccurrenceTime(0u, 1u, &code));
    TEST_ASSERT_EQUAL_UINT32(75u, code);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetDTCSeverityAvailabilityMask(0u, &severity));
    TEST_ASSERT_EQUAL_UINT8(34u, severity);
    Dem_Init(NULL_PTR);
    attributes(DEM_WRONG_DTC, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetDTCByOccurrenceTime(1u, 1u, &code));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetDTCByOccurrenceTime(0u, 1u, NULL_PTR));
    for (unsigned n = 0u; n <= 255u; ++n) {
        const Std_ReturnType expected =
            ((n >= 1u) && (n <= 4u)) ? DEM_NO_SUCH_ELEMENT : E_NOT_OK;
        TEST_ASSERT_EQUAL_UINT8(
            expected, Dem_GetDTCByOccurrenceTime(0u, (uint8)n, &code));
        TEST_ASSERT_EQUAL_UINT32(75u, code);
    }
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetDTCSeverityAvailabilityMask(0u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetNextFilteredDTCAndSeverity(0u, &code, &status,
                                                    &severity, &unit));
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetSeverityOfDTC(NULL_PTR, 0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFunctionalUnitOfDTC(0u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetSeverityOfDTC(&severity, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFunctionalUnitOfDTC(1u, &unit));
    set_filter(PRIMARY, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetDTCSeverityAvailabilityMask(1u, &severity));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetNextFilteredDTCAndSeverity(1u, &code, &status,
                                                    &severity, &unit));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetNextFilteredDTCAndSeverity(0u, NULL_PTR, &status,
                                                    &severity, &unit));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetNextFilteredDTCAndSeverity(0u, &code, NULL_PTR,
                                                    &severity, &unit));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetNextFilteredDTCAndSeverity(
                                          0u, &code, &status, NULL_PTR, &unit));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetNextFilteredDTCAndSeverity(0u, &code, &status,
                                                    &severity, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT32(75u, code);
    TEST_ASSERT_EQUAL_UINT8(56u, status);
    TEST_ASSERT_EQUAL_UINT8(34u, severity);
    TEST_ASSERT_EQUAL_UINT8(12u, unit);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTCAndSeverity(
                                      0u, &code, &status, &severity, &unit));
    TEST_ASSERT_EQUAL_UINT32(0x100u, code);
    TEST_ASSERT_EQUAL_UINT8(0u, severity);
    TEST_ASSERT_EQUAL_UINT8(0u, unit);
    Dem_Shutdown();
}
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */

/* The service DTC initially has zero available bits. A request for
 * unsupported bits alone must not turn into an all-supported query. */
static void test_dtc_masks(void)
{
    Dem_Init(NULL_PTR);
    set_filter(SERVICE, 0u);
    dtc_count(1u);
    next_dtc(VOLTAGE, 0u);
    no_dtc(DEM_NO_SUCH_ELEMENT);
    set_filter(PRIMARY, 0u);
    dtc_count(3u);
    next_dtc(0x100u, 0x50u);
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetFreezeFrameRecordFilter(0u, DEM_DTC_FORMAT_UDS));
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x27u, bits);
    next_dtc(VOLTAGE, bits);
    dtc_count(3u);
    next_dtc(0xfffffeu, 0x50u);
    no_dtc(DEM_NO_SUCH_ELEMENT);
    dtc_count(3u);
    no_dtc(DEM_NO_SUCH_ELEMENT);
    for (uint16 mask = 0u; mask <= 255u; ++mask) {
        set_filter(SERVICE, (uint8)mask);
        if ((mask == 0u) || ((mask & 0x0fu) != 0u)) {
            dtc_count(1u);
            next_dtc(VOLTAGE, 0x0fu);
        } else {
            dtc_count(0u);
        }
        no_dtc(DEM_NO_SUCH_ELEMENT);
    }
    set_filter(PRIMARY, 0u);
    next_dtc(0x100u, 0x50u);
    set_filter(PRIMARY, DEM_UDS_STATUS_TF);
    dtc_count(1u);
    next_dtc(VOLTAGE, bits);
    no_dtc(DEM_NO_SUCH_ELEMENT);
    uint16 frames = 8u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNumberOfFreezeFrameRecords(0u, &frames));
    TEST_ASSERT_EQUAL_UINT16(0u, frames);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    clear(PRIMARY, VOLTAGE);
    dtc_count(0u);
    Dem_Shutdown();
}

static void fdc_filter(uint16 origin, uint8 mask, boolean severity)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetDTCFilter(0u, mask, DEM_DTC_FORMAT_UDS,
                                             origin, severity, 0x80u, TRUE));
}

static void next_fdc(Std_ReturnType result, uint32 expected, sint8 value)
{
    uint32 code = 17u;
    sint8 fdc = -42;
    TEST_ASSERT_EQUAL_UINT8(result,
                            Dem_GetNextFilteredDTCAndFDC(0u, &code, &fdc));
    TEST_ASSERT_EQUAL_UINT32((result == E_OK) ? expected : 17u, code);
    TEST_ASSERT_EQUAL_INT8((result == E_OK) ? value : -42, fdc);
}

#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
static sint8 supply;
static Std_ReturnType supplyResult;
static uint16 supplyCalls;
static uint16 serviceCalls;
static Std_ReturnType serviceResult = E_OK;

Std_ReturnType App_DemGetFaultDetectionCounterSupply(sint8 *value)
{
    ++supplyCalls;
    *value = supply;
    return supplyResult;
}

Std_ReturnType App_DemGetFaultDetectionCounterService(sint8 *value)
{
    ++serviceCalls;
    *value = 50;
    return serviceResult;
}

#ifdef AOSAR_DEM_CURRENT_FDC
static void test_current_fdc(void)
{
    uint8 data[5] = { 0u };
    uint16 size = sizeof(data);
    uint32 total = 0u;
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 2u));
    supplyCalls = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(5u, total);
    size = 4u;
    TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(0u, supplyCalls);
    supplyResult = E_OK;
    for (int i = -128; i <= 127; ++i) {
        supply = (sint8)i;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Dem_GetEventExtendedDataRecordEx(1u, 2u, data, &size));
        TEST_ASSERT_EQUAL_UINT8((uint8)i, data[0]);
        TEST_ASSERT_EQUAL_UINT8((uint8)i, data[3]);
    }
    TEST_ASSERT_EQUAL_UINT16(256u, supplyCalls);
    /* Ignore the 127 written on failure. The other member is at -128. */
    supplyResult = E_NOT_OK;
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(2u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(0x80u, data[1]);
    TEST_ASSERT_EQUAL_UINT8(0x80u, data[4]);
    TEST_ASSERT_EQUAL_UINT16(257u, supplyCalls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));

    /* Same number, no other member. Failure cannot publish the header
     * or advance the selected record. */
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    select_code(SERVICE, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 2u));
    (void)memset(data, 0xacu, sizeof(data));
    serviceResult = DEM_E_NO_FDC_AVAILABLE;
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetEventExtendedDataRecordEx(65535u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EACH_EQUAL_UINT8(0xacu, data, sizeof(data));
    TEST_ASSERT_EQUAL_UINT16(5u, size);
    serviceResult = E_OK;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(3u, size);
    TEST_ASSERT_EQUAL_UINT8(2u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(50u, data[1]);

    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(11u, 1u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(127u, data[0]);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_CURRENT_FDC) */

#ifdef AOSAR_DEM_FDC_MAXIMA
static void peaks(uint16 id, uint8 cycle, uint8 since)
{
    const uint8 expected[] = { cycle, since };
    uint8 data[2];
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(id, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(2u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, 2u);
}

static void combined_peaks(uint8 live, uint8 cycle, uint8 since)
{
    const uint8 expected[] = { live, cycle, since, live };
    uint8 data[4];
    uint16 size = sizeof(data);
    supplyCalls = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(1u, supplyCalls);
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, 4u);
}

static void test_fdc_maxima(void)
{
    /* A transient peak before Init, qualification or a read must survive. */
    supplyResult = E_OK;
    supply = -1;
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_Init(NULL_PTR);
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    combined_peaks(0xffu, 84u, 84u);
    peaks(11u, 127u, 127u);
    peaks(65535u, 50u, 50u);

    /* The short-lived 126 is visible only to an explicit monitor read. */
    supply = 126;
    counter(2u, 126);
    supply = 127;
    supplyResult = E_NOT_OK;
    combined_peaks(0x80u, 126u, 126u);
    serviceResult = DEM_E_NO_FDC_AVAILABLE;
    restart(0u);
    combined_peaks(0u, 0u, 126u);
    peaks(65535u, 50u, 50u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    restart(0u);
    peaks(65535u, 0u, 50u);
    peaks(11u, 127u, 127u);

    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    supplyResult = E_OK;
    supply = 42;
    fdc_filter(PRIMARY, 0u, FALSE);
    dtc_count(1u);
    supply = 0;
    combined_peaks(0u, 42u, 126u);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_ResetEventDebounceStatus(1u, DEM_DEBOUNCE_STATUS_RESET));
    combined_peaks(0u, 84u, 126u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));

    restart(7u);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    report(11u, DEM_EVENT_STATUS_PREPASSED);
    peaks(11u, 50u, 127u);
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    peaks(65535u, 0u, 0u);
    combined_peaks(0u, 84u, 126u);
    clear(PRIMARY, VOLTAGE);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    combined_peaks(0u, 0u, 0u);
    peaks(11u, 50u, 127u);
    serviceResult = E_OK;

    /* Direct Init retains volatile progress. Change both current values
     * before the first read to distinguish startup from lazy sampling. */
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(11u, DEM_EVENT_STATUS_PASSED);
    peaks(11u, 127u, 127u);
    combined_peaks(0u, 127u, 127u);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */

#ifdef AOSAR_DEM_NVM_FDC_BASE
static void test_monitor_peak_restart(void)
{
    Dem_Init(NULL_PTR);
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    supplyResult = E_OK;
    supply = 126;
    counter(2u, 126);
    serviceResult = E_OK;
    counter(65535u, 50);
    restart(0u);
    supply = 42;
    counter(2u, 42);
    Dem_Shutdown();
    supply = -1;
    serviceResult = E_NOT_OK;
    boot();
    combined_peaks(0u, 42u, 126u);
    peaks(65535u, 50u, 50u);
    const unsigned before = writes;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(before, writes);

    /* The callback alone can change the durable state under a lock. */
    boot();
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    supply = 87;
    combined_peaks(87u, 87u, 126u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
    boot();
    supplyResult = E_NOT_OK;
    combined_peaks(0u, 87u, 126u);
    clear(PRIMARY, VOLTAGE);
    Dem_Shutdown();
    boot();
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    combined_peaks(0u, 0u, 0u);
    peaks(65535u, 50u, 50u);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */

static void test_monitor_fdc(void)
{
    sint8 value = -35;
#ifdef TEST_NULL_READER
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFaultDetectionCounter(2u, &value));
    TEST_ASSERT_EQUAL_INT8(-35, value);
    TEST_ASSERT_EQUAL_UINT16(0u, supplyCalls);
    return;
#endif /* TEST_NULL_READER */
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFaultDetectionCounter(2u, &value));
#endif /* PreInit only */
    Dem_Init(NULL_PTR);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetFaultDetectionCounter(2u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFaultDetectionCounter(3u, &value));
#endif /* Invalid calls */
    TEST_ASSERT_EQUAL_UINT8(DEM_E_NO_FDC_AVAILABLE,
                            Dem_GetFaultDetectionCounter(65534u, &value));
    TEST_ASSERT_EQUAL_INT8(-35, value);
    TEST_ASSERT_EQUAL_UINT16(0u, supplyCalls);
    Dem_DebouncingStateType state = 0xa5u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDebouncingOfEvent(2u, &state));
    TEST_ASSERT_EQUAL_UINT8(0xa5u, state);
    TEST_ASSERT_EQUAL_UINT16(0u, supplyCalls);
    supplyResult = E_OK;
    for (int i = -128; i <= 127; ++i) {
        supply = (sint8)i;
        counter(2u, (sint8)i);
    }
    TEST_ASSERT_EQUAL_UINT16(256u, supplyCalls);
    /* Reading a qualified value must not report a failure or create a slot. */
    Dem_MainFunction();
    event(2u, 0x50u);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    fdc_filter(PRIMARY, 0u, TRUE);
    dtc_count(0u);
    TEST_ASSERT_EQUAL_UINT16(0u, serviceCalls);
    supply = 1;
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    fdc_filter(PRIMARY, 0u, TRUE);
    dtc_count(0u);
    next_fdc(DEM_NO_SUCH_ELEMENT, 0u, 0);
    TEST_ASSERT_EQUAL_UINT16(257u, supplyCalls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    fdc_filter(PRIMARY, 0u, TRUE);
    dtc_count(1u);
    supply = 126;
    next_fdc(E_OK, VOLTAGE, 126);
    TEST_ASSERT_EQUAL_UINT16(259u, supplyCalls);

    /* A failed callback deliberately wrote 127. It contributes zero. */
    supply = 127;
    supplyResult = DEM_E_NO_FDC_AVAILABLE;
    TEST_ASSERT_EQUAL_UINT8(DEM_E_NO_FDC_AVAILABLE,
                            Dem_GetFaultDetectionCounter(2u, &value));
    TEST_ASSERT_EQUAL_INT8(-35, value);
    supplyResult = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFaultDetectionCounter(2u, &value));
    TEST_ASSERT_EQUAL_INT8(-35, value);
    fdc_filter(PRIMARY, 0u, FALSE);
    dtc_count(0u);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    next_fdc(E_OK, VOLTAGE, 42);
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    supplyResult = E_OK;
    fdc_filter(PRIMARY, 0u, FALSE);
    dtc_count(0u);
    supply = 84;
    next_fdc(E_OK, VOLTAGE, 84);
    const uint16 calls = supplyCalls;
    fdc_filter(SERVICE, 0u, FALSE);
    dtc_count(1u);
    next_fdc(E_OK, VOLTAGE, 50);
    TEST_ASSERT_EQUAL_UINT16(2u, serviceCalls);
    TEST_ASSERT_EQUAL_UINT16(calls, supplyCalls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    Dem_Shutdown();
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFaultDetectionCounter(2u, &value));
    TEST_ASSERT_EQUAL_UINT16(calls, supplyCalls);
#endif /* Stopped */
}
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */

/* Use one 127 ms timer to hit both inclusive limits exactly. */
#ifdef TEST_FDC_LIMITS
#if (AOSAR_DEM_DTC_COUNT) == 5u
static void test_fdc_pairs(void)
{
    Dem_Init(NULL_PTR);
    for (int x = -128; x <= 127; x++) {
        report(1u, (x == -128) ? DEM_EVENT_STATUS_PASSED
                               : DEM_EVENT_STATUS_PREFAILED);
        counter(1u, (sint8)x);
        for (int y = -128; y <= 127; y++) {
            report(2u, (y == -128) ? DEM_EVENT_STATUS_PASSED
                                   : DEM_EVENT_STATUS_PREFAILED);
            counter(2u, (sint8)y);
            const int top = (x > y) ? x : y;
            fdc_filter(PRIMARY, 0u, FALSE);
            if ((top > 0) && (top < 127)) {
                dtc_count(1u);
                next_fdc(E_OK, VOLTAGE, (sint8)top);
            } else {
                dtc_count(0u);
            }
            next_fdc(DEM_NO_SUCH_ELEMENT, 0u, 0);
            no_dtc(DEM_NO_SUCH_ELEMENT);
        }
    }
    Dem_Shutdown();
}
#endif /* Compact DTC table */

static void test_fdc_origins(void)
{
    Dem_Init(NULL_PTR);
    report(65535u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    for (uint16 i = 0u; i <= 127u; ++i) {
        counter(65535u, (sint8)i);
        fdc_filter(SERVICE, 0u, FALSE);
        dtc_count(((i == 0u) || (i == 127u)) ? 0u : 1u);
        if ((i > 0u) && (i < 127u)) {
            next_fdc(E_OK, VOLTAGE, (sint8)i);
        }
        no_dtc(DEM_NO_SUCH_ELEMENT);
        next_fdc(DEM_NO_SUCH_ELEMENT, 0u, 0);
        if ((i == 1u) || (i == 126u)) {
            fdc_filter(PRIMARY, 0u, FALSE);
            dtc_count(1u);
            next_fdc(E_OK, VOLTAGE, 2);
            fdc_filter(SERVICE, 0u, FALSE);
            next_dtc(VOLTAGE, 0u);
            next_fdc(DEM_NO_SUCH_ELEMENT, 0u, 0);
        }
        Dem_MainFunction();
    }
    Dem_Shutdown();
}
static void test_fdc_limits(void)
{
    Dem_Init(NULL_PTR);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    for (uint8 i = 0u; i <= 127u; ++i) {
        fdc_filter(PRIMARY, 0u, FALSE);
        if ((i == 0u) || (i == 127u)) {
            dtc_count(0u);
        } else {
            dtc_count(1u);
            next_fdc(E_OK, 0x100u, (sint8)i);
        }
        next_fdc(DEM_NO_SUCH_ELEMENT, 0u, 0);
        Dem_MainFunction();
    }
    Dem_Shutdown();
}
#endif /* defined(TEST_FDC_LIMITS) */

static void test_fdc_filter(void)
{
    Dem_Init(NULL_PTR);
    fdc_filter(PRIMARY, 0u, FALSE);
    dtc_count(0u);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    report(13u, DEM_EVENT_STATUS_PREFAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    counter(1u, 42);
    counter(2u, 84);
    counter(11u, 50);
    dtc_count(3u);
    next_dtc(0x100u, 0x50u);
    dtc_count(3u);
    next_fdc(E_OK, VOLTAGE, 84);
    uint32 code = 0u;
    uint8 bits = 0u;
    uint8 level = 0u;
    uint8 unit = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTCAndSeverity(
                                      0u, &code, &bits, &level, &unit));
    TEST_ASSERT_EQUAL_UINT32(0xfffffeu, code);
    TEST_ASSERT_EQUAL_UINT8(levels[2], level);
    TEST_ASSERT_EQUAL_UINT8(units[2], unit);
    next_fdc(DEM_NO_SUCH_ELEMENT, 0u, 0);
    fdc_filter(PRIMARY, 1u, FALSE);
    dtc_count(0u);
    fdc_filter(PRIMARY, 0u, TRUE);
    dtc_count((levels[1] != 0u) ? 1u : 0u);
    if (levels[1] != 0u) {
        next_fdc(E_OK, VOLTAGE, 84);
    }
    next_fdc(DEM_NO_SUCH_ELEMENT, 0u, 0);
    /* Same code, monitor-only user event without an FDC reader. */
    fdc_filter(SERVICE, 0u, FALSE);
    dtc_count(0u);
    next_fdc(DEM_NO_SUCH_ELEMENT, 0u, 0);
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    fdc_filter(PRIMARY, 0u, FALSE);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    counter(1u, 127);
    counter(2u, 84);
    dtc_count(2u);
    next_fdc(E_OK, 0x100u, 101);
    next_fdc(E_OK, 0xfffffeu, 101);
    next_fdc(DEM_NO_SUCH_ELEMENT, 0u, 0);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    counter(1u, -128);
    fdc_filter(PRIMARY, 0u, FALSE);
    dtc_count(1u);
    next_fdc(E_OK, VOLTAGE, 84);
    clear(PRIMARY, VOLTAGE);
    dtc_count(0u);
    Dem_Shutdown();
}

static void test_translation(void)
{
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(0xffu, Dem_GetTranslationType(0u));
#endif
    Dem_Init(NULL_PTR);
#ifdef TEST_NULL_READER
    TEST_ASSERT_EQUAL_UINT8(0xffu, Dem_GetTranslationType(0u));
    return;
#endif /* Invalid ECU fails initialization */
    TEST_ASSERT_EQUAL_UINT8(0u, DEM_DTC_TRANSLATION_ISO15031_6);
    TEST_ASSERT_EQUAL_UINT8(1u, DEM_DTC_TRANSLATION_ISO14229_1);
    TEST_ASSERT_EQUAL_UINT8(2u, DEM_DTC_TRANSLATION_SAEJ1939_73);
    TEST_ASSERT_EQUAL_UINT8(3u, DEM_DTC_TRANSLATION_ISO11992_4);
    TEST_ASSERT_EQUAL_UINT8(4u, DEM_DTC_TRANSLATION_J2012DA_FORMAT_04);
    TEST_ASSERT_EQUAL_UINT8(DEM_DTC_TRANSLATION_ISO14229_1,
                            Dem_GetTranslationType(0u));
    set_filter(PRIMARY, 0u);
    next_dtc(0x100u, 0x50u);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(0xffu, Dem_GetTranslationType(1u));
#endif
    TEST_ASSERT_EQUAL_UINT8(DEM_DTC_TRANSLATION_ISO14229_1,
                            Dem_GetTranslationType(0u));
    next_dtc(VOLTAGE, 0x50u);
    Dem_Shutdown();
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(0xffu, Dem_GetTranslationType(0u));
#endif
}

static void test_supported_records(void)
{
    Dem_Init(NULL_PTR);
#ifdef TEST_NULL_READER
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, filter_record(1u));
    return;
#endif /* Invalid ECU fails initialization */
    set_filter(SERVICE, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, filter_record(0xfdu));
    dtc_count(0u);
    no_dtc(DEM_NO_SUCH_ELEMENT);
    const uint8 invalid[] = { 0u, 0xfeu, 0xffu };
    for (unsigned i = 0u; i < sizeof(invalid); ++i) {
        set_filter(PRIMARY, 0u);
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, filter_record(invalid[i]));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
        no_dtc(E_NOT_OK);
#endif
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, filter_record(2u));
#ifdef AOSAR_DEM_CURRENT_FDC
    supplyCalls = 0u;
    serviceCalls = 0u;
    dtc_count(1u);
    next_dtc(VOLTAGE, 0x50u);
    TEST_ASSERT_EQUAL_UINT16(0u, supplyCalls);
    TEST_ASSERT_EQUAL_UINT16(0u, serviceCalls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, filter_record(0xefu));
    next_dtc(0xfffffeu, 0x50u);
#else
    dtc_count(0u);
#endif /* defined(AOSAR_DEM_CURRENT_FDC) */
    no_dtc(DEM_NO_SUCH_ELEMENT);
    set_filter(PRIMARY, 0u);
    next_dtc(0x100u, 0x50u);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetDTCFilterByExtendedDataRecordNumber(1u, 1u, 1u));
    next_dtc(VOLTAGE, 0x50u);
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetDTCFilterByExtendedDataRecordNumber(0u, 0u, 1u));
    no_dtc(E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8(E_OK, filter_record(1u));
    Dem_Shutdown();
    boot();
    no_dtc(E_NOT_OK);
#endif
    Dem_Shutdown();
}

static void test_dtc_filter_errors(void)
{
    Dem_Init(NULL_PTR);
    set_filter(PRIMARY, 0u);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    uint16 count = 17u;
    uint32 code = 0u;
    uint8 status = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetDTCFilter(1u, 0u, 1u, SERVICE, FALSE, 0u, FALSE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetNumberOfFilteredDTC(0u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredDTC(0u, NULL_PTR, &status));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredDTC(0u, &code, NULL_PTR));
    next_dtc(0x100u, 0x50u);
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetDTCFilter(0u, 0u, 0u, PRIMARY, FALSE, 0u, FALSE));
    no_dtc(E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetDTCFilter(0u, 0u, 1u, 7u, FALSE, 0u, FALSE));
    no_dtc(E_NOT_OK);
#endif
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetDTCFilter(0u, 0u, 1u, PRIMARY, TRUE,
                               DEM_SEVERITY_CHECK_IMMEDIATELY, FALSE));
#if defined(AOSAR_DEM_SEVERITY_NO_SEVERITY) && !defined(TEST_ZERO_SEVERITY)
    dtc_count(1u);
    next_dtc(VOLTAGE, 0x50u);
#else
    dtc_count(0u);
#endif
    no_dtc(DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetDTCFilter(0u, 1u, 1u, PRIMARY, TRUE, 0xe0u, FALSE));
    dtc_count(0u);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    set_filter(PRIMARY, 0u);
    next_fdc(E_NOT_OK, 0u, 0);
    next_dtc(0x100u, 0x50u);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    fdc_filter(PRIMARY, 0u, FALSE);
    sint8 fdc = -17;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredDTCAndFDC(1u, &code, &fdc));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredDTCAndFDC(0u, NULL_PTR, &fdc));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredDTCAndFDC(0u, &code, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT32(0u, code);
    TEST_ASSERT_EQUAL_INT8(-17, fdc);
    next_fdc(E_OK, VOLTAGE, 42);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetDTCFilter(0u, 0u, 1u, 7u, FALSE, 0u, TRUE));
    next_fdc(E_NOT_OK, 0u, 0);
    no_dtc(E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetNumberOfFilteredDTC(0u, &count));
    TEST_ASSERT_EQUAL_UINT16(17u, count);
#endif
    set_filter(PRIMARY, 0u);
    Dem_Shutdown();
    boot();
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    no_dtc(E_NOT_OK);
#endif
    Dem_Shutdown();
}

/* A DTC profile without a snapshot table still has an empty filter. */
static void test_frame_filter(void)
{
    uint16 count = 23u;
    uint32 code = 42u;
    uint8 number = 7u;
    Dem_Init(NULL_PTR);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNumberOfFreezeFrameRecords(0u, &count));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredRecord(0u, &code, &number));
    TEST_ASSERT_EQUAL_UINT16(23u, count);
#endif
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetFreezeFrameRecordFilter(0u, DEM_DTC_FORMAT_UDS));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetFreezeFrameRecordFilter(1u, 0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNumberOfFreezeFrameRecords(0u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredRecord(0u, &code, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredRecord(0u, NULL_PTR, &number));
#endif
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNumberOfFreezeFrameRecords(0u, &count));
    TEST_ASSERT_EQUAL_UINT16(0u, count);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFilteredRecord(0u, &code, &number));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetFreezeFrameRecordFilter(0u, 0u));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredRecord(0u, &code, &number));
#endif
    TEST_ASSERT_EQUAL_UINT32(42u, code);
    TEST_ASSERT_EQUAL_UINT8(7u, number);
    Dem_Shutdown();
}

/* Even without a frame table, distinguish an empty range from an
 * unsupported single number and a missing selection. */
static void selection_result(Std_ReturnType general, Std_ReturnType clearResult)
{
    TEST_ASSERT_EQUAL_UINT8(general, Dem_GetDTCSelectionResult(0u));
    TEST_ASSERT_EQUAL_UINT8(clearResult,
                            Dem_GetDTCSelectionResultForClearDTC(0u));
}

#ifdef AOSAR_DEM_DTC_SUPPRESSION
static void suppression(Std_ReturnType result, boolean expected)
{
    boolean flag = TRUE;
    TEST_ASSERT_EQUAL_UINT8(result, Dem_GetDTCSuppression(0u, &flag));
    TEST_ASSERT_EQUAL_UINT(expected, flag);
}

static void test_suppression(void)
{
    uint8 status = 0x5au;
    uint32 code = 0u;
    uint8 severity = 0u;
    uint8 unit = 0u;
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    suppression(E_NOT_OK, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetDTCSuppression(0u, TRUE));
#endif
    Dem_Init(NULL_PTR);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    suppression(DEM_WRONG_DTC, TRUE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_SetDTCSuppression(0u, TRUE));
#endif
    select_code(SERVICE, UNMAPPED);
    suppression(E_OK, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    suppression(E_OK, TRUE);
    select_code(7u, VOLTAGE);
    suppression(DEM_WRONG_DTCORIGIN, TRUE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTCORIGIN, Dem_SetDTCSuppression(0u, TRUE));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    suppression(DEM_WRONG_DTC, TRUE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_SetDTCSuppression(0u, TRUE));

    select_code(PRIMARY, VOLTAGE);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    boolean flag = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetDTCSuppression(1u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDTCSuppression(1u, &flag));
    TEST_ASSERT_TRUE(flag);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDTCSuppression(0u, NULL_PTR));
#endif
    suppression(E_OK, FALSE);
    set_filter(PRIMARY, 0u);
    next_dtc(0x100u, 0x50u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    suppression(E_OK, TRUE);
    dtc_count(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTCAndSeverity(
                                      0u, &code, &status, &severity, &unit));
    TEST_ASSERT_EQUAL_UINT32(0xfffffeu, code);
    no_dtc(DEM_NO_SUCH_ELEMENT);
    attributes(DEM_WRONG_DTC, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetStatusOfDTC(0u, &status));
    TEST_ASSERT_EQUAL_UINT8(0x50u, status);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_SelectFreezeFrameData(0u, 1u));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_SelectExtendedDataRecord(0u, 1u));

    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(1u, &status));
    TEST_ASSERT_BITS(1u, 1u, status);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCOfEvent(2u, 1u, &code));
    TEST_ASSERT_EQUAL_UINT32(VOLTAGE, code);
    dtc(SERVICE, 0u);
    suppression(E_OK, FALSE);
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &status));
    TEST_ASSERT_BITS(9u, 9u, status);
    dtc_count(3u);
    no_dtc(DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    suppression(DEM_BUSY, TRUE);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_SetDTCSuppression(0u, FALSE));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
    select_code(PRIMARY, VOLTAGE);
    suppression(E_OK, TRUE);
    event(1u, 0x50u);
    Dem_Shutdown();
    boot();
    select_code(PRIMARY, VOLTAGE);
    suppression(E_OK, FALSE);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */

static void test_selection_result(void)
{
#ifdef AOSAR_DEM_ONLY_CLEAR_ALL_DTCS
    const Std_ReturnType single = DEM_WRONG_DTC;
#else
    const Std_ReturnType single = E_OK;
#endif /* defined(AOSAR_DEM_ONLY_CLEAR_ALL_DTCS) */
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    selection_result(E_NOT_OK, E_NOT_OK);
#endif
    Dem_Init(NULL_PTR);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    selection_result(DEM_WRONG_DTC, DEM_WRONG_DTC);
#endif
    select_code(SERVICE, UNMAPPED);
    selection_result(E_OK, single);
    select_code(SERVICE, 0x100u);
    selection_result(DEM_WRONG_DTC, DEM_WRONG_DTC);
    select_code(7u, VOLTAGE);
    selection_result(DEM_WRONG_DTCORIGIN, DEM_WRONG_DTCORIGIN);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectDTC(0u, VOLTAGE, 0u, PRIMARY));
    selection_result(DEM_WRONG_DTC, DEM_WRONG_DTC);

    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    set_filter(PRIMARY, 0u);
    next_dtc(0x100u, 0x50u);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDTCSelectionResult(1u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetDTCSelectionResultForClearDTC(1u));
#endif
    selection_result(E_OK, single);
    TEST_ASSERT_EQUAL_UINT8((single == E_OK) ? DEM_BUSY : DEM_WRONG_DTC,
                            Dem_ClearDTC(0u));
    selection_result(E_OK, single);
    next_dtc(VOLTAGE, 0x50u);
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    selection_result(E_OK, E_OK);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    selection_result(DEM_BUSY, DEM_BUSY);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    Dem_MainFunction();
    selection_result(E_OK, E_OK);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
    selection_result(E_OK, E_OK);
    Dem_Shutdown();
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    selection_result(E_NOT_OK, E_NOT_OK);
    boot();
    selection_result(DEM_WRONG_DTC, DEM_WRONG_DTC);
    Dem_Shutdown();
#endif
}

#ifdef AOSAR_DEM_ONLY_CLEAR_ALL_DTCS
static void test_clear_all_only(void)
{
    uint8 bits = 0u;
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    select_code(PRIMARY, VOLTAGE);
    /* Skipping the optional query must not bypass the limitation. */
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_ClearDTC(0u));
    selection_result(E_OK, DEM_WRONG_DTC);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_BITS(1u, 1u, bits);
    select_code(SERVICE, VOLTAGE);
    selection_result(E_OK, DEM_WRONG_DTC);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_ClearDTC(0u));
    Dem_MainFunction();
    dtc(SERVICE, 0x0fu);
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    dtc(SERVICE, 0u);
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_BITS(1u, 1u, bits);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    dtc(PRIMARY, 0x50u);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_ONLY_CLEAR_ALL_DTCS) */

static void test_snapshot_selection(void)
{
    uint8 data = 0x5au;
    uint16 size = 1u;
    uint32 total = 42u;
    Dem_Init(NULL_PTR);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_SelectFreezeFrameData(0u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SelectFreezeFrameData(1u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetSizeOfFreezeFrameSelection(0u, &total));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    select_code(7u, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTCORIGIN,
                            Dem_SelectFreezeFrameData(0u, 1u));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_SelectFreezeFrameData(0u, 1u));
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 1u));
    selection_result(E_OK, E_OK);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetSizeOfFreezeFrameSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(42u, total);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFreezeFrameData(0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 0xffu));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetSizeOfFreezeFrameSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(0u, total);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFreezeFrameData(0u, &data, &size));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFreezeFrameData(0u, NULL_PTR, &size));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFreezeFrameData(0u, &data, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetSizeOfFreezeFrameSelection(0u, NULL_PTR));
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFreezeFrameData(0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 0xffu));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_SelectFreezeFrameData(0u, 1u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetSizeOfFreezeFrameSelection(0u, &total));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT8(0x5au, data);
    TEST_ASSERT_EQUAL_UINT16(1u, size);
    Dem_Shutdown();
}

static void test_record_selection(void)
{
    uint8 data = 0x5au;
    uint16 size = 1u;
    uint32 total = 42u;
    Dem_Init(NULL_PTR);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC,
                            Dem_SelectExtendedDataRecord(0u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SelectExtendedDataRecord(1u, 1u));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    select_code(7u, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTCORIGIN,
                            Dem_SelectExtendedDataRecord(0u, 1u));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC,
                            Dem_SelectExtendedDataRecord(0u, 1u));
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0u));
    selection_result(E_OK, E_OK);
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(42u, total);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextExtendedDataRecord(0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xffu));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(0u, total);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextExtendedDataRecord(0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(0x5au, data);
    TEST_ASSERT_EQUAL_UINT16(1u, size);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextExtendedDataRecord(0u, NULL_PTR, &size));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextExtendedDataRecord(0u, &data, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, NULL_PTR));
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextExtendedDataRecord(0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 1u));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_SelectExtendedDataRecord(0u, 1u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    Dem_Shutdown();
}

static void test_selection(void)
{
    uint8 bits = 0x55u;
    uint32 value = 0u;
    Dem_Init(NULL_PTR);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_ClearDTC(0u));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCOfEvent(65535u, 1u, &value));
    TEST_ASSERT_EQUAL_UINT32(VOLTAGE, value);
    TEST_ASSERT_EQUAL_UINT8(0x0au, Dem_GetDTCOfEvent(21u, 1u, &value));
    TEST_ASSERT_EQUAL_UINT8(DEM_E_NO_DTC_AVAILABLE,
                            Dem_GetDTCOfEvent(1u, 0u, &value));
    TEST_ASSERT_EQUAL_UINT32(VOLTAGE, value);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCOfEvent(11u, 1u, &value));
    TEST_ASSERT_EQUAL_UINT32(256u, value);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCOfEvent(13u, 1u, &value));
    TEST_ASSERT_EQUAL_UINT32(0xfffffeu, value);
    select_code(SERVICE, UNMAPPED);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x55u, bits);
    select_code(PRIMARY, VOLTAGE);
    select_code(SERVICE, 0x100u);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_ClearDTC(0u));
    select_code(7u, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTCORIGIN, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTCORIGIN, Dem_ClearDTC(0u));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x55u, bits);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    Dem_MainFunction();
    dtc(SERVICE, 0u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetDTCStatusAvailabilityMask(0u, &bits, SERVICE));
    TEST_ASSERT_EQUAL_UINT8(0x0fu, bits);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventConfirmationThresholdCounter(2u, 2u));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventUdsStatus(3u, &bits));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventUdsStatus(1u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetCycleQualified(7u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetDTCStatusAvailabilityMask(0u, &bits, 7u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetStatusOfDTC(1u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x0fu, bits);
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    Dem_Shutdown();
}

static void test_threshold_order(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 3u));
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0x27u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 3u));
    Dem_MainFunction();
    event(1u, 0x2fu);
    clear(PRIMARY, VOLTAGE);
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 3u));
    Dem_Shutdown();
    boot();
    event(1u, 0x2fu);
    Dem_Shutdown();
}

#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
static void condition(uint8 id, boolean fulfilled)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEnableCondition(id, fulfilled));
}

#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
static uint8 reasons[5];
static unsigned notifications;

static Std_ReturnType notified(unsigned slot, Dem_InitMonitorReasonType reason)
{
    ++notifications;
    reasons[slot] = reason;
    if (reason == DEM_INIT_MONITOR_CLEAR) {
        TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    }
    /* SWS_Dem_00003. This must neither veto nor repeat a clear. */
    return E_NOT_OK;
}

Std_ReturnType App_DemInitMonitorForLow(Dem_InitMonitorReasonType reason)
{
    return notified(0u, reason);
}

Std_ReturnType App_DemInitMonitorForHigh(Dem_InitMonitorReasonType reason)
{
    return notified(1u, reason);
}

Std_ReturnType App_DemInitMonitorForBus(Dem_InitMonitorReasonType reason)
{
    return notified(2u, reason);
}

Std_ReturnType App_DemInitMonitorForLocal(Dem_InitMonitorReasonType reason)
{
    return notified(3u, reason);
}

Std_ReturnType App_DemInitMonitorForService(Dem_InitMonitorReasonType reason)
{
    return notified(4u, reason);
}

static void check_reasons(uint8 low, uint8 high, uint8 bus, uint8 local,
                          uint8 service)
{
    const uint8 expected[] = { low, high, bus, local, service };
    unsigned count = 0u;
    for (unsigned i = 0u; i < sizeof(expected); ++i) {
        if (expected[i] != 0u) {
            ++count;
        }
    }
    TEST_ASSERT_EQUAL_UINT(count, notifications);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, reasons, sizeof(expected));
    (void)memset(reasons, 0, sizeof(reasons));
    notifications = 0u;
}

#ifdef AOSAR_DEM_MONITOR_CHANGE_COUNT
#include "monitor_changes.h"
#endif /* defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) */

static void test_init_edges(void)
{
    Dem_Init(NULL_PTR);
#ifdef TEST_NULL_INIT
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEnableCondition(0u, TRUE));
    check_reasons(0u, 0u, 0u, 0u, 0u);
    return;
#endif /* defined(TEST_NULL_INIT) */
    condition(31u, FALSE);
    condition(0u, TRUE);
    condition(0u, TRUE);
    check_reasons(0u, 0u, 0u, 0u, 0u);
    Dem_MainFunction();
    /* Event 1 still needs bit 31. Events 11 and 65535 need only bit 0. */
    check_reasons(0u, 0u, 3u, 0u, 3u);
    condition(31u, TRUE);
    condition(31u, TRUE);
    Dem_MainFunction();
    check_reasons(3u, 0u, 0u, 3u, 0u);
    condition(0u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCSetting(0u));
    Dem_MainFunction();
    check_reasons(0u, 0u, 0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
    condition(1u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCSetting(0u));
    Dem_MainFunction();
#ifdef AOSAR_DEM_DTC_SETTING_EXEMPT_MASK
    check_reasons(3u, 3u, 3u, 0u, 0u);
#else
    check_reasons(3u, 3u, 3u, 0u, 3u);
#endif /* defined(AOSAR_DEM_DTC_SETTING_EXEMPT_MASK) */
    Dem_MainFunction();
    check_reasons(0u, 0u, 0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    Dem_Shutdown();
}

static void test_init_priority(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_Init(NULL_PTR);
    check_reasons(0u, 0u, 0u, 0u, 0u);
    Dem_MainFunction();
    check_reasons(2u, 2u, 0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    condition(0u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_RestartOperationCycle(7u));
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    /* Both combined members and the bus clear. Only the qualified user
     * event restarts. No callback is bound to primary event 13. */
    check_reasons(1u, 1u, 1u, 0u, 2u);
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    Dem_MainFunction();
    check_reasons(0u, 0u, 0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    check_reasons(0u, 0u, 0u, 0u, 1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_Shutdown();
    check_reasons(0u, 0u, 2u, 2u, 0u);
    boot();
    Dem_MainFunction();
    check_reasons(0u, 0u, 0u, 0u, 0u);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */

static void test_enable_groups(void)
{
    /* Condition zero starts false, even for early volatile reports. */
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(11u, DEM_EVENT_STATUS_FAILED));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEnableCondition(0u, TRUE));
#endif
    Dem_Init(NULL_PTR);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEnableCondition(32u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEnableCondition(255u, FALSE));
#endif
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventStatus(
        65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED));
    Dem_MainFunction();
    monitor(1u, 2u);
    monitor(11u, 2u);
    event(1u, 0x50u);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    /* An empty mask accepts reports. A sibling has its own group. */
    report(13u, DEM_EVENT_STATUS_PASSED);
    monitor(13u, 0u);
    condition(1u, TRUE);
    report(2u, DEM_EVENT_STATUS_FAILED);
    condition(1u, FALSE);
    Dem_MainFunction();
    event(2u, 0x2fu);
    event(1u, 0x50u);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(2u, DEM_EVENT_STATUS_PASSED));

    /* Event 1 needs both zero and 31. Neither control overrides the other. */
    condition(31u, FALSE);
    condition(0u, TRUE);
    condition(0u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
    condition(31u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(2u, DEM_EVENT_STATUS_PASSED));
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0x27u);
    Dem_Shutdown();
    boot();
    event(1u, 0x27u);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_PASSED));
#ifdef AOSAR_DEM_DTC_SETTING_EXEMPT_MASK
    counter(1u, 127);
#else
    counter(1u, 0);
#endif
    Dem_Shutdown();
}

static void test_condition_progress(void)
{
    Dem_Init(NULL_PTR);
    condition(0u, TRUE);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    counter(1u, 42);
    counter(11u, 50);
    condition(0u, FALSE);
    condition(0u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_PREPASSED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(11u, DEM_EVENT_STATUS_PREFAILED));
    Dem_MainFunction();
    Dem_MainFunction();
    condition(0u, TRUE);
    Dem_MainFunction();
    monitor(11u, 2u);
#ifdef AOSAR_DEM_DTC_SETTING_EXEMPT_MASK
    counter(1u, 42);
    counter(11u, 0);
#else
    counter(1u, 0);
    counter(11u, 50);
#endif
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
#ifdef AOSAR_DEM_DTC_SETTING_EXEMPT_MASK
    counter(1u, 84);
    counter(11u, 50);
#else
    counter(1u, 42);
    counter(11u, 101);
#endif
    Dem_Shutdown();
}

static void test_condition_dtr(void)
{
    Dem_DebouncingStateType state = 0xffu;
    Dem_Init(NULL_PTR);
    /* Unmapped event 21 has a FREEZE counter and needs only bit 31. */
    report(21u, DEM_EVENT_STATUS_FAILED);
    condition(31u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDebouncingOfEvent(21u, &state));
    TEST_ASSERT_EQUAL_UINT8(0x0au, state);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(21u, DEM_EVENT_STATUS_PASSED));
    condition(31u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDebouncingOfEvent(21u, &state));
    TEST_ASSERT_EQUAL_UINT8(0x1au, state);
    report(21u, DEM_EVENT_STATUS_PASSED);
    condition(31u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDebouncingOfEvent(21u, &state));
    TEST_ASSERT_EQUAL_UINT8(0x08u, state);
    condition(31u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDebouncingOfEvent(21u, &state));
    TEST_ASSERT_EQUAL_UINT8(0x18u, state);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */

static void test_dtc_setting(void)
{
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_DisableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_EnableDTCSetting(0u));
#endif
    Dem_Init(NULL_PTR);
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    set_filter(PRIMARY, 0u);
    next_dtc(0x100u, 0x50u);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_DisableDTCSetting(1u));
#endif
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    counter(1u, 42);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_EnableDTCSetting(1u));
#endif
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(2u, DEM_EVENT_STATUS_PASSED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(11u, DEM_EVENT_STATUS_PREFAILED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetWIRStatus(1u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    /* The monitor without a memory mapping is outside this client set. */
    report(21u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    monitor(1u, 2u);
    monitor(2u, 2u);
    monitor(11u, 2u);
    monitor(21u, 1u);
    event(1u, 0x50u);
    event(2u, 0x50u);
    next_dtc(VOLTAGE, 0x50u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDTCSelectionResult(0u));
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_ResetEventDebounceStatus(1u, DEM_DEBOUNCE_STATUS_RESET));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    Dem_MainFunction();
    counter(1u, 0);

#ifdef AOSAR_DEM_DTC_SETTING_EXEMPT_MASK
    /* User origin 0x107 has memory index one, despite its sparse ID. */
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    dtc(SERVICE, 0x0fu);
#else
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetEventStatus(65535u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetEventStatus(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED));
    dtc(SERVICE, 0u);
#endif
    dtc(PRIMARY, 0x50u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCSetting(0u));
    /* A report accepted before disabling still commits exactly once. */
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_PASSED));
    Dem_MainFunction();
    event(1u, 0x27u);
    monitor(1u, 1u);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    event(1u, 0x50u);
    Dem_Shutdown();
    boot();
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0x27u);
    Dem_Shutdown();
}

#ifdef AOSAR_DEM_ONLY_CLEAR_ALL_DTCS
static void test_setting_progress(void)
{
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    counter(1u, 42);
    counter(11u, 50);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
    Dem_MainFunction();
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCSetting(0u));
    Dem_MainFunction();
#ifdef AOSAR_DEM_DTC_SETTING_EXEMPT_MASK
    /* This variant swaps both debounce class policies. */
    counter(1u, 42);
    counter(11u, 0);
#else
    counter(1u, 0);
    counter(11u, 50);
#endif
    monitor(11u, 2u);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
#ifdef AOSAR_DEM_DTC_SETTING_EXEMPT_MASK
    counter(1u, 84);
    counter(11u, 50);
#else
    counter(1u, 42);
    counter(11u, 101);
#endif
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_ONLY_CLEAR_ALL_DTCS) */

static void test_event_reset(void)
{
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventStatus(1u));
#endif
    Dem_Init(NULL_PTR);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventStatus(3u));
#endif
    report(1u, DEM_EVENT_STATUS_FAILED);
    /* An earlier completed report is already ahead of the request. */
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventStatus(1u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventStatus(1u));
    restart(0u);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    const unsigned before = writes;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    event(1u, 0x65u);
    counter(1u, 42);
    monitor(1u, 3u);
    Dem_MainFunction();
    event(1u, 0x64u);
    dtc(PRIMARY, 0x64u);
    counter(1u, 0);
    monitor(1u, 3u);
    TEST_ASSERT_EQUAL_UINT(before, writes);

    /* Apply progress reset before a later report, not over that report. */
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    counter(1u, 42);
    event(1u, 0x64u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventStatus(1u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventStatus(1u));
    counter(1u, -128);
    Dem_Shutdown();
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventStatus(1u));
#endif
}

static void test_reset_before_expiry(void)
{
    Dem_Init(NULL_PTR);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_MainFunction();
    counter(11u, 101);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(11u));
    Dem_MainFunction();
    counter(11u, 0);
    monitor(11u, 2u);
    event(11u, 0x50u);

    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    restart(0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    Dem_Shutdown();
    boot();
    event(1u, 0x64u);
    monitor(1u, 2u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0x2fu);
    Dem_Shutdown();
}

static void test_monitor_history(void)
{
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_FAILED);
    /* UDS processing is pending, but the monitor was already tested. */
    event(1u, 0x50u);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetMonitorStatus(1u));
    counter(1u, 127);
    Dem_MainFunction();
    event(1u, 0x27u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetMonitorStatus(1u));
    Dem_MainFunction();
    monitor(1u, 3u);
    event(1u, 0x65u);

    report(1u, DEM_EVENT_STATUS_PREFAILED);
    counter(1u, 42);
    const unsigned before = writes;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetMonitorStatus(1u));
    monitor(1u, 2u);
    counter(1u, 0);
    restart(0u);
    monitor(1u, 2u);
    event(1u, 0x65u);
    dtc(PRIMARY, 0x65u);
    TEST_ASSERT_EQUAL_UINT(before, writes);

    /* Initialization still derives monitor state from stored UDS history. */
    Dem_Shutdown();
    boot();
    monitor(1u, 3u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetMonitorStatus(1u));
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0x2fu);
    monitor(1u, 1u);
    Dem_Shutdown();
}

static void test_progress(void)
{
    boolean qualified = FALSE;
    Dem_Init(NULL_PTR);
    report(13u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_MainFunction();
    event(13u, 0x50u);
    Dem_MainFunction();
    event(13u, 0x27u);
    restart(0u);
    event(13u, 0x27u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    boot();
    event(1u, 0x27u);
    monitor(1u, 1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetCycleQualified(255u, &qualified));
    TEST_ASSERT_TRUE(qualified);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(1u, 0x27u);
    restart(0u);
    event(13u, 0x65u);
    counter(13u, 0);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetCycleQualified(255u, &qualified));
    TEST_ASSERT_FALSE(qualified);
    report(13u, DEM_EVENT_STATUS_FAILED);
    restart(255u);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(13u, 0x2fu);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    Dem_MainFunction();
    event(1u, 0x6du);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 255u));
    Dem_Shutdown();
    boot();
    event(1u, 0x6du);
    TEST_ASSERT_EQUAL_UINT8(255u, block[HISTORY + 4u]);
    for (unsigned i = 1u; i < 255u; ++i) {
        report(21u, DEM_EVENT_STATUS_FAILED);
        restart(7u);
        event(21u, 0x65u);
    }
    report(21u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    event(21u, 0x2fu);
    Dem_Shutdown();
}

/* Every invalid row must discard the complete record, even with a valid
 * CRC and a previously qualified counter at the beginning of the image. */
static void test_repair(void)
{
    static const uint8 offsets[] = {
        CYCLES,        CYCLES + 1u,   CYCLES + 5u,   HISTORY + 30u,
        HISTORY + 32u, HISTORY + 33u, HISTORY + 34u, AOSAR_DEM_NVM_RECORD - 4u,
#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT
        FIRST,         FIRST + 1u,
#endif /* defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT) */
    };
    uint8 valid[sizeof(block)];
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    Dem_Shutdown();
    (void)memcpy(valid, block, sizeof(block));
    for (size_t i = 0u; i < sizeof(offsets); ++i) {
        (void)memcpy(block, valid, sizeof(block));
        const uint8 offset = offsets[i];
        const boolean flipSecond = (i == 2u) || (offset >= FIRST);
        block[offset] = (uint8)(block[offset] ^ (flipSecond ? 2u : 1u));
        status_crc(block);
        boot();
        event(1u, 0x50u);
        boolean qualified = TRUE;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetCycleQualified(255u, &qualified));
        TEST_ASSERT_FALSE(qualified);
        counter(1u, 0);
        const unsigned before = writes;
        Dem_Shutdown();
        TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
        boot();
        Dem_Shutdown();
        TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
    }
}

static void test_retry(void)
{
    uint8 frozen[sizeof(block)];
    Dem_Init(NULL_PTR);
    report(11u, DEM_EVENT_STATUS_FAILED);
    fail = TRUE;
    Dem_MainFunction();
#ifdef AOSAR_DEM_COUNTER_FDC
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(0x2fu, attempted[HISTORY + 12u]);
    TEST_ASSERT_EQUAL_UINT8(0u, block[0]);
#else
    TEST_ASSERT_EQUAL_UINT(0u, writes);
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
    const unsigned before = writes;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
    (void)memcpy(frozen, attempted, sizeof(frozen));
    TEST_ASSERT_EQUAL_UINT8(0x6du, frozen[HISTORY + 12u]);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(11u, DEM_EVENT_STATUS_PASSED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_RestartOperationCycle(0u));
    Dem_PreInit();
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    for (unsigned i = 0u; i < 2u; ++i) {
        Dem_MainFunction();
        Dem_Shutdown();
        TEST_ASSERT_EQUAL_UINT8_ARRAY(frozen, attempted, sizeof(frozen));
        TEST_ASSERT_EQUAL_UINT8(0u, block[0]);
    }
    fail = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(before + 4u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(frozen, block, sizeof(block));
    boot();
    event(11u, 0x6du);
    report(11u, DEM_EVENT_STATUS_PASSED);
    Dem_Shutdown();
    Dem_PreInit();
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    monitor(11u, 1u);
    event(11u, 0x2cu);
    Dem_MainFunction();
    event(11u, 0x2fu);
    Dem_Shutdown();
}

#ifdef AOSAR_DEM_COUNTER_FDC
/* A preliminary crossing can persist counters without reporting TF. */
static void test_preliminary(void)
{
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, block[FIRST]);
    TEST_ASSERT_EQUAL_UINT8(1u, block[FIRST + 1u]);
    TEST_ASSERT_EQUAL_UINT8(2u, block[16u]);
    event(1u, 0x50u);
    event(11u, 0x50u);
    Dem_Shutdown();
    boot();
    counter(1u, 84);
    counter(11u, 0);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    event(1u, 0x27u);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    Dem_Shutdown();
}
#elif defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT)
/* The initialization and first-occurrence writes have opposite results.
 * Do not poll between jobs. The later one must not mask the earlier one. */
static void test_first_after_initialization(void)
{
    for (uint32 i = 0u; i < 2u; ++i) {
        const boolean reject = i == 0u;
        writes = 0u;
        Dem_PreInit();
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
        report(11u, DEM_EVENT_STATUS_FAILED);
        Dem_Init(NULL_PTR);
        monitor(11u, DEM_MONITOR_STATUS_TF);
        report(1u, DEM_EVENT_STATUS_FAILED);
        fail = reject;
        NvM_MainFunction();
        TEST_ASSERT_EQUAL_UINT(1u, writes);
        TEST_ASSERT_EQUAL_UINT8(0x50u, attempted[HISTORY + 12u]);
        TEST_ASSERT_EQUAL_UINT8(0x50u, attempted[HISTORY + 2u]);
        TEST_ASSERT_EQUAL_UINT8(0u, attempted[FIRST]);
        fail = !reject;
        Dem_MainFunction();
        TEST_ASSERT_EQUAL_UINT(2u, writes);
        TEST_ASSERT_EQUAL_UINT8(1u, attempted[FIRST]);
        TEST_ASSERT_EQUAL_UINT8(0x27u, attempted[HISTORY + 2u]);
        TEST_ASSERT_EQUAL_UINT8(0x50u, attempted[HISTORY + 12u]);
        TEST_ASSERT_EQUAL_UINT8(reject ? E_NOT_OK : E_OK,
                                Dem_InitAllNvmBlocksGetResult());
        TEST_ASSERT_EQUAL_UINT8(reject ? 1u : 0u, block[FIRST]);
        TEST_ASSERT_EQUAL_UINT8(0x50u, block[HISTORY + 12u]);
        event(11u, 0x2fu);
        fail = FALSE;
        Dem_Shutdown();
        TEST_ASSERT_EQUAL_UINT(3u, writes);
        TEST_ASSERT_EQUAL_UINT8(0x2fu, block[HISTORY + 12u]);
        TEST_ASSERT_EQUAL_UINT8(1u, block[FIRST]);
    }
}

/* With neither main function scheduled, shutdown must first finish the
 * defaults, then write the first DTC alone. Reject only the final save. */
static void test_shutdown_after_initialization(void)
{
    uint8 frozen[sizeof(block)];
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    rejectWrite = 3u;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, block[FIRST]);
    TEST_ASSERT_EQUAL_UINT8(0x27u, block[HISTORY + 2u]);
    TEST_ASSERT_EQUAL_UINT8(0x50u, block[HISTORY + 12u]);
    TEST_ASSERT_EQUAL_UINT8(0x2fu, attempted[HISTORY + 12u]);
    (void)memcpy(frozen, attempted, sizeof(frozen));
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(4u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(frozen, block, sizeof(block));
    boot();
    event(1u, 0x27u);
    event(11u, 0x2fu);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(4u, writes);
}

static void test_first(void)
{
    Dem_Init(NULL_PTR);
    report(11u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    /* An internal FDC notification alone cannot confirm the service DTC. */
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    event(65535u, 0x50u);
    monitor(65535u, DEM_MONITOR_STATUS_TNCTOC);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, block[FIRST]);
    TEST_ASSERT_EQUAL_UINT8(0u, block[CYCLES + 5u]);
    TEST_ASSERT_EQUAL_UINT8(0x27u, block[HISTORY + 2u]);
    TEST_ASSERT_EQUAL_UINT8(0x50u, block[HISTORY + 12u]);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, block[FIRST + 1u]);
    TEST_ASSERT_EQUAL_UINT8(0x50u, block[HISTORY + 7u]);
    TEST_ASSERT_EQUAL_UINT8(0x2fu, block[HISTORY + 32u]);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    boot();
    event(11u, 0x2fu);
    event(2u, 0x2fu);
    clear(PRIMARY, VOLTAGE);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(4u, writes);
    TEST_ASSERT_EQUAL_UINT8(0x50u, block[HISTORY + 7u]);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(4u, writes);
}

static void test_rollback(void)
{
    Dem_Init(NULL_PTR);
    fail = TRUE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    fail = FALSE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT8(0u, block[FIRST]);
    TEST_ASSERT_EQUAL_UINT8(0x50u, block[HISTORY + 2u]);
#if (AOSAR_DEM_NVM_COUNT) > 0u
    TEST_ASSERT_EQUAL_UINT8(0u, block[16u]);
#endif /* (AOSAR_DEM_NVM_COUNT) > 0u */
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    boot();
    event(1u, 0x27u);
    event(65535u, 0x2fu);
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */

#endif /* STATUS_BYTES == 112u */

static void occupancy(uint16 origin, uint8 count)
{
    uint8 entries = 0xffu;
    boolean overflow = TRUE;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetNumberOfEventMemoryEntries(0u, origin, &entries));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetEventMemoryOverflow(0u, origin, &overflow));
    TEST_ASSERT_EQUAL_UINT8(count, entries);
    TEST_ASSERT_FALSE(overflow);
}

/* Compare every byte, including the layout-specific tail and CRC, with
 * the clean image produced at first startup. */
static void test_initialize_status(void)
{
    uint8 cleanImage[sizeof(block)];
    Dem_Init(NULL_PTR);
    Dem_Shutdown();
    (void)memcpy(cleanImage, block, sizeof(block));
    boot();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    TEST_ASSERT_NOT_EQUAL(0, memcmp(cleanImage, block, sizeof(block)));
    const unsigned before = writes;
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_InitAllNvmBlocksGetResult());
    occupancy(PRIMARY, 0u);
    occupancy(SERVICE, 0u);
    event(1u, 0x50u);
    event(65535u, 0x50u);
    boolean qualified = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetCycleQualified(255u, &qualified));
    TEST_ASSERT_FALSE(qualified);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(cleanImage, block, sizeof(block));
    Dem_Shutdown();
    boot();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
}

static void test_memory(void)
{
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    uint8 count = 17u;
    boolean flag = TRUE;
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetNumberOfEventMemoryEntries(0u, PRIMARY, &count));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetEventMemoryOverflow(0u, PRIMARY, &flag));
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    Dem_Init(NULL_PTR);
    occupancy(PRIMARY, 0u);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetEventMemoryOverflow(1u, PRIMARY, &flag));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetEventMemoryOverflow(0u, 7u, &flag));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetEventMemoryOverflow(0u, PRIMARY, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetNumberOfEventMemoryEntries(1u, PRIMARY, &count));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNumberOfEventMemoryEntries(0u, 7u, &count));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_GetNumberOfEventMemoryEntries(0u, SERVICE, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(17u, count);
    TEST_ASSERT_TRUE(flag);
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    report(2u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    report(13u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(21u, DEM_EVENT_STATUS_FAILED);
    occupancy(SERVICE, 0u);
    Dem_MainFunction();
    occupancy(PRIMARY, 3u);
    occupancy(SERVICE, 1u);
    Dem_Shutdown();
    boot();
    occupancy(PRIMARY, 3u);
    occupancy(SERVICE, 1u);
    clear(PRIMARY, VOLTAGE);
    occupancy(PRIMARY, 2u);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    occupancy(PRIMARY, 0u);
    occupancy(SERVICE, 1u);
    Dem_Shutdown();
    boot();
    occupancy(PRIMARY, 0u);
    occupancy(SERVICE, 1u);
    /* The unassigned failure survives both clears. Only persistent
     * debounce progress also survives the two restarts. */
    event(21u, 0x27u);
    counter(21u, (AOSAR_DEM_NVM_COUNT > 0u) ? 127 : 0);
    Dem_Shutdown();
}

/* Com and CanSM share event 1. Neither preliminary report alone
 * is enough to qualify this fault. */

static void test_bus(void)
{
    Dem_Init(NULL_PTR);
    PduR_Init(NULL_PTR);
    LSduR_Init(NULL_PTR);
    Com_Init(NULL_PTR);
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    CanSM_Init(NULL_PTR);
    CanSM_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanSM_RequestComMode(0u, COMM_FULL_COMMUNICATION));
    CanSM_MainFunction();
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(ComConf_ComIPdu_Command));
    for (unsigned i = 0u; i < 6u; ++i) {
        Com_MainFunctionTx_Host();
    }
    counter(1u, 84);
    Dem_MainFunction();
    event(1u, 0x50u);
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(0u));
    CanSM_MainFunction();
    monitor(1u, 1u);
    event(1u, 0x50u);
    Dem_MainFunction();
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
    const uint8 expected = 0xa7u;
#else
    const uint8 expected = 0x27u;
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
    event(1u, expected);
    dtc(PRIMARY, expected);
    event(2u, 0x50u);
    Dem_Shutdown();
    boot();
    event(1u, expected);
    Dem_Shutdown();
}

#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
#include "clear_notifications.h"
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */

#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
#include "dtc_changes.h"

#if !defined(AOSAR_DEM_GENERAL_UDS_CHANGE) && \
    !defined(AOSAR_DEM_UDS_CHANGE_COUNT)
static void test_primary_changes(void)
{
    Dem_Init(NULL_PTR);
#ifdef TEST_NULL_DTC_CHANGE
    TEST_ASSERT_EQUAL_UINT8(0xffu, Dem_GetTranslationType(0u));
    no_more_dtc();
    return;
#endif /* defined(TEST_NULL_DTC_CHANGE) */
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    report(21u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    no_more_dtc();
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    no_more_dtc();
    Dem_MainFunction();
    expect_change_dtc(VOLTAGE, 0x50u, 0x27u);
#if (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON
    expect_change_dtc(VOLTAGE, 0x27u, 0x2fu);
#endif /* (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON */
    no_more_dtc();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
#if (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON
    dtc(PRIMARY, 0x0fu);
#else
    dtc(PRIMARY, 0x07u);
#endif /* (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON */
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    no_more_dtc();
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
#if (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON
    expect_change_dtc(VOLTAGE, 0x2fu, 0x50u);
#else
    expect_change_dtc(VOLTAGE, 0x27u, 0x50u);
#endif /* (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON */
    no_more_dtc();
    Dem_Shutdown();
}
#endif /* DTC notifications without event callbacks */
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */

#if defined(AOSAR_DEM_GENERAL_UDS_CHANGE) || defined(AOSAR_DEM_UDS_CHANGE_COUNT)
#include "uds_changes.h"

#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
static void test_uds_lamps(void)
{
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    expect_uds(1u, 0x50u, 0xa7u);
    /* Automatic WIR keeps the published bit set across both requests. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, TRUE));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, FALSE));
    Dem_MainFunction();
    no_more_uds();
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    expect_uds(1u, 0xa7u, 0x50u);
    report(11u, DEM_EVENT_STATUS_FAILED);
    restart(7u);
    expect_uds(11u, 0x50u, 0x2fu);
    expect_uds(11u, 0x2fu, 0x6du);
    report(11u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    expect_uds(11u, 0x6du, 0x2cu);
    report(1u, DEM_EVENT_STATUS_PASSED);
    restart(0u);
    expect_uds(1u, 0x50u, 0u);
    expect_uds(11u, 0x2cu, 0x04u);
    expect_uds(1u, 0u, 0x40u);
    no_more_uds();
#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
    expect_change_dtc(VOLTAGE, 0x50u, 0xa7u);
    expect_change_dtc(VOLTAGE, 0xa7u, 0x50u);
    expect_change_dtc(0x100u, 0x50u, 0x2fu);
    expect_change_dtc(0x100u, 0x2fu, 0x6du);
    expect_change_dtc(0x100u, 0x6du, 0x2cu);
    expect_change_dtc(0x100u, 0x2cu, 0x04u);
    no_more_dtc();
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */
    Dem_Shutdown();
}
#else
static void test_uds_changes(void)
{
    Dem_Init(NULL_PTR);
#ifdef TEST_NULL_UDS
    TEST_ASSERT_EQUAL_UINT8(0xffu, Dem_GetTranslationType(0u));
    no_more_uds();
    return;
#endif /* defined(TEST_NULL_UDS) */
    report(1u, DEM_EVENT_STATUS_FAILED);
    monitor(1u, 1u);
    event(1u, 0x50u);
    no_more_uds();
    Dem_MainFunction();
    expect_uds(1u, 0x50u, 0x27u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    no_more_uds();
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    expect_uds(2u, 0x50u, 0x2fu);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    expect_uds(1u, 0x27u, 0x26u);
    /* The sibling still holds combined TF. WIR survives a clear. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, TRUE));
    Dem_MainFunction();
    expect_uds(1u, 0x26u, 0xa6u);
    no_more_uds();
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    expect_uds(1u, 0xa6u, 0xd0u);
    expect_uds(2u, 0x2fu, 0x50u);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    no_more_uds();
#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
    expect_change_dtc(VOLTAGE, 0x50u, 0x27u);
    expect_change_dtc(VOLTAGE, 0x27u, 0x2fu);
    expect_change_dtc(VOLTAGE, 0x2fu, 0xafu);
    expect_change_dtc(VOLTAGE, 0xafu, 0xd0u);
    no_more_dtc();
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */
    Dem_Shutdown();
}

#ifdef AOSAR_DEM_CLEAR_UNMAPPED_EVENTS
static void test_unmapped_clear(void)
{
    Dem_Init(NULL_PTR);
    report(21u, DEM_EVENT_STATUS_FAILED);
    report(65534u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(21u, TRUE));
    Dem_MainFunction();
    expect_uds(21u, 0x50u, 0xa7u);
    expect_uds(65534u, 0x50u, 0x2fu);
    clear(PRIMARY, VOLTAGE);
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    no_more_uds();
    monitor(21u, 1u);
    counter(21u, 127);
    select_code(PRIMARY, VOLTAGE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    select_code(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    Dem_MainFunction();
    event(21u, 0xa7u);
    event(65534u, 0x2fu);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    expect_uds(21u, 0xa7u, 0xd0u);
    expect_uds(65534u, 0x2fu, 0x50u);
    monitor(21u, 2u);
    monitor(65534u, 2u);
    counter(21u, 0);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    no_more_uds();
    no_more_dtc();
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_CLEAR_UNMAPPED_EVENTS) */

static void test_uds_order(void)
{
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    no_more_uds();
    Dem_MainFunction();
    /* Event status is not masked by the user memory's 0x0f DTC mask. */
    expect_uds(65535u, 0x50u, 0x2fu);
    report(1u, DEM_EVENT_STATUS_FAILED);
    restart(0u);
    expect_uds(1u, 0x50u, 0x27u);
    expect_uds(1u, 0x27u, 0x65u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    Dem_MainFunction();
    expect_uds(1u, 0x65u, 0x64u);
    no_more_uds();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetWIRStatus(1u, TRUE));
    fail = TRUE;
    Dem_Shutdown();
    expect_uds(1u, 0x64u, 0xe4u);
    no_more_uds();
    const unsigned before = writes;
    fail = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
    boot();
    no_more_uds();
#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
    expect_change_dtc(VOLTAGE, 0x50u, 0x27u);
    expect_change_dtc(VOLTAGE, 0x27u, 0x65u);
    expect_change_dtc(VOLTAGE, 0x65u, 0x64u);
    expect_change_dtc(VOLTAGE, 0x64u, 0xe4u);
    no_more_dtc();
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */
    Dem_Shutdown();
}
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
#endif /* Event UDS notifications */

/* Invalid DET probes must stop with code 70. */
int main(int argc, char **argv)
{
    if (argc == 2) {
        static const Det_HookType hooks[] = { &host_det_print };
        static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        Det_Init(&config);
        Det_Start();
        uint8 data = 0u;
        uint16 size = 1u;
        uint32 occurrence = 0u;
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
        if (strcmp(argv[1], "cold_condition") == 0) {
            return (int)Dem_SetEnableCondition(0u, TRUE);
        }
#endif
        if (strcmp(argv[1], "cold_setting_off") == 0) {
            return (int)Dem_DisableDTCSetting(0u);
        }
        if (strcmp(argv[1], "cold_setting_on") == 0) {
            return (int)Dem_EnableDTCSetting(0u);
        }
        if (strcmp(argv[1], "cold_event_reset") == 0) {
            return (int)Dem_ResetEventStatus(1u);
        }
        if (strcmp(argv[1], "cold_selection") == 0) {
            return (int)Dem_GetDTCSelectionResult(0u);
        }
        if (strcmp(argv[1], "cold_scope") == 0) {
            return (int)Dem_GetDTCSelectionResultForClearDTC(0u);
        }
        if (strcmp(argv[1], "cold_time") == 0) {
            return (int)Dem_GetDTCByOccurrenceTime(0u, 1u, &occurrence);
        }
        if (strcmp(argv[1], "cold_severity_mask") == 0) {
            return (int)Dem_GetDTCSeverityAvailabilityMask(0u, &data);
        }
        if (strcmp(argv[1], "cold_translation") == 0) {
            return (int)Dem_GetTranslationType(0u);
        }
        if (strcmp(argv[1], "cold_filter_record") == 0) {
            return (int)filter_record(1u);
        }
        if (strcmp(argv[1], "cold_record") == 0) {
            return (int)Dem_GetEventExtendedDataRecordEx(1u, 1u, &data, &size);
        }
        if (strcmp(argv[1], "cold") == 0) {
            return (int)Dem_RestartOperationCycle(0u);
        }
        setUp();
        Dem_Init(NULL_PTR);
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
        if (strcmp(argv[1], "condition_id") == 0) {
            return (int)Dem_SetEnableCondition(32u, FALSE);
        }
#endif
        if (strcmp(argv[1], "record") == 0) {
            return (int)Dem_GetEventExtendedDataRecordEx(1u, 0xf0u, &data,
                                                         &size);
        }
        if (strcmp(argv[1], "null_record") == 0) {
            return (int)Dem_GetEventExtendedDataRecordEx(1u, 1u, &data,
                                                         NULL_PTR);
        }
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
        if (strcmp(argv[1], "lamp") == 0) {
            Dem_IndicatorStatusType mode = DEM_INDICATOR_OFF;
            return (int)Dem_GetIndicatorStatus(1u, &mode);
        }
        if (strcmp(argv[1], "null_lamp") == 0) {
            return (int)Dem_GetIndicatorStatus(0u, NULL_PTR);
        }
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
        if (strcmp(argv[1], "lock_other") == 0) {
            select_code(PRIMARY, VOLTAGE);
            if (Dem_DisableDTCRecordUpdate(0u) != E_OK) {
                return 1;
            }
            select_code(SERVICE, VOLTAGE);
            return (int)Dem_DisableDTCRecordUpdate(0u);
        }
#ifdef AOSAR_DEM_DTC_SUPPRESSION
        if (strcmp(argv[1], "hide_missing") == 0) {
            return (int)Dem_SetDTCSuppression(0u, TRUE);
        }
        if (strcmp(argv[1], "hide_client") == 0) {
            return (int)Dem_SetDTCSuppression(1u, TRUE);
        }
        if (strcmp(argv[1], "hidden_missing") == 0) {
            boolean flag = FALSE;
            return (int)Dem_GetDTCSuppression(0u, &flag);
        }
        if (strcmp(argv[1], "hidden_null") == 0) {
            return (int)Dem_GetDTCSuppression(0u, NULL_PTR);
        }
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
        if (strcmp(argv[1], "setting_off_client") == 0) {
            return (int)Dem_DisableDTCSetting(1u);
        }
        if (strcmp(argv[1], "setting_on_client") == 0) {
            return (int)Dem_EnableDTCSetting(1u);
        }
        if (strcmp(argv[1], "event_reset_id") == 0) {
            return (int)Dem_ResetEventStatus(3u);
        }
        if (strcmp(argv[1], "selection_client") == 0) {
            return (int)Dem_GetDTCSelectionResult(1u);
        }
        if (strcmp(argv[1], "scope_client") == 0) {
            return (int)Dem_GetDTCSelectionResultForClearDTC(1u);
        }
        if (strcmp(argv[1], "selection_missing") == 0) {
            return (int)Dem_GetDTCSelectionResult(0u);
        }
        if (strcmp(argv[1], "scope_missing") == 0) {
            return (int)Dem_GetDTCSelectionResultForClearDTC(0u);
        }
        if (strcmp(argv[1], "lock_missing") == 0) {
            return (int)Dem_DisableDTCRecordUpdate(0u);
        }
        if (strcmp(argv[1], "unlock_client") == 0) {
            return (int)Dem_EnableDTCRecordUpdate(1u);
        }
        if (strcmp(argv[1], "severity") == 0) {
            return (int)Dem_GetSeverityOfDTC(&data, 0u);
        }
        if (strcmp(argv[1], "unit") == 0) {
            return (int)Dem_GetFunctionalUnitOfDTC(0u, &data);
        }
        if (strcmp(argv[1], "next_severity") == 0) {
            uint32 value = 0u;
            uint8 severity = 0u;
            uint8 unit = 0u;
            return (int)Dem_GetNextFilteredDTCAndSeverity(0u, &value, &data,
                                                          &severity, &unit);
        }
        if (strcmp(argv[1], "next_fdc") == 0) {
            uint32 value = 0u;
            sint8 fdc = 0;
            if (Dem_SetDTCFilter(0u, 0u, DEM_DTC_FORMAT_UDS, PRIMARY, FALSE, 0u,
                                 FALSE) != E_OK) {
                return 1;
            }
            return (int)Dem_GetNextFilteredDTCAndFDC(0u, &value, &fdc);
        }
        if (strcmp(argv[1], "time_client") == 0) {
            return (int)Dem_GetDTCByOccurrenceTime(1u, 1u, &occurrence);
        }
        if (strcmp(argv[1], "time_request") == 0) {
            return (int)Dem_GetDTCByOccurrenceTime(0u, 5u, &occurrence);
        }
        if (strcmp(argv[1], "time_null") == 0) {
            return (int)Dem_GetDTCByOccurrenceTime(0u, 1u, NULL_PTR);
        }
        if (strcmp(argv[1], "severity_mask_client") == 0) {
            return (int)Dem_GetDTCSeverityAvailabilityMask(1u, NULL_PTR);
        }
        if (strcmp(argv[1], "severity_mask_null") == 0) {
            return (int)Dem_GetDTCSeverityAvailabilityMask(0u, NULL_PTR);
        }
        if (strcmp(argv[1], "translation_client") == 0) {
            return (int)Dem_GetTranslationType(1u);
        }
        if (strcmp(argv[1], "record_filter_client") == 0) {
            return (int)Dem_SetDTCFilterByExtendedDataRecordNumber(1u, 1u, 1u);
        }
        if (strcmp(argv[1], "record_filter_format") == 0) {
            return (int)Dem_SetDTCFilterByExtendedDataRecordNumber(0u, 0u, 1u);
        }
        if (strcmp(argv[1], "record_filter_severity") == 0) {
            uint32 code = 0u;
            uint8 bits = 0u;
            uint8 unit = 0u;
            Dem_DTCSeverityType severity = 0u;
            if (filter_record(1u) != E_OK) {
                return 1;
            }
            return (int)Dem_GetNextFilteredDTCAndSeverity(
                0u, &code, &bits, &severity, &unit);
        }
        if (strcmp(argv[1], "dtc_filter_format") == 0) {
            return (int)Dem_SetDTCFilter(0u, 0u, 0u, PRIMARY, FALSE, 0u, FALSE);
        }
        if (strcmp(argv[1], "dtc_filter_origin") == 0) {
            return (int)Dem_SetDTCFilter(0u, 0u, 1u, 7u, FALSE, 0u, FALSE);
        }
        if (strcmp(argv[1], "dtc_filter_count") == 0) {
            return (int)Dem_GetNumberOfFilteredDTC(0u, &size);
        }
        if (strcmp(argv[1], "dtc_filter_next") == 0) {
            uint32 value = 0u;
            return (int)Dem_GetNextFilteredDTC(0u, &value, &data);
        }
        if (strcmp(argv[1], "filter_client") == 0) {
            return (int)Dem_SetFreezeFrameRecordFilter(1u, DEM_DTC_FORMAT_UDS);
        }
        if (strcmp(argv[1], "filter_count") == 0) {
            uint16 count = 0u;
            return (int)Dem_GetNumberOfFreezeFrameRecords(0u, &count);
        }
        if (strcmp(argv[1], "filter_next") == 0) {
            uint32 code = 0u;
            uint8 number = 0u;
            return (int)Dem_GetNextFilteredRecord(0u, &code, &number);
        }
        if (strcmp(argv[1], "frame_dtc") == 0) {
            return (int)Dem_SelectFreezeFrameData(0u, 1u);
        }
        if (strcmp(argv[1], "frame_size") == 0) {
            uint32 total = 0u;
            select_code(PRIMARY, VOLTAGE);
            return (int)Dem_GetSizeOfFreezeFrameSelection(0u, &total);
        }
        if (strcmp(argv[1], "frame_next") == 0) {
            uint8 data = 0u;
            uint16 size = 1u;
            select_code(PRIMARY, VOLTAGE);
            return (int)Dem_GetNextFreezeFrameData(0u, &data, &size);
        }
        if (strcmp(argv[1], "missing_dtc") == 0) {
            return (int)Dem_SelectExtendedDataRecord(0u, 1u);
        }
        if (strcmp(argv[1], "missing_size") == 0) {
            uint32 total = 0u;
            select_code(PRIMARY, VOLTAGE);
            return (int)Dem_GetSizeOfExtendedDataRecordSelection(0u, &total);
        }
        if (strcmp(argv[1], "missing_next") == 0) {
            uint8 data = 0u;
            uint16 size = 1u;
            select_code(PRIMARY, VOLTAGE);
            return (int)Dem_GetNextExtendedDataRecord(0u, &data, &size);
        }
        if (strcmp(argv[1], "missing") == 0) {
            return (int)Dem_ClearDTC(0u);
        }
        if (strcmp(argv[1], "late") == 0) {
            Dem_Shutdown();
            return (int)Dem_RestartOperationCycle(0u);
        }
        if (strcmp(argv[1], "cycle") == 0) {
            return (int)Dem_SetCycleQualified(7u);
        }
        if (strcmp(argv[1], "unknown") == 0) {
            return (int)Dem_SetCycleQualified(8u);
        }
        if (strcmp(argv[1], "origin") == 0) {
            uint8 mask = 0u;
            return (int)Dem_GetDTCStatusAvailabilityMask(0u, &mask, 7u);
        }
        if (strcmp(argv[1], "query") == 0) {
            boolean value = FALSE;
            return (int)Dem_GetCycleQualified(8u, &value);
        }
        if (strcmp(argv[1], "uds") == 0) {
            return (int)Dem_GetEventUdsStatus(1u, NULL_PTR);
        }
        if (strcmp(argv[1], "dtc") == 0) {
            return (int)Dem_GetStatusOfDTC(0u, NULL_PTR);
        }
        if (strcmp(argv[1], "overflow") == 0) {
            boolean flag = FALSE;
            return (int)Dem_GetEventMemoryOverflow(0u, 7u, &flag);
        }
        if (strcmp(argv[1], "entries") == 0) {
            return (int)Dem_GetNumberOfEventMemoryEntries(0u, PRIMARY,
                                                          NULL_PTR);
        }
        if (strcmp(argv[1], "threshold") == 0) {
            return (int)Dem_SetEventConfirmationThresholdCounter(1u, 0u);
        }
        uint32 value = 0u;
        return (int)Dem_GetDTCOfEvent(0u, 1u, &value);
    }
    UNITY_BEGIN();
#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
    RUN_TEST(test_clear_notifications);
    return UNITY_END();
#elif defined(AOSAR_DEM_GENERAL_UDS_CHANGE) || \
    defined(AOSAR_DEM_UDS_CHANGE_COUNT)
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
    RUN_TEST(test_uds_lamps);
#else
    RUN_TEST(test_uds_changes);
#ifdef TEST_NULL_UDS
    return UNITY_END();
#endif /* defined(TEST_NULL_UDS) */
    RUN_TEST(test_uds_order);
#ifdef AOSAR_DEM_CLEAR_UNMAPPED_EVENTS
    RUN_TEST(test_unmapped_clear);
#endif /* defined(AOSAR_DEM_CLEAR_UNMAPPED_EVENTS) */
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
    return UNITY_END();
#elif defined(AOSAR_DEM_DTC_CHANGE_COUNT)
    RUN_TEST(test_primary_changes);
    return UNITY_END();
#endif /* Clear, event or primary DTC notifications */
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
#ifdef AOSAR_DEM_MONITOR_CHANGE_COUNT
    RUN_TEST(test_monitor_changes);
#ifndef TEST_NULL_CHANGE
    RUN_TEST(test_changed_timers);
    RUN_TEST(test_changed_cycles);
#endif /* !defined(TEST_NULL_CHANGE) */
    return UNITY_END();
#endif /* defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) */
    RUN_TEST(test_init_edges);
#ifdef TEST_NULL_INIT
    return UNITY_END();
#endif /* defined(TEST_NULL_INIT) */
    RUN_TEST(test_init_priority);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
    RUN_TEST(test_enable_groups);
    RUN_TEST(test_condition_progress);
    RUN_TEST(test_condition_dtr);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */
#if (STATUS_BYTES != 112u)
    RUN_TEST(test_translation);
    RUN_TEST(test_supported_records);
#endif /* Standard and peak storage fixtures */
#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
    RUN_TEST(test_monitor_fdc);
#ifdef AOSAR_DEM_CURRENT_FDC
    RUN_TEST(test_current_fdc);
#endif /* defined(AOSAR_DEM_CURRENT_FDC) */
#ifdef AOSAR_DEM_FDC_MAXIMA
    RUN_TEST(test_fdc_maxima);
#ifdef AOSAR_DEM_NVM_FDC_BASE
    RUN_TEST(test_monitor_peak_restart);
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
    return UNITY_END();
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */
#ifdef TEST_FDC_LIMITS
#if (AOSAR_DEM_DTC_COUNT) == 5u
    RUN_TEST(test_fdc_pairs);
#endif /* Compact DTC table */
    RUN_TEST(test_fdc_limits);
    RUN_TEST(test_fdc_origins);
    return UNITY_END();
#endif /* defined(TEST_FDC_LIMITS) */
#if (STATUS_BYTES == 112u)
#ifdef AOSAR_DEM_NVM_AGING_COUNT
    if (Aosar_DemMemories[0].Trigger == AOSAR_DEM_TRIGGER_ON_CONFIRMED) {
        RUN_TEST(test_reset_limit);
        return UNITY_END();
    }
#endif
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_rejected_queries);
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
#ifndef AOSAR_DEM_COUNTER_FDC
    RUN_TEST(test_reset_history);
#endif
#ifdef AOSAR_DEM_COUNTER_FDC
    RUN_TEST(test_reset_limit);
    RUN_TEST(test_fdc_aging);
    RUN_TEST(test_combined_order);
#if (DEM_DEV_ERROR_DETECT == STD_OFF)
    RUN_TEST(test_batching);
#endif /* DEM_DEV_ERROR_DETECT == STD_OFF */
    RUN_TEST(test_falling_counter);
#elif defined(AOSAR_DEM_NVM_AGING_COUNT)
    RUN_TEST(test_strict_cycle);
    RUN_TEST(test_aging);
    RUN_TEST(test_qualified);
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
    RUN_TEST(test_lamps);
    RUN_TEST(test_immediate_healing);
    RUN_TEST(test_partial_lamp);
#if defined(AOSAR_DEM_NVM_AGING_COUNT) && (DEM_DEV_ERROR_DETECT == STD_OFF)
    RUN_TEST(test_batching);
#endif /* Aging with indicators, DET off */
    RUN_TEST(test_long_healing);
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
#else
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    RUN_TEST(test_suppression);
#endif
    RUN_TEST(test_selection_result);
    RUN_TEST(test_dtc_setting);
#ifdef AOSAR_DEM_ONLY_CLEAR_ALL_DTCS
    RUN_TEST(test_setting_progress);
    RUN_TEST(test_clear_all_only);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_ONLY_CLEAR_ALL_DTCS) */
#if !defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT) && (DEM_DEV_ERROR_DETECT == STD_OFF)
    RUN_TEST(test_sequences);
#endif /* Shutdown-only v2 without DET */
    RUN_TEST(test_status);
    RUN_TEST(test_indicator);
    RUN_TEST(test_record_lock);
    RUN_TEST(test_dtc_masks);
    RUN_TEST(test_dtc_attributes);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_attribute_errors);
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
#ifdef AOSAR_DEM_SEVERITY_NO_SEVERITY
    RUN_TEST(test_filter_matrix);
#endif /* defined(AOSAR_DEM_SEVERITY_NO_SEVERITY) */
    RUN_TEST(test_dtc_filter_errors);
    RUN_TEST(test_fdc_filter);
    RUN_TEST(test_frame_filter);
    RUN_TEST(test_snapshot_selection);
    RUN_TEST(test_record_selection);
    RUN_TEST(test_selection);
    RUN_TEST(test_event_reset);
    RUN_TEST(test_reset_before_expiry);
    RUN_TEST(test_monitor_history);
    RUN_TEST(test_progress);
    RUN_TEST(test_threshold_order);
    RUN_TEST(test_repair);
    RUN_TEST(test_retry);
#ifdef AOSAR_DEM_COUNTER_FDC
    RUN_TEST(test_preliminary);
#elif defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT)
    RUN_TEST(test_pending_read);
    RUN_TEST(test_first_after_initialization);
    RUN_TEST(test_shutdown_after_initialization);
    RUN_TEST(test_first);
    RUN_TEST(test_rollback);
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
#endif /* STATUS_BYTES == 112u */
    RUN_TEST(test_initialize_status);
    RUN_TEST(test_memory);
    RUN_TEST(test_bus);
    return UNITY_END();
}
