/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_dem.c
 * @brief Exercise the public APIs across restarts with fixed DMC vectors.
 */

#include "Dem.h"
#include <Dem_Cfg.h>
#include "Aosar_DemNvM.h"
#include <Aosar_DemNvM_Cfg.h>
#include "Aosar_HostCan.h"
#include "BswM_CanSM.h"
#include "Can.h"
#include "CanIf.h"
#include "CanSM.h"
#include "Com.h"
#include <Com_Cfg.h>
#include "ComM.h"
#include "LSduR.h"
#include "PduR.h"
#include "Rte_ComM_Type.h"
#include "SchM_CanSM.h"
#include "SchM_Com.h"
#include "NvM.h"
#include "SchM_Dem.h"
#include "SchM_NvM.h"
#include "Std_Types.h"
#include "Det.h"
#include "host_det.h"
#include "status_crc.h"
#include "unity.h"

#include <string.h>

/* Independently encoded counters 2, -2 and -32768 with CRC-32/ISO-HDLC.
 * Preserve external WIR, entries, records and candidates on each write. */
static const uint8 expected[AOSAR_DEM_NVM_BYTES] = {
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    0x44u, 0x4du, 0x43u, AOSAR_DEM_NVM_STATE_VERSION,
    0x78u, 0x56u, 0x34u, 0x12u,
    0x03u, 0x00u, 0x02u, 0x00u,
    0x07u, 0x00u, 0x01u, 0x00u,
    0x02u, 0x00u, 0x02u, 0x00u,
    0xfeu, 0xffu, 0x15u, 0x00u,
    0x00u, 0x80u, 0x01u, 0x00u,
    0x02u, 0x01u, 0x01u, 0x00u,
    0x50u, 0x00u, 0x01u, 0x02u,
    0x00u, 0x50u, 0x00u, 0x01u,
    0x0bu, 0x00u, 0x2fu, 0x00u,
    0x01u, 0x0du, 0x00u, 0x50u,
    0x00u, 0x01u, 0x15u, 0x00u,
    0x50u, 0x00u, 0x01u, 0xfeu,
    0xffu, 0x50u, 0x00u, 0x01u,
#if (AOSAR_DEM_NVM_STATE_VERSION) == 22u || \
    (AOSAR_DEM_NVM_STATE_VERSION) == 24u || \
    (AOSAR_DEM_NVM_STATE_VERSION) == 26u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0xffu, 0x01u, 0x00u,
    0x11u, 0x01u, 0x00u, 0x00u,
    0x01u, 0x00u, 0x01u, 0x00u,
    0xa5u, 0x01u, 0x68u, 0x91u,
    0x01u, 0x00u, 0x01u, 0xe7u,
#ifdef AOSAR_DEM_NVM_FDC_BASE
    84u, 127u, 0u, 42u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 1u, 2u,
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
    3u, 4u, 1u, 1u, 2u, 0u, 2u, 2u, 0u, 2u,
    0x9bu, 0xe0u, 0xbdu, 0x8bu
#else
    0x0eu, 0xaeu, 0x7bu, 0x8au
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
#else
    0xc1u, 0xfbu, 0x09u, 0x36u
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 21u || \
    (AOSAR_DEM_NVM_STATE_VERSION) == 23u || \
    (AOSAR_DEM_NVM_STATE_VERSION) == 25u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0x01u, 0x00u, 0x01u,
    0x00u, 0x00u, 0x01u, 0x00u,
    0x01u, 0x00u, 0xa5u, 0x01u,
    0x68u, 0x91u, 0x01u, 0x00u,
    0x01u, 0xe7u,
#ifdef AOSAR_DEM_NVM_FDC_BASE
    84u, 127u, 0u, 42u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 1u, 2u,
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
    3u, 4u, 1u, 0u, 2u, 2u, 0u, 0u,
    0xffu, 0xbfu, 0xbfu, 0x1cu
#else
    0x00u, 0x00u,
    0xaeu, 0xdeu, 0x5fu, 0xa2u
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
#else
    0x00u, 0x00u,
    0x3eu, 0x53u, 0x80u, 0xa9u
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 20u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0xffu, 0x01u, 0x00u,
    0x11u, 0x01u, 0x00u, 0x00u,
    0x01u, 0x00u, 0x01u, 0x00u,
    0xa5u, 0x01u, 0x68u, 0x91u,
    0xb6u, 0x2cu, 0x7fu, 0xe7u
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 19u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0x01u, 0x00u, 0x01u,
    0x00u, 0x00u, 0x01u, 0x00u,
    0x01u, 0x00u, 0xa5u, 0x01u,
    0x68u, 0x91u, 0x00u, 0x00u,
    0x4cu, 0xcbu, 0x7eu, 0x8du
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 18u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0xffu, 0x01u, 0x00u,
    0x11u, 0x01u, 0x00u, 0x00u,
    0x01u, 0x00u, 0x01u, 0x00u,
    0xa5u, 0x00u, 0x00u, 0x00u,
    0x97u, 0x89u, 0x64u, 0x7bu
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 17u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0x01u, 0x00u, 0x01u,
    0x00u, 0x00u, 0x01u, 0x00u,
    0x01u, 0x00u, 0xa5u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u,
    0x31u, 0x69u, 0xdeu, 0x69u
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 16u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0xffu, 0x01u, 0x00u,
    0x11u, 0x01u, 0x00u, 0x00u,
    0x01u, 0x00u, 0xa5u, 0x00u,
    0x09u, 0x3bu, 0x83u, 0x24u
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 15u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0x01u, 0x00u, 0x01u,
    0x00u, 0x00u, 0x01u, 0x00u,
    0xa5u, 0x00u, 0x00u, 0x00u,
    0x3fu, 0x9eu, 0xf2u, 0xf2u
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 14u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0xffu, 0x01u, 0x00u,
    0x11u, 0x02u, 0x00u, 0xa5u,
    0x4bu, 0x00u, 0x00u, 0x00u,
    0xe6u, 0x27u, 0xa4u, 0x72u
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 13u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0x01u, 0x00u, 0x02u,
    0x00u, 0xa5u, 0x4bu, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u,
    0x7bu, 0x26u, 0x35u, 0x52u
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 12u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0xffu, 0x01u, 0x00u,
    0x11u, 0x01u, 0x00u, 0xa5u,
    0xb9u, 0x81u, 0xd0u, 0x01u
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 11u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0x01u, 0x00u, 0x01u,
    0x00u, 0xa5u, 0x00u, 0x00u,
    0xe0u, 0x36u, 0x33u, 0xf9u
#elif (AOSAR_DEM_NVM_STATE_VERSION) == 10u
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0xffu, 0x01u, 0x00u,
    0x11u, 0x00u, 0x00u, 0x00u,
    0x0eu, 0x7eu, 0x94u, 0xfbu
#else
    0xffu, 0xffu, 0x2fu, 0x00u,
    0x01u, 0x02u, 0x01u, 0x02u,
    0x00u, 0x01u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u,
    0x86u, 0x3eu, 0x09u, 0x2fu
#endif /* Ordered entries with or without occurrence counts */
#elif defined(AOSAR_DEM_NVM_STATE_VERSION)
    0x44u, 0x4du, 0x43u, 0x03u, 0x78u, 0x56u, 0x34u, 0x12u, 0x03u, 0x00u, 0x02u,
    0x00u, 0x07u, 0x00u, 0x01u, 0x00u, 0x02u, 0x00u, 0x02u, 0x00u, 0xfeu, 0xffu,
    0x15u, 0x00u, 0x00u, 0x80u, 0x01u, 0x00u, 0x02u, 0x01u, 0x01u, 0x00u, 0x50u,
    0x00u, 0x01u, 0x02u, 0x00u, 0x50u, 0x00u, 0x01u, 0x0bu, 0x00u, 0x50u, 0x00u,
    0x01u, 0x0du, 0x00u, 0x50u, 0x00u, 0x01u, 0x15u, 0x00u, 0x50u, 0x00u, 0x01u,
    0xfeu, 0xffu, 0x50u, 0x00u, 0x01u, 0xffu, 0xffu, 0xafu, 0x00u, 0x01u, 0x01u,
    0x00u, 0x00u, 0x3eu, 0x59u, 0x98u, 0xa6u
#else
    0x44u, 0x4du, 0x43u, 0x01u, 0x78u, 0x56u, 0x34u, 0x12u, 0x03u, 0x00u, 0x01u,
    0x00u, 0x02u, 0x00u, 0x02u, 0x00u, 0xfeu, 0xffu, 0x15u, 0x00u, 0x00u, 0x80u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xd1u, 0x35u, 0xe6u, 0x81u
#endif /* DMC v10, v9, v3 or v1 */
};
static uint8 block[sizeof(expected)];
static unsigned reads;
static unsigned writes;
static boolean fail_read;
static boolean fail_write;

Std_ReturnType Aosar_DemNvM_ReadBlock(uint16 id, uint8 *data, uint16 length)
{
    if ((id != 42u) || (length != sizeof(block)) || (data == NULL_PTR)) {
        return E_NOT_OK;
    }
    ++reads;
    if (fail_read) {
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
    if (fail_write) {
        return E_NOT_OK;
    }
    (void)memcpy(block, data, sizeof(block));
    return E_OK;
}

static void status(uint16 id, uint8 value)
{
    Dem_MonitorStatusType result = 0xffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetMonitorStatus(id, &result));
    TEST_ASSERT_EQUAL_UINT8(value, result);
}

static void fdc(uint16 id, sint8 value)
{
    /* The wire masks are independent of the implementation constants. */
    const uint8 expected = (value == -128) ? 0x18u
                           : (value < 0)   ? 0x04u
                           : (value == 0)  ? 0x00u
                           : (value < 127) ? 0x01u
                                           : 0x1au;
    Dem_DebouncingStateType state = 0xa5u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetDebouncingOfEvent(id, &state));
    TEST_ASSERT_EQUAL_UINT8(expected, state);
    sint8 actual = 0;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetFaultDetectionCounter(id, &actual));
    TEST_ASSERT_EQUAL_INT8(value, actual);
}

static void job(NvM_RequestResultType result)
{
    NvM_RequestResultType actual = 0xffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_GetErrorStatus(42u, &actual));
    TEST_ASSERT_EQUAL_UINT8(result, actual);
}

static void report(uint16 id, Dem_EventStatusType value)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventStatus(id, value));
}

void setUp(void)
{
    (void)memcpy(block, expected, sizeof(block));
    reads = 0u;
    writes = 0u;
    fail_read = FALSE;
    fail_write = FALSE;
    NvM_Init(NULL_PTR);
    Dem_PreInit();
}

void tearDown(void)
{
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

/* The first main call sends the I-PDU. Hold its confirmation for five
 * further calls, then inject a bus-off with a shared or separate event. */
static void test_shared_event(void)
{
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_ResetEventDebounceStatus(1u, DEM_DEBOUNCE_STATUS_RESET));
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
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(ComConf_ComIPdu_Command));
    for (unsigned i = 0u; i < 5u; ++i) {
        Com_MainFunctionTx_Host();
        fdc(1u, 0);
    }
    Com_MainFunctionTx_Host();
    fdc(1u, 42);
    fdc(2u, -128);
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(0u));
    CanSM_MainFunction();
#ifdef TEST_SPLIT_EVENTS
    fdc(1u, 42);
    fdc(2u, 42);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    Dem_PreInit();
    Dem_Init(NULL_PTR);
    fdc(1u, 42);
    fdc(2u, 42);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
#else
    fdc(1u, 84);
    fdc(2u, -128);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(0u, writes);
#endif /* defined(TEST_SPLIT_EVENTS) */
}

/* Only the owner of the complete image may initialize the block. */
static void test_initialization(void)
{
#ifdef AOSAR_DEM_NVM_STATE_VERSION
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocks());
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    fdc(1u, 84);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(0u, writes);
#else
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    job(NVM_REQ_OK);
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT(0u, reads);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    job(NVM_REQ_PENDING);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocks());
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_InitAllNvmBlocksGetResult());
    fdc(1u, 0);
    fdc(2u, 0);
    fdc(21u, 0);
    report(2u, DEM_EVENT_STATUS_FAILED);
    NvM_MainFunction();
    job(NVM_REQ_OK);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(0u, block[16]);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    fdc(1u, 0);
    fdc(2u, 127);
    fdc(21u, 0);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
#endif /* defined(AOSAR_DEM_NVM_STATE_VERSION) */
    TEST_ASSERT_EQUAL_UINT(1u, reads);
}

#ifndef AOSAR_DEM_NVM_STATE_VERSION
/* An independently scheduled NvM failure must be observable immediately,
 * before any Dem tick can consume or replace the result. */
static void test_poll_failure(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    Dem_Init(NULL_PTR);
    fail_write = TRUE;
    NvM_MainFunction();
    job(NVM_REQ_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    fail_write = FALSE;
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    job(NVM_REQ_OK);
}

static void test_initialization_failure(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    fail_write = TRUE;
    Dem_Init(NULL_PTR);
    job(NVM_REQ_PENDING);
    Dem_MainFunction();
    job(NVM_REQ_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    fdc(1u, 0);
    fail_write = FALSE;
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    Dem_PreInit();
    Dem_Init(NULL_PTR);
    fdc(1u, 0);
    fdc(2u, 0);
    fdc(21u, 0);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
}

#if (DEM_DEV_ERROR_DETECT) == STD_OFF
/* An earlier write must still see its original permanent bytes. */
static void test_busy_startup(void)
{
    Dem_Init(NULL_PTR);
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_InitAllNvmBlocks());
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteBlock(42u, NULL_PTR));
    Dem_Init(NULL_PTR);
    job(NVM_REQ_PENDING);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
    NvM_MainFunction();
    job(NVM_REQ_OK);
    TEST_ASSERT_EQUAL_UINT(1u, reads);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
    Dem_Init(NULL_PTR);
    job(NVM_REQ_PENDING);
    Dem_Shutdown();
    job(NVM_REQ_OK);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT(1u, reads);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocks());
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_InitAllNvmBlocksGetResult());
}
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
#endif /* !defined(AOSAR_DEM_NVM_STATE_VERSION) */

static void test_availability(void)
{
    boolean available = FALSE;
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventAvailable(1u, &available));
    TEST_ASSERT_FALSE(available);
#endif /* DET off */
    Dem_Init(NULL_PTR);
    for (uint32 i = 0u; i < AOSAR_DEM_EVENT_COUNT; ++i) {
        available = FALSE;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventAvailable(
            Aosar_DemEvents[i].EventId, &available));
        TEST_ASSERT_TRUE(available);
    }
#ifdef AOSAR_DEM_UNAVAILABLE_EVENT_COUNT
    available = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventAvailable(4u, &available));
    TEST_ASSERT_FALSE(available);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(22u, DEM_EVENT_STATUS_FAILED));
    available = TRUE;
#endif /* defined(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) */
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventAvailable(3u, &available));
    TEST_ASSERT_TRUE(available);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventAvailable(0u, &available));
    TEST_ASSERT_TRUE(available);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventAvailable(1u, NULL_PTR));
#endif /* DET off */
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(0u, writes);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    available = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventAvailable(1u, &available));
    TEST_ASSERT_FALSE(available);
#endif /* DET off */
}

static void test_queue(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadBlock(42u, NULL_PTR));
    job(NVM_REQ_PENDING);
    TEST_ASSERT_EQUAL_UINT(0u, reads);
#if (NVM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteBlock(42u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadBlock(41u, NULL_PTR));
    job(NVM_REQ_PENDING);
#endif /* (NVM_DEV_ERROR_DETECT) == STD_OFF */
    NvM_MainFunction();
    NvM_MainFunction();
    job(NVM_REQ_OK);
    TEST_ASSERT_EQUAL_UINT(1u, reads);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteBlock(42u, NULL_PTR));
    job(NVM_REQ_PENDING);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    NvM_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    job(NVM_REQ_OK);
}

/* A temporary buffer is specific to one request. A rejected request
 * cannot replace it and a subsequent permanent job must not reuse it. */
static void test_temporary(void)
{
    static uint8 destination[sizeof(block)];
    static uint8 source[sizeof(block)];
    (void)memset(destination, 0x55, sizeof(destination));
    (void)memset(source, 0xa5, sizeof(source));
    (void)memset(NvM_Block.Ram, 0x11, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadBlock(42u, destination));
    job(NVM_REQ_PENDING);
    TEST_ASSERT_EQUAL_UINT8(0x55u, destination[0]);
#if (NVM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteBlock(42u, source));
#endif /* (NVM_DEV_ERROR_DETECT) == STD_OFF */
    NvM_MainFunction();
    job(NVM_REQ_OK);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, destination, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteBlock(42u, source));
    job(NVM_REQ_PENDING);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
    fail_write = TRUE;
    NvM_MainFunction();
    job(NVM_REQ_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
    fail_write = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteBlock(42u, source));
    NvM_MainFunction();
    job(NVM_REQ_OK);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(source, block, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, destination, sizeof(block));
    for (size_t i = 0u; i < sizeof(block); ++i) {
        TEST_ASSERT_EQUAL_UINT8(0x11u, NvM_Block.Ram[i]);
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadBlock(42u, NULL_PTR));
    NvM_MainFunction();
    job(NVM_REQ_OK);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(source, NvM_Block.Ram, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, destination, sizeof(block));
    TEST_ASSERT_EQUAL_UINT(2u, reads);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
}

static void test_monitor_reset(void)
{
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetMonitorStatus(1u));
#endif
    Dem_Init(NULL_PTR);
    fdc(1u, 84);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetMonitorStatus(1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetMonitorStatus(1u));
    status(1u, DEM_MONITOR_STATUS_TNCTOC);
    fdc(1u, 0);
    fdc(2u, -128);
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetMonitorStatus(1u));
    status(1u, DEM_MONITOR_STATUS_TF);
    fdc(1u, 127);
    report(2u, DEM_EVENT_STATUS_PASSED);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetMonitorStatus(2u));
    status(2u, 0u);
    fdc(2u, -128);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetMonitorStatus(11u));
    Dem_MainFunction();
    Dem_MainFunction();
    Dem_MainFunction();
    status(11u, DEM_MONITOR_STATUS_TNCTOC);
    fdc(11u, 0);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetMonitorStatus(3u));
#endif
    Dem_Shutdown();
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetMonitorStatus(1u));
#endif
}

static void test_debouncing(void)
{
    TEST_ASSERT_EQUAL_UINT8(0x01u, DEM_TEMPORARILY_DEFECTIVE);
    TEST_ASSERT_EQUAL_UINT8(0x02u, DEM_FINALLY_DEFECTIVE);
    TEST_ASSERT_EQUAL_UINT8(0x04u, DEM_TEMPORARILY_HEALED);
    TEST_ASSERT_EQUAL_UINT8(0x08u, DEM_TEST_COMPLETE);
    TEST_ASSERT_EQUAL_UINT8(0x10u, DEM_DTR_UPDATE);
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_FAILED);
    fdc(1u, 127);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_ResetEventDebounceStatus(1u, DEM_DEBOUNCE_STATUS_RESET));
    fdc(1u, 0);
    status(1u, DEM_MONITOR_STATUS_TF);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    fdc(1u, 42);
    status(1u, DEM_MONITOR_STATUS_TF);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fdc(1u, -128);
    Dem_DebouncingStateType state = 0x5au;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDebouncingOfEvent(65535u, &state));
    TEST_ASSERT_EQUAL_UINT8(0x5au, state);
    Dem_Shutdown();
}

static void test_counters(void)
{
    Dem_Init(NULL_PTR);
    fdc(1u, 84);
    fdc(2u, -128);
    fdc(21u, -128);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    status(1u, DEM_MONITOR_STATUS_TF);
    fdc(1u, 127);
    report(1u, DEM_EVENT_STATUS_PREPASSED);
    fdc(1u, -128);
    status(1u, 0u);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    fdc(1u, 42);
    status(1u, 0u);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    fdc(1u, 84);
    fdc(2u, -128);
    report(21u, DEM_EVENT_STATUS_FAILED);
    fdc(21u, 127);
    report(21u, DEM_EVENT_STATUS_PREFAILED);
    fdc(21u, 127);
    report(21u, DEM_EVENT_STATUS_PREPASSED);
    report(21u, DEM_EVENT_STATUS_PREPASSED);
    fdc(21u, -128);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(0u, writes);
}

#if (AOSAR_DEM_MAIN_PERIOD_US) == 99991u
/* Both directions expire on tick 36004, without multiplying in 32 bits. */
static void test_timers(void)
{
    Dem_Init(NULL_PTR);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    report(13u, DEM_EVENT_STATUS_PREPASSED);
    for (uint32 tick = 1u; tick < 36004u; ++tick) {
        Dem_MainFunction();
        status(11u, DEM_MONITOR_STATUS_TNCTOC);
        status(13u, DEM_MONITOR_STATUS_TNCTOC);
        const sint64 elapsed = (sint64)tick * 99991;
        fdc(11u, (sint8)((elapsed * 127) / 3600000000LL));
        fdc(13u, (sint8)((elapsed * (-128)) / 3599999999LL));
    }
    Dem_MainFunction();
    status(11u, DEM_MONITOR_STATUS_TF);
    status(13u, 0u);
    fdc(11u, 127);
    fdc(13u, -128);
    Dem_Shutdown();
}
#else
static void test_timers(void)
{
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    report(65535u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    Dem_Init(NULL_PTR);
    status(65535u, DEM_MONITOR_STATUS_TF);
    TEST_ASSERT_EQUAL_UINT8(0x0eu, DEM_E_NO_FDC_AVAILABLE);
    sint8 value = 7;
    TEST_ASSERT_EQUAL_UINT8(DEM_E_NO_FDC_AVAILABLE,
                            Dem_GetFaultDetectionCounter(65535u, &value));
    TEST_ASSERT_EQUAL_INT8(7, value);
    status(11u, DEM_MONITOR_STATUS_TNCTOC);
    fdc(11u, 50);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    report(13u, DEM_EVENT_STATUS_PREPASSED);
    Dem_MainFunction();
    fdc(11u, 101);
    fdc(13u, -85);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_ResetEventDebounceStatus(11u, DEM_DEBOUNCE_STATUS_FREEZE));
    Dem_MainFunction();
    fdc(11u, 101);
    status(11u, DEM_MONITOR_STATUS_TNCTOC);
    status(13u, 0u);
    fdc(13u, -128);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    status(11u, DEM_MONITOR_STATUS_TF);
    fdc(11u, 127);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    fdc(11u, 127);
    report(11u, DEM_EVENT_STATUS_PREPASSED);
    fdc(11u, 0);
    Dem_MainFunction();
    status(11u, DEM_MONITOR_STATUS_TF);
    fdc(11u, -85);
    report(11u, DEM_EVENT_STATUS_PREPASSED);
    Dem_MainFunction();
    status(11u, 0u);
    fdc(11u, -128);
    report(13u, DEM_EVENT_STATUS_FAILED);
    fdc(13u, 127);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_ResetEventDebounceStatus(13u, DEM_DEBOUNCE_STATUS_RESET));
    fdc(13u, 0);
    status(13u, DEM_MONITOR_STATUS_TF);
    report(13u, DEM_EVENT_STATUS_PASSED);
    status(13u, 0u);
    fdc(13u, -128);
    report(13u, DEM_EVENT_STATUS_PREPASSED);
    Dem_MainFunction();
    fdc(13u, -128);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    fdc(11u, 50);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_ResetEventDebounceStatus(11u, DEM_DEBOUNCE_STATUS_RESET));
    Dem_MainFunction();
    fdc(11u, 0);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(0u, writes);
}

#endif /* (AOSAR_DEM_MAIN_PERIOD_US) == 99991u */

#if (DEM_DEV_ERROR_DETECT) == STD_OFF
/* Reject a change to any one bit, including the stored CRC. A bad shared
 * block remains the external owner's responsibility and must not be written. */
static void test_each_bit(void)
{
    for (size_t i = 0u; i < sizeof(block); ++i) {
        for (uint32 bit = 0u; bit < 8u; ++bit) {
            (void)memcpy(block, expected, sizeof(block));
            block[i] ^= (uint8)(1u << bit);
            Dem_PreInit();
            Dem_Init(NULL_PTR);
#ifdef AOSAR_DEM_NVM_STATE_VERSION
            TEST_ASSERT_EQUAL_UINT8(
                E_NOT_OK, Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
            TEST_ASSERT_EQUAL_UINT(0u, writes);
#else
            fdc(1u, 0);
            fdc(2u, 0);
            fdc(21u, 0);
            Dem_Shutdown();
            TEST_ASSERT_EQUAL_UINT((i * 8u) + bit + 1u, writes);
#endif /* defined(AOSAR_DEM_NVM_STATE_VERSION) */
        }
    }
}

static void test_invalid(void)
{
    Dem_DebouncingStateType state = 0xa5u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDebouncingOfEvent(1u, &state));
    TEST_ASSERT_EQUAL_UINT8(0xa5u, state);
    Dem_MonitorStatusType result = 0x5au;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetMonitorStatus(1u, &result));
    TEST_ASSERT_EQUAL_UINT8(0x5au, result);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    Dem_Init(NULL_PTR);
    sint8 value = 57;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(0u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(3u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetEventStatus(65534u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetEventStatus(65535u, DEM_EVENT_STATUS_PREFAILED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventStatus(1u, 255u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ResetEventDebounceStatus(1u, 2u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetMonitorStatus(1u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetFaultDetectionCounter(3u, &value));
    TEST_ASSERT_EQUAL_INT8(57, value);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDebouncingOfEvent(3u, &state));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDebouncingOfEvent(1u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(0xa5u, state);
    fdc(1u, 84);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetDebouncingOfEvent(1u, &state));
    TEST_ASSERT_EQUAL_UINT8(0xa5u, state);
}
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */

static void test_retry(void)
{
    Dem_Init(NULL_PTR);
    report(2u, DEM_EVENT_STATUS_FAILED);
    fail_write = TRUE;
    Dem_Shutdown();
    job(NVM_REQ_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    Dem_PreInit();
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT(1u, reads);
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    Dem_Shutdown();
    job(NVM_REQ_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
    fail_write = FALSE;
    Dem_Shutdown();
    job(NVM_REQ_OK);
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    Dem_PreInit();
    Dem_Init(NULL_PTR);
    fdc(1u, 84);
    fdc(2u, 127);
    fdc(21u, -128);
    report(2u, DEM_EVENT_STATUS_PASSED);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(4u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
}

#ifndef AOSAR_DEM_NVM_STATE_VERSION
static void test_repair(void)
{
    /* Valid CRC, incorrect final event ID. Restore nothing. */
    static const uint8 bad[32] = { 0x44u, 0x4du, 0x43u, 0x01u, 0x78u, 0x56u,
                                   0x34u, 0x12u, 0x03u, 0x00u, 0x01u, 0x00u,
                                   0x02u, 0x00u, 0x02u, 0x00u, 0xfeu, 0xffu,
                                   0x16u, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u,
                                   0x00u, 0x00u, 0x00u, 0x00u, 0xd2u, 0x8eu,
                                   0xd1u, 0x6au };
    (void)memcpy(block, bad, sizeof(block));
    for (unsigned i = 0u; i < 3u; ++i) {
        fail_read = i == 2u;
        Dem_PreInit();
        Dem_Init(NULL_PTR);
        fdc(1u, 0);
        fdc(2u, 0);
        fdc(21u, 0);
        const unsigned before = writes;
        Dem_Shutdown();
        TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
        job(NVM_REQ_OK);
        block[sizeof(block) - 1u] ^= 1u;
    }
    fail_read = FALSE;
    block[sizeof(block) - 1u] ^= 1u;
    Dem_PreInit();
    Dem_Init(NULL_PTR);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(2u, DEM_EVENT_STATUS_PASSED);
    report(21u, DEM_EVENT_STATUS_PASSED);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
}
#elif (DEM_DEV_ERROR_DETECT) == STD_OFF
static void test_shared_failure(void)
{
    /* Only the application may repair an unreadable shared image. */
    fail_read = TRUE;
    Dem_Init(NULL_PTR);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(1u, reads);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));
    fail_read = FALSE;
    block[sizeof(block) - 1u] ^= 1u;
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    block[sizeof(block) - 1u] ^= 1u;
    Dem_Init(NULL_PTR);
    fdc(1u, 84);
    /* Only the second signed counter and the CRC may change. */
    uint8 updated[sizeof(block)];
    (void)memcpy(updated, expected, sizeof(updated));
    updated[20] = 3u;
    updated[21] = 0u;
    status_crc(updated);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(updated, block, sizeof(block));
    Dem_Init(NULL_PTR);
    fdc(2u, 127);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
}
#endif /* !defined(AOSAR_DEM_NVM_STATE_VERSION) */

/* Invalid DET probes must terminate with the host stop code 70. */
int main(int argc, char **argv)
{
    if (argc == 2) {
        static const Det_HookType hooks[] = { &host_det_print };
        static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        Det_Init(&config);
        Det_Start();
        if (strcmp(argv[1], "cold") == 0) {
            return (int)Dem_SetEventStatus(2u, DEM_EVENT_STATUS_PREFAILED);
        }
        Dem_DebouncingStateType state = 0u;
        boolean available = FALSE;
        if (strcmp(argv[1], "cold_available") == 0) {
            return (int)Dem_GetEventAvailable(1u, &available);
        }
        if (strcmp(argv[1], "cold_monitor_reset") == 0) {
            return (int)Dem_ResetMonitorStatus(1u);
        }
        if (strcmp(argv[1], "cold_debounce") == 0) {
            return (int)Dem_GetDebouncingOfEvent(1u, &state);
        }
        if (strcmp(argv[1], "cold_reset") == 0) {
            return (int)Dem_ResetEventDebounceStatus(11u,
                                                     DEM_DEBOUNCE_STATUS_RESET);
        }
        setUp();
        if (strcmp(argv[1], "early_result") == 0) {
            return (int)Dem_InitAllNvmBlocksGetResult();
        }
        if ((strcmp(argv[1], "read") == 0) || (strcmp(argv[1], "write") == 0)) {
            if (NvM_ReadBlock(42u, NULL_PTR) != E_OK) {
                return 1;
            }
            if (strcmp(argv[1], "read") == 0) {
                return (int)NvM_ReadBlock(42u, NULL_PTR);
            }
            return (int)NvM_WriteBlock(42u, NULL_PTR);
        }
        if (strcmp(argv[1], "early") == 0) {
            return (int)Dem_SetEventStatus(2u, DEM_EVENT_STATUS_PREFAILED);
        }
        Dem_Init(NULL_PTR);
        if (strcmp(argv[1], "available_id") == 0) {
            return (int)Dem_GetEventAvailable(3u, &available);
        }
        if (strcmp(argv[1], "available_null") == 0) {
            return (int)Dem_GetEventAvailable(1u, NULL_PTR);
        }
        if (strcmp(argv[1], "late_available") == 0) {
            Dem_Shutdown();
            return (int)Dem_GetEventAvailable(1u, &available);
        }
        if (strcmp(argv[1], "monitor_reset_id") == 0) {
            return (int)Dem_ResetMonitorStatus(3u);
        }
        if (strcmp(argv[1], "debounce_id") == 0) {
            return (int)Dem_GetDebouncingOfEvent(3u, &state);
        }
        if (strcmp(argv[1], "debounce_null") == 0) {
            return (int)Dem_GetDebouncingOfEvent(1u, NULL_PTR);
        }
        if (strcmp(argv[1], "late_init") == 0) {
            Dem_Shutdown();
            return (int)Dem_InitAllNvmBlocks();
        }
        if (strcmp(argv[1], "late") == 0) {
            Dem_Shutdown();
            return (int)Dem_ResetEventDebounceStatus(1u,
                                                     DEM_DEBOUNCE_STATUS_RESET);
        }
        if (strcmp(argv[1], "internal") == 0) {
            return (int)Dem_SetEventStatus(65535u, DEM_EVENT_STATUS_PREFAILED);
        }
        if (strcmp(argv[1], "pointer") == 0) {
            return (int)Dem_GetMonitorStatus(1u, NULL_PTR);
        }
        return (int)Dem_SetEventStatus(3u, DEM_EVENT_STATUS_FAILED);
    }
    if (Dem_InitAllNvmBlocks() != E_NOT_OK) {
        return 1;
    }
    UNITY_BEGIN();
    RUN_TEST(test_initialization);
#ifndef AOSAR_DEM_NVM_STATE_VERSION
    RUN_TEST(test_initialization_failure);
    RUN_TEST(test_poll_failure);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_busy_startup);
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
#endif /* !defined(AOSAR_DEM_NVM_STATE_VERSION) */
    RUN_TEST(test_availability);
    RUN_TEST(test_queue);
    RUN_TEST(test_temporary);
    RUN_TEST(test_monitor_reset);
    RUN_TEST(test_debouncing);
    RUN_TEST(test_counters);
    RUN_TEST(test_timers);
    RUN_TEST(test_retry);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_invalid);
    RUN_TEST(test_each_bit);
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
#ifndef AOSAR_DEM_NVM_STATE_VERSION
    RUN_TEST(test_repair);
#elif (DEM_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_shared_failure);
#endif /* !defined(AOSAR_DEM_NVM_STATE_VERSION) */
    RUN_TEST(test_shared_event);
    return UNITY_END();
}
