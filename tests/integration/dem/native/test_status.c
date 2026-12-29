/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_status.c
 * @brief Verify cycle, UDS and storage boundaries through the public host APIs.
 */

#include "Dem.h"
#include "Aosar_Dem.h"
#include "Aosar_DemNvM.h"
#include <Aosar_DemNvM_Cfg.h>
#include <Dem_Cfg.h>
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
#include "Std_Types.h"
#include "host_det.h"
#include "unity.h"

#include <string.h>

#define PRIMARY 0x0001u
#define SERVICE 0x0107u
#define VOLTAGE 0x123456u
#define CYCLES  (14u + (4u * AOSAR_DEM_NVM_COUNT))
#define HISTORY (CYCLES + 6u)
#define FIRST   (HISTORY + 35u)

/* This status fixture expands the counter-only ECU before compilation. */
#define STATUS_BYTES 80u
#if (AOSAR_DEM_NVM_BYTES) != STATUS_BYTES
#error "Unexpected Dem status fixture size"
#endif /* (AOSAR_DEM_NVM_BYTES) != STATUS_BYTES */

static uint8 block[STATUS_BYTES];
static uint8 attempted[sizeof(block)];
static unsigned writes;
static boolean fail;

Std_ReturnType Aosar_DemNvM_ReadBlock(uint16 id, uint8 *data, uint16 length)
{
    if ((id != 42u) || (length != sizeof(block)) || (data == NULL_PTR)) {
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
    if (fail) {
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

/* Recompute a valid CRC after changing one semantic field at a time. */
static void checksum(void)
{
    uint32 value = 0xffffffffu;
    for (uint32 i = 0u; i < (sizeof(block) - 4u); ++i) {
        value ^= block[i];
        for (uint32 j = 0u; j < 8u; ++j) {
            value = ((value & 1u) == 0u) ? (value >> 1u)
                                         : ((value >> 1u) ^ 0xedb88320u);
        }
    }
    value ^= 0xffffffffu;
    for (uint32 i = 0u; i < 4u; ++i) {
        block[sizeof(block) - 4u + i] = (uint8)(value & 0xffu);
        value >>= 8u;
    }
}

void setUp(void)
{
    (void)memset(block, 0, sizeof(block));
    fail = FALSE;
    writes = 0u;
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
    checksum();
    boot();
    event(1u, 0x27u);
    event(65535u, 0x2fu);
    boolean qualified = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetCycleQualified(255u, &qualified));
    TEST_ASSERT_TRUE(qualified);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0x2fu, block[HISTORY + 32u]);
    block[HISTORY + 32u] = 0xffu;
    checksum();
    boot();
    event(1u, 0x50u);
    event(65535u, 0x50u);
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
    select_code(SERVICE, 0x123457u);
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
        block[offsets[i]] ^= ((i == 2u) || (offsets[i] >= FIRST)) ? 2u : 1u;
        checksum();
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

/* The two existing BSW producers share event 1. Neither preliminary
 * report alone is enough to qualify this fault. */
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
    event(1u, 0x27u);
    dtc(PRIMARY, 0x27u);
    event(2u, 0x50u);
    Dem_Shutdown();
    boot();
    event(1u, 0x27u);
    Dem_Shutdown();
}

/* Invalid DET probes must stop with code 70. */
int main(int argc, char **argv)
{
    if (argc == 2) {
        static const Det_HookType hooks[] = { &host_det_print };
        static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        Det_Init(&config);
        Det_Start();
        if (strcmp(argv[1], "cold") == 0) {
            return (int)Dem_RestartOperationCycle(0u);
        }
        setUp();
        Dem_Init(NULL_PTR);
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
        if (strcmp(argv[1], "threshold") == 0) {
            return (int)Dem_SetEventConfirmationThresholdCounter(1u, 0u);
        }
        uint32 value = 0u;
        return (int)Dem_GetDTCOfEvent(0u, 1u, &value);
    }
    UNITY_BEGIN();
    RUN_TEST(test_status);
    RUN_TEST(test_indicator);
    RUN_TEST(test_selection);
    RUN_TEST(test_progress);
    RUN_TEST(test_threshold_order);
    RUN_TEST(test_repair);
    RUN_TEST(test_retry);
#ifdef AOSAR_DEM_COUNTER_FDC
    RUN_TEST(test_preliminary);
#elif defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT)
    RUN_TEST(test_first);
    RUN_TEST(test_rollback);
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
    RUN_TEST(test_bus);
    return UNITY_END();
}
