/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_freeze.c
 * @brief Capture configured and calculated records for a resident UDS code.
 */

#include "Dem.h"
#include <Aosar_DemDtc_Cfg.h>
#include <Dem_Cfg.h>
#include <Dem_Externals.h>
#include "Det.h"
#include "Rte_Dem_Type.h"
#include "SchM_Dem.h"
#include "Std_Types.h"
#include "entry_checks.h"
#include "host_det.h"
#include "unity.h"

#include <string.h>

#if defined(AOSAR_DEM_NVM_FREEZE_BYTES) || defined(AOSAR_DEM_PRESTORE_NVM_COUNT)
#include "status_crc.h"
#endif /* CRC for persisted records or candidates */
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES

/* Five validity bytes after two one-slot origins. */
#ifdef AOSAR_DEM_OCCURRENCE
#define FLAGS (78u + (4u * AOSAR_DEM_NVM_COUNT))
#else
#define FLAGS (76u + (4u * AOSAR_DEM_NVM_COUNT))
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
#define PAYLOAD (FLAGS + 5u)
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
#define GROUP_OFFSET   (PAYLOAD + 2u)
#define SERVICE_OFFSET (PAYLOAD + 14u)
#else
#define GROUP_OFFSET   (PAYLOAD + 1u)
#define SERVICE_OFFSET (PAYLOAD + 5u)
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */

#ifdef AOSAR_NATIVE_DEM_NVM
#include "Aosar_DemNvM.h"
#include "NvM.h"

static uint8 image[AOSAR_DEM_NVM_BYTES];
static unsigned writes;
static boolean rejectWrite;

Std_ReturnType Aosar_DemNvM_ReadBlock(uint16 id, uint8 *data, uint16 length)
{
    if ((id != 42u) || (length != sizeof(image)) || (data == NULL_PTR)) {
        return E_NOT_OK;
    }
    (void)memcpy(data, image, length);
    return E_OK;
}

Std_ReturnType Aosar_DemNvM_WriteBlock(uint16 id, const uint8 *data,
                                       uint16 length)
{
    if ((id != 42u) || (length != sizeof(image)) || (data == NULL_PTR)) {
        return E_NOT_OK;
    }
    ++writes;
    if (rejectWrite) {
        return E_NOT_OK;
    }
    (void)memcpy(image, data, length);
    return E_OK;
}
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

static uint8 voltage;
static uint8 service;
static boolean advance;
static boolean reject;
static unsigned calls;
static boolean checkCapture;

static void absent(uint16 id, uint8 record, uint16 did, Std_ReturnType result)
{
    uint8 data = 0xa5u;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(
        result, Dem_GetEventFreezeFrameDataEx(id, record, did, &data, &size));
    TEST_ASSERT_EQUAL_UINT16(1u, size);
    TEST_ASSERT_EQUAL_UINT8(0xa5u, data);
}

Std_ReturnType App_DemReadNetwork(uint8 *Buffer)
{
    ++calls;
    Buffer[0] = 0x7au;
    return E_OK;
}

Std_ReturnType App_DemReadVoltage(uint8 *Buffer)
{
    ++calls;
    Buffer[0] = voltage;
    if (advance) {
        ++voltage;
    }
    return E_OK;
}

Std_ReturnType App_DemReadQuality(uint8 *Buffer)
{
    ++calls;
    /* The preceding element must not be visible during capture. */
    absent(2u, 1u, 0xf1a1u, E_NOT_OK);
    if (checkCapture) {
        uint16 count = 23u;
        uint32 code = 42u;
        uint8 number = 7u;
        TEST_ASSERT_EQUAL_UINT8(DEM_PENDING,
                                Dem_GetNumberOfFreezeFrameRecords(0u, &count));
        TEST_ASSERT_EQUAL_UINT8(DEM_PENDING,
                                Dem_GetNextFilteredRecord(0u, &code, &number));
        TEST_ASSERT_EQUAL_UINT16(23u, count);
        TEST_ASSERT_EQUAL_UINT32(42u, code);
        TEST_ASSERT_EQUAL_UINT8(7u, number);
        uint32 total = 17u;
        uint8 data = 0xabu;
        uint16 size = 1u;
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                                Dem_GetSizeOfFreezeFrameSelection(0u, &total));
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                                Dem_GetNextFreezeFrameData(0u, &data, &size));
        TEST_ASSERT_EQUAL_UINT32(17u, total);
        TEST_ASSERT_EQUAL_UINT8(0xabu, data);
        TEST_ASSERT_EQUAL_UINT16(1u, size);
    }
    Buffer[0] = 0x34u;
    if (reject) {
        return E_NOT_OK;
    }
    Buffer[1] = 0x56u;
    return E_OK;
}

Std_ReturnType App_DemReadState(uint8 *Buffer)
{
    ++calls;
    Buffer[0] = 0x78u;
    return E_OK;
}

Std_ReturnType App_DemReadService(uint8 *Buffer)
{
    ++calls;
    Buffer[0] = service;
    return E_OK;
}

static void boot(void)
{
    Dem_PreInit();
    Dem_Init(NULL_PTR);
}

void setUp(void)
{
    Det_Init(&host_det_config);
    Det_Start();
    host_det_clear();
    calls = 0u;
    checkCapture = FALSE;
    voltage = 0x12u;
    service = 0x9au;
    advance = FALSE;
    reject = FALSE;
#ifdef AOSAR_NATIVE_DEM_NVM
    (void)memset(image, 0, sizeof(image));
    writes = 0u;
    rejectWrite = FALSE;
    NvM_Init(NULL_PTR);
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
    boot();
}

void tearDown(void)
{
    Dem_Shutdown();
}

static void fail_event(uint16 id)
{
    report(id, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
}

static void expect_byte(uint16 id, uint16 did, uint8 value)
{
    uint8 data = 0u;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventFreezeFrameDataEx(id, 1u, did, &data, &size));
    TEST_ASSERT_EQUAL_UINT16(1u, size);
    TEST_ASSERT_EQUAL_UINT8(value, data);
}

static void expect_group(uint16 id, uint8 record, uint8 first, uint8 second,
                         uint8 third)
{
    uint8 data[4] = { 0u, 0u, 0u, 0xa5u };
    const uint8 expected[] = { first, second, third, 0xa5u };
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventFreezeFrameDataEx(id, record, 0xf1a1u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(3u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(data));
}

static void filter_count(uint16 expected)
{
    uint16 count = 0xffffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNumberOfFreezeFrameRecords(0u, &count));
    TEST_ASSERT_EQUAL_UINT16(expected, count);
}

static void start_filter(uint16 expected)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetFreezeFrameRecordFilter(0u, DEM_DTC_FORMAT_UDS));
    filter_count(expected);
}

static void filtered(uint32 code, uint8 number)
{
    uint32 actual = 42u;
    uint8 slot = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextFilteredRecord(0u, &actual, &slot));
    TEST_ASSERT_EQUAL_UINT32(code, actual);
    TEST_ASSERT_EQUAL_UINT8(number, slot);
}

static void filter_end(void)
{
    uint32 code = 42u;
    uint8 number = 7u;
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFilteredRecord(0u, &code, &number));
    TEST_ASSERT_EQUAL_UINT32(42u, code);
    TEST_ASSERT_EQUAL_UINT8(7u, number);
}

static void snapshot_size(uint32 expected)
{
    uint32 total = 0xffffffffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetSizeOfFreezeFrameSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(expected, total);
}

static void snapshot_end(void)
{
    uint8 data = 0x5au;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFreezeFrameData(0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(0x5au, data);
    TEST_ASSERT_EQUAL_UINT16(1u, size);
}

/* Two consecutive elements share F1A1. The next DID has a lower ID. */
static void snapshot_group(uint8 number, uint8 value, boolean failed)
{
    const uint8 expected[] = { number,
                               2u,
                               0xf1u,
                               0xa1u,
                               value,
                               failed ? 0xffu : 0x34u,
                               failed ? 0xffu : 0x56u,
                               1u,
                               0x23u,
                               0x78u };
    uint8 data[11];
    (void)memset(data, 0xa5, sizeof(data));
    for (uint16 capacity = 0u; capacity < sizeof(expected); ++capacity) {
        uint16 small = capacity;
        TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                                Dem_GetNextFreezeFrameData(0u, data, &small));
        TEST_ASSERT_EQUAL_UINT16(capacity, small);
        TEST_ASSERT_EACH_EQUAL_UINT8(0xa5u, data, sizeof(data));
    }
    uint16 size = sizeof(expected);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFreezeFrameData(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(expected), size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT8(0xa5u, data[10]);
}

/* Sweep every single number independently of the wildcard cursor.
 * The first combined failure leaves some configured rows empty. */
static boolean supports_group(uint8 number)
{
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    for (uint32 i = 0u; i < AOSAR_DEM_FREEZE_RECORD_COUNT; ++i) {
        if (Aosar_DemFreezeRecords[i].DtcIndex == 1u &&
            Aosar_DemFreezeRecords[i].RecordNumber == number) {
            return TRUE;
        }
    }
    return FALSE;
#elif defined(AOSAR_DEM_FREEZE_MULTIPLE)
    return (number != 0u) && (number <= Aosar_DemFreezeLimits[1]);
#else
    return number == 1u;
#endif
}

static void test_snapshot_numbers(void)
{
    fail_event(1u);
    selected(PRIMARY, GROUP_CODE);
    const unsigned before = calls;
    for (uint16 n = 0u; n < 255u; ++n) {
        const uint8 number = (uint8)n;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, number));
        if (!supports_group(number)) {
            uint32 total = 23u;
            TEST_ASSERT_EQUAL_UINT8(
                DEM_NO_SUCH_ELEMENT,
                Dem_GetSizeOfFreezeFrameSelection(0u, &total));
            TEST_ASSERT_EQUAL_UINT32(23u, total);
        } else {
            uint8 sample[3];
            uint16 length = sizeof(sample);
            const Std_ReturnType result = Dem_GetEventFreezeFrameDataEx(
                2u, number, 0xf1a1u, sample, &length);
            if (result == E_OK) {
                TEST_ASSERT_EQUAL_UINT16(3u, length);
                snapshot_size(10u);
                snapshot_group(number, 0x12u, FALSE);
            } else {
                TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT, result);
                uint8 data = 0x5au;
                uint16 size = 0u;
                snapshot_size(0u);
                TEST_ASSERT_EQUAL_UINT8(
                    E_OK, Dem_GetNextFreezeFrameData(0u, &data, &size));
                TEST_ASSERT_EQUAL_UINT16(0u, size);
                TEST_ASSERT_EQUAL_UINT8(0x5au, data);
            }
        }
        snapshot_end();
    }
    TEST_ASSERT_EQUAL_UINT(before, calls);
}

/* Cross-check the primary list against both complete DTC selections. */
static void verify_frame_list(void)
{
    const unsigned before = calls;
    const uint32 codes[] = { SINGLE, GROUP_CODE };
    uint16 matched = 0u;
    uint16 n = 0xffffu;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetFreezeFrameRecordFilter(0u, DEM_DTC_FORMAT_UDS));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNumberOfFreezeFrameRecords(0u, &n));
    for (unsigned i = 0; i < 2u; ++i) {
        selected(PRIMARY, codes[i]);
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 255u));
        uint32 size = 0u;
        TEST_ASSERT_EQUAL_UINT8(E_OK,
                                Dem_GetSizeOfFreezeFrameSelection(0u, &size));
        while (size > 0u) {
            uint8 data[12];
            uint16 length = sizeof data;
            TEST_ASSERT_EQUAL_UINT8(
                E_OK, Dem_GetNextFreezeFrameData(0u, data, &length));
            TEST_ASSERT_TRUE(length > 0u && length <= size);
            size -= length;
            filtered(codes[i], data[0]);
            ++matched;
            filter_count(n);
        }
        snapshot_end();
    }
    TEST_ASSERT_EQUAL_UINT16(n, matched);
    filter_end();
    filter_end();
    TEST_ASSERT_EQUAL_UINT(before, calls);
}

static void test_filter_lifecycle(void)
{
    start_filter(0u);
    filter_end();
    fail_event(1u);
    filter_end();
    verify_frame_list();
    fail_event(2u);
    verify_frame_list();
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    fail_event(65535u);
    verify_frame_list();
    clear(SERVICE, GROUP_CODE);
    verify_frame_list();
    fail_event(13u);
    verify_frame_list();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    verify_frame_list();
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    filter_count(0u);
    filter_end();
    fail_event(11u);
    verify_frame_list();
    fail_event(13u);
    verify_frame_list();
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    verify_frame_list();
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetFreezeFrameRecordFilter(0u, DEM_DTC_FORMAT_UDS));
    clear(PRIMARY, GROUP_CODE);
    filter_count(0u);
    filter_end();
    fail_event(1u);
    verify_frame_list();
    Dem_Shutdown();
    boot();
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    uint16 count = 778u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNumberOfFreezeFrameRecords(0u, &count));
    TEST_ASSERT_EQUAL_UINT16(778u, count);
#endif
    verify_frame_list();
}

static void test_filter_sequence(void)
{
    uint32 seed = 0x4782u;
    const uint16 events[] = { 1u, 2u, 11u, 13u, 65535u };
    for (unsigned i = 0u; i < 512u; ++i) {
        /* Reproduce the original 32-bit sequence, including wraparound. */
        seed = (uint32)((uint64)seed * 48271u) % 2147483647u;
        const uint32 op = seed % 32u;
        const boolean odd = (op & 1u) != 0u;
        if (op < 18u) {
            report(events[(seed >> 9u) % 5u],
                   odd ? DEM_EVENT_STATUS_FAILED : DEM_EVENT_STATUS_PASSED);
            Dem_MainFunction();
        } else if (op < 21u) {
            clear(PRIMARY,
                  (op == 18u) ? SINGLE : ((op == 19u) ? GROUP_CODE : URGENT));
        } else if (op < 23u) {
            clear((op == 21u) ? SERVICE : PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
        } else if (op == 23u) {
            Dem_Shutdown();
            boot();
        } else if (op < 28u) {
            TEST_ASSERT_EQUAL_UINT8(E_OK,
                                    Dem_RestartOperationCycle(odd ? 0u : 7u));
            Dem_MainFunction();
        } else {
            selected(PRIMARY, GROUP_CODE);
            TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
            fail_event(odd ? 1u : 2u);
            verify_frame_list();
            TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
        }
        verify_frame_list();
    }
}

#ifdef AOSAR_DEM_DTC_SUPPRESSION
static void test_hidden_frames(void)
{
#ifdef TEST_FRAME_POLICIES
    const uint8 number = 0x10u;
#else
    const uint8 number = 1u;
#endif
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, number));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    fail_event(1u);
    start_filter(0u);
    filter_end();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    uint32 total = 42u;
    uint16 size = 1u;
    uint8 data = 0x5au;
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC,
                            Dem_GetSizeOfFreezeFrameSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(42u, total);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC,
                            Dem_GetNextFreezeFrameData(0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT16(1u, size);
    TEST_ASSERT_EQUAL_UINT8(0x5au, data);
    const unsigned before = calls;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
    snapshot_size(10u);
    snapshot_group(number, 0x12u, FALSE);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    verify_frame_list();
}
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */

static void test_snapshot_read(void)
{
#ifdef TEST_FRAME_POLICIES
    const uint8 number = 0x10u;
#else
    const uint8 number = 1u;
#endif /* defined(TEST_FRAME_POLICIES) */
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 0u));
    uint32 total = 42u;
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetSizeOfFreezeFrameSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(42u, total);
    snapshot_end();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, number));
    snapshot_size(0u);
    uint8 data = 0x5au;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFreezeFrameData(0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT16(0u, size);
    TEST_ASSERT_EQUAL_UINT8(0x5au, data);
    snapshot_end();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, number));
    start_filter(0u);
    checkCapture = TRUE;
    fail_event(1u);
    checkCapture = FALSE;
    filtered(GROUP_CODE, number);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    const unsigned before = calls;
    snapshot_size(10u);
    voltage = 0x67u;
    fail_event(2u);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    snapshot_group(number, 0x12u, FALSE);
    snapshot_end();
    snapshot_size(10u);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    clear(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 0xffu));
    snapshot_size(0u);
    snapshot_end();
}

#if !defined(AOSAR_DEM_FREEZE_RECORD_COUNT) || \
    defined(AOSAR_DEM_FREEZE_MONITOR_COUNT)
static void expect_failure(uint8 api)
{
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    const host_det_event *event = host_det_get(0u);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(54u, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(api, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(0x30u, event->error_id);
}
#endif /* Calculated frames or monitor readers */

#ifdef TEST_FRAME_POLICIES
static void ignition(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
}

static void pair(uint8 first, uint8 initial, uint8 latest)
{
    expect_group(1u, first, initial, 0x34u, 0x56u);
    expect_group(2u, (uint8)(first + 1u), latest, 0x34u, 0x56u);
}

#ifdef AOSAR_NATIVE_DEM_NVM
/* SWS_Dem_00163. A second member confirms the combined code while
 * TF remains high. Only a completed passing cycle clears pending. */
static void test_trigger_policies(void)
{
#ifdef TEST_FRAME_THRESHOLD
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
#else
    fail_event(65535u);
#endif /* defined(TEST_FRAME_THRESHOLD) */
    fail_event(1u);
    absent(2u, 0x40u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    voltage = 0x22u;
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    voltage = 0x33u;
    fail_event(2u);
    pair(0x10u, 0x12u, 0x22u);
    pair(0x20u, 0x12u, 0x12u);
    pair(0x30u, 0x12u, 0x12u);
    pair(0x40u, 0x33u, 0x33u);
    ignition();
    voltage = 0x44u;
    fail_event(1u);
    pair(0x10u, 0x12u, 0x22u);
    pair(0x20u, 0x12u, 0x44u);
    ignition();
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(2u, DEM_EVENT_STATUS_PASSED);
    ignition();
    voltage = 0x55u;
    fail_event(1u);
    Dem_Shutdown();
    boot();
    pair(0x10u, 0x12u, 0x55u);
    pair(0x20u, 0x12u, 0x55u);
    pair(0x30u, 0x12u, 0x55u);
    pair(0x40u, 0x33u, 0x33u);
    clear(PRIMARY, GROUP_CODE);
    absent(1u, 0x11u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    expect_byte(65535u, 0xf1a1u, 0x9au);
}

/* SWS_Dem_00167. Only qualified results survive the early window. */
static void test_early_triggers(void)
{
    Dem_Shutdown();
    Dem_PreInit();
#ifdef TEST_FRAME_THRESHOLD
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_MainFunction();
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    absent(65535u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    absent(11u, 1u, 0u, DEM_NO_SUCH_ELEMENT);
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    expect_byte(65535u, 0xf1a1u, 0x9au);
    TEST_ASSERT_EQUAL_UINT(1u, calls);
#else
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_MainFunction();
    Dem_MainFunction();
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, calls);
    expect_byte(11u, 0u, 0x7au);
    Dem_Shutdown();
    Dem_PreInit();
    report(11u, DEM_EVENT_STATUS_FAILED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(4u, calls);
#endif /* defined(TEST_FRAME_THRESHOLD) */
}

/* SWS_Dem_01308. Repeated FAILED needs no pass or change of member.
 * Keep the first write separate from both deferred replacements. */
static void test_every_failed(void)
{
    advance = TRUE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    fail_event(1u);
#ifdef TEST_FRAME_THRESHOLD
    const uint32 initial = 10u;
    const uint32 data = PAYLOAD + AOSAR_DEM_FREEZE_RECORD_COUNT + 5u;
#else
    const uint32 initial = 8u;
    const uint32 data = PAYLOAD + AOSAR_DEM_FREEZE_RECORD_COUNT;
#endif /* defined(TEST_FRAME_THRESHOLD) */
    TEST_ASSERT_EQUAL_UINT(3u * (initial + 2u), calls);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(0x19u, image[data + 37u]);
    pair(0x50u, 0x18u, (uint8)(0x13u + initial));
    pair(0x10u, 0x12u, 0x13u);
    advance = FALSE;
    voltage = 0x42u;
    fail_event(2u);
    pair(0x50u, 0x18u, 0x42u);
    pair(0x10u, 0x12u, 0x13u);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0x19u, image[data + 37u]);
    voltage = 0xffu;
    rejectWrite = FALSE;
    Dem_Shutdown();
    boot();
    pair(0x50u, 0x18u, 0x42u);
    clear(PRIMARY, GROUP_CODE);
    voltage = 0x45u;
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    absent(1u, 0x51u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    pair(0x50u, 0x45u, 0x45u);
}

#ifdef TEST_FRAME_THRESHOLD
#define GATES (PAYLOAD + AOSAR_DEM_FREEZE_RECORD_COUNT)

static void crossing(uint16 id)
{
    report(id, DEM_EVENT_STATUS_PREPASSED);
    report(id, DEM_EVENT_STATUS_PREFAILED);
    report(id, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
}

static void test_counter_threshold(void)
{
    crossing(1u);
    resident(GROUP_CODE, TRUE);
    pair(0x60u, 0x12u, 0x12u);
    absent(1u, 0x10u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT8(1u, image[GATES + 1u]);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    Dem_Shutdown();
    boot();
    voltage = 0x22u;
    crossing(2u);
    TEST_ASSERT_EQUAL_UINT(6u, calls);
    pair(0x60u, 0x12u, 0x12u);
    ignition();
    Dem_Shutdown();
    boot();
    crossing(2u);
    pair(0x60u, 0x12u, 0x22u);
    TEST_ASSERT_EQUAL_UINT(9u, calls);
    clear(PRIMARY, GROUP_CODE);
    crossing(1u);
    resident(GROUP_CODE, FALSE);
    ignition();
    crossing(1u);
    pair(0x60u, 0x22u, 0x22u);
}

static void test_threshold_retry(void)
{
    fail_event(13u);
    crossing(1u);
    resident(GROUP_CODE, FALSE);
    clear(PRIMARY, URGENT);
    rejectWrite = TRUE;
    crossing(1u);
    pair(0x60u, 0x12u, 0x12u);
    rejectWrite = FALSE;
    Dem_Shutdown();
    boot();
    pair(0x60u, 0x12u, 0x12u);
    Dem_Shutdown();
    uint8 saved[sizeof(image)];
    (void)memcpy(saved, image, sizeof(image));
    /* Leave a valid gate but remove both FDC samples. No failure
     * justifies the preliminary slot in this otherwise valid block. */
    image[FLAGS + 1u] = 0u;
    image[PAYLOAD + 11u] = 0u;
    image[PAYLOAD + 12u] = 0u;
    (void)memset(&image[GATES + 5u], 0, AOSAR_DEM_FREEZE_BYTES);
    status_crc(image);
    boot();
    resident(GROUP_CODE, FALSE);
    Dem_Shutdown();
    (void)memcpy(image, saved, sizeof(image));
    image[GATES + 1u] = 2u;
    status_crc(image);
    boot();
    resident(GROUP_CODE, FALSE);
}

static void test_timer_and_monitor(void)
{
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    Dem_MainFunction();
    expect_byte(11u, 0u, 0x7au);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(1u, calls);
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    service = 0xa5u;
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    expect_byte(65535u, 0xf1a1u, 0x9au);
    TEST_ASSERT_EQUAL_UINT(2u, calls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(255u));
    Dem_MainFunction();
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    expect_byte(65535u, 0xf1a1u, 0xa5u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_MainFunction();
    report(11u, DEM_EVENT_STATUS_PASSED);
    fail_event(11u);
    TEST_ASSERT_EQUAL_UINT(4u, calls);
}
#endif /* defined(TEST_FRAME_THRESHOLD) */
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

#elif defined(AOSAR_DEM_FREEZE_RECORD_COUNT)
/* The confirmed record is first in the table but can arrive last. */
static void test_configured(void)
{
    advance = TRUE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    expect_group(1u, 0x37u, 0x16u, 0x34u, 0x56u);
    expect_group(2u, 0x7fu, 0x14u, 0x34u, 0x56u);
    expect_group(2u, 6u, 0x15u, 0x34u, 0x56u);
    absent(2u, 0x80u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    absent(2u, 0xffu, 0xf1a1u, E_NOT_OK);
    absent(2u, 2u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    absent(2u, 0x37u, 0xf1a1u, DEM_BUFFER_TOO_SMALL);
    /* Skip the empty 0x80 at the head and retain configuration order. */
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 0xffu));
    snapshot_size(40u);
    start_filter(4u);
    filtered(GROUP_CODE, 1u);
    filter_count(4u);
    snapshot_group(1u, 0x12u, FALSE);
    filtered(GROUP_CODE, 0x37u);
    filtered(GROUP_CODE, 0x7fu);
    filtered(GROUP_CODE, 6u);
    filter_end();
    snapshot_size(40u);
    snapshot_group(0x37u, 0x16u, FALSE);
    snapshot_group(0x7fu, 0x14u, FALSE);
    snapshot_group(6u, 0x15u, FALSE);
    snapshot_end();
    TEST_ASSERT_EQUAL_UINT(15u, calls);
    fail_event(2u);
    expect_group(1u, 0x80u, 0x17u, 0x34u, 0x56u);
    TEST_ASSERT_EQUAL_UINT(18u, calls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
    fail_event(1u);
    expect_group(2u, 0x7fu, 0x18u, 0x34u, 0x56u);
    expect_group(1u, 0x37u, 0x16u, 0x34u, 0x56u);
    TEST_ASSERT_EQUAL_UINT(21u, calls);
    fail_event(65535u);
    clear(PRIMARY, GROUP_CODE);
    absent(2u, 0x37u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    expect_byte(65535u, 0xf1a1u, 0x9au);
    reject = TRUE;
    fail_event(1u);
    expect_group(1u, 1u, 0x19u, 0xffu, 0xffu);
    absent(1u, 0x80u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
}

static void test_configured_early(void)
{
    fail_event(11u);
    Dem_Shutdown();
    Dem_PreInit();
    report(11u, DEM_EVENT_STATUS_PASSED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT(1u, calls);
    Dem_MainFunction();
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    TEST_ASSERT_EQUAL_UINT(1u, calls);
#else
    TEST_ASSERT_EQUAL_UINT(2u, calls);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_MainFunction();
    report(11u, DEM_EVENT_STATUS_PASSED);
    for (uint32 i = 0u; i < 2u; ++i) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
        Dem_MainFunction();
    }
    absent(11u, 0xfeu, 0u, DEM_NO_SUCH_ELEMENT);
}

/* SWS_Dem_00798. Only TFTOC rises after a failed allocation.
 * Re-admit without manufacturing another testFailed sample. */
static void test_cycle_retry(void)
{
    fail_event(13u);
    fail_event(1u);
    fail_event(2u);
    resident(GROUP_CODE, FALSE);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    clear(PRIMARY, URGENT);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
    fail_event(1u);
    resident(GROUP_CODE, TRUE);
    expect_group(2u, 0x7fu, 0x12u, 0x34u, 0x56u);
    absent(1u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    absent(1u, 0x80u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT(3u, calls);
}

static void test_configured_release(void)
{
    fail_event(11u);
    uint8 value = 0u;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventFreezeFrameDataEx(11u, 0xfeu, 0u, &value, &size));
    TEST_ASSERT_EQUAL_UINT8(0x7au, value);
    fail_event(13u);
    absent(11u, 0xfeu, 0u, DEM_NO_SUCH_ELEMENT);
    fail_event(1u);
    absent(1u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    clear(PRIMARY, URGENT);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    Dem_Shutdown();
    boot();
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
#else
    absent(1u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
}

#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
static void test_sparse_image(void)
{
    fail_event(65535u);
    advance = TRUE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    const uint8 flags[] = { 0u, 4u, 0u, 0u, 0u, 0u, 0u, 1u, 1u, 1u, 1u, 0u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(flags, &image[FLAGS], sizeof(flags));
    TEST_ASSERT_EQUAL_UINT8(
        0x13u, image[PAYLOAD + AOSAR_DEM_FREEZE_RECORD_COUNT + 9u]);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(
        0x13u, image[PAYLOAD + AOSAR_DEM_FREEZE_RECORD_COUNT + 9u]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(
        0x16u, image[PAYLOAD + AOSAR_DEM_FREEZE_RECORD_COUNT + 9u]);
    boot();
    expect_byte(65535u, 0xf1a1u, 0x9au);
    expect_group(2u, 0x37u, 0x16u, 0x34u, 0x56u);
    absent(1u, 0x80u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT(16u, calls);
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
    service = 0xaau;
    report(65535u, DEM_EVENT_STATUS_PASSED);
    fail_event(65535u);
    uint8 latest = 0u;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventFreezeFrameDataEx(
                                      65535u, 0xffu, 0xf1a1u, &latest, &size));
    TEST_ASSERT_EQUAL_UINT8(0xaau, latest);
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
    fail_event(13u);
    Dem_Shutdown();
    boot();
    absent(2u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    expect_byte(65535u, 0xf1a1u, 0x9au);
}

static void test_bad_records(void)
{
    uint8 saved[sizeof(image)];
    rejectWrite = TRUE;
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(0u, image[3]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    (void)memcpy(saved, image, sizeof(image));
    const uint8 offsets[] = { 1u, 6u, 7u, 13u, 11u };
    for (uint32 i = 0u; i < sizeof(offsets); ++i) {
        (void)memcpy(image, saved, sizeof(image));
        image[FLAGS + offsets[i]] ^= 1u;
        status_crc(image);
        boot();
        resident(GROUP_CODE, FALSE);
        Dem_Shutdown();
    }
    (void)memcpy(image, saved, sizeof(image));
    image[FLAGS + 7u] = 2u;
    status_crc(image);
    boot();
    resident(GROUP_CODE, FALSE);
    TEST_ASSERT_EQUAL_UINT(12u, calls);
}
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#else
static void test_first_record(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    absent(1u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    Dem_MainFunction();
    expect_group(2u, 0xffu, 0x12u, 0x34u, 0x56u);
    expect_byte(1u, 0x123u, 0x78u);
    voltage = 0xabu;
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    fail_event(2u);
    expect_group(1u, 1u, 0x12u, 0x34u, 0x56u);
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
    expect_group(2u, 2u, 0xabu, 0x34u, 0x56u);
    TEST_ASSERT_EQUAL_UINT(6u, calls);
#else
    TEST_ASSERT_EQUAL_UINT(3u, calls);
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
    fail_event(65535u);
    clear(PRIMARY, GROUP_CODE);
    absent(2u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    expect_byte(65535u, 0xf1a1u, 0x9au);
    fail_event(2u);
    expect_group(1u, 1u, 0xabu, 0x34u, 0x56u);
    clear(SERVICE, DEM_DTC_GROUP_ALL_DTCS);
    absent(65535u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    expect_byte(2u, 0x123u, 0x78u);
}

static void test_reader_failure(void)
{
    reject = TRUE;
    fail_event(1u);
    expect_group(1u, 1u, 0x12u, 0xffu, 0xffu);
    expect_byte(2u, 0x123u, 0x78u);
    expect_failure(0x55u);
}

static void test_shutdown_capture(void)
{
    reject = TRUE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_Shutdown();
    expect_failure(0x03u);
    boot();
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    expect_group(2u, 1u, 0x12u, 0xffu, 0xffu);
#else
    absent(1u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
    TEST_ASSERT_EQUAL_UINT(3u, calls);
}

static void test_rejection(void)
{
    fail_event(1u);
    absent(1u, 1u, 0xf1a1u, DEM_BUFFER_TOO_SMALL);
    absent(1u, 0u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    absent(1u, 2u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    absent(1u, 1u, 0xffffu, DEM_NO_SUCH_ELEMENT);
    absent(21u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    absent(0u, 1u, 0xf1a1u, E_NOT_OK);
    uint16 size = 1u;
    uint8 data = 0x56u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventFreezeFrameDataEx(
                                          1u, 1u, 0x123u, NULL_PTR, &size));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetEventFreezeFrameDataEx(
                                          1u, 1u, 0x123u, &data, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(0x56u, data);
    TEST_ASSERT_EQUAL_UINT16(1u, size);
#endif /* (DEM_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT(3u, calls);
}

static void test_displacement(void)
{
    fail_event(11u);
    expect_byte(11u, 0u, 0x7au);
    fail_event(13u);
    absent(11u, 1u, 0u, DEM_NO_SUCH_ELEMENT);
    fail_event(1u);
    absent(1u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT(1u, calls);
    clear(PRIMARY, URGENT);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    expect_byte(1u, 0x123u, 0x78u);
}

#ifdef AOSAR_NATIVE_DEM_NVM
static void test_early_report(void)
{
    Dem_Shutdown();
    Dem_PreInit();
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    Dem_MainFunction();
    expect_byte(11u, 0u, 0x7au);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(AOSAR_DEM_NVM_STATE_VERSION, image[3]);
    Dem_PreInit();
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    expect_byte(11u, 0u, 0x7au);
#else
    absent(11u, 1u, 0u, DEM_NO_SUCH_ELEMENT);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
    TEST_ASSERT_EQUAL_UINT(1u, calls);
    Dem_Shutdown();
    Dem_PreInit();
    report(11u, DEM_EVENT_STATUS_PASSED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    expect_byte(11u, 0u, 0x7au);
#if defined(AOSAR_DEM_NVM_FREEZE_BYTES) && !defined(AOSAR_DEM_FREEZE_MULTIPLE)
    TEST_ASSERT_EQUAL_UINT(1u, calls);
#else
    TEST_ASSERT_EQUAL_UINT(2u, calls);
#endif /* Single persistent record or a new sample */
}
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
static void test_restore(void)
{
    uint8 first[sizeof(image)];
    fail_event(65535u);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, image[FLAGS + 1u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[FLAGS + 3u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[SERVICE_OFFSET]);
    (void)memcpy(first, image, sizeof(first));
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    boot();
    expect_byte(65535u, 0xf1a1u, 0x9au);
    Dem_Shutdown();

    /* Simulate power loss before the deferred key was committed. */
    (void)memcpy(image, first, sizeof(image));
    voltage = 0xabu;
    boot();
    absent(65535u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    expect_group(2u, 0xffu, 0x12u, 0x34u, 0x56u);
#ifdef AOSAR_DEM_OCCURRENCE
    uint8 count = 0u;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 1u, &count, &size));
    TEST_ASSERT_EQUAL_UINT8(1u, count);
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT(4u, calls);
    boot();
    clear(PRIMARY, GROUP_CODE);
    fail_event(2u);
    Dem_Shutdown();
    boot();
    expect_group(1u, 1u, 0xabu, 0x34u, 0x56u);
    start_filter(1u);
    fail_event(13u);
    filter_count(0u);
    filter_end();
    TEST_ASSERT_EQUAL_UINT8(0u, image[FLAGS + 1u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[GROUP_OFFSET]);
    Dem_Shutdown();
    boot();
    resident(URGENT, TRUE);
    absent(1u, 1u, 0x123u, DEM_NO_SUCH_ELEMENT);
}

static void test_retry(void)
{
    rejectWrite = TRUE;
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    voltage = 0xabu;
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT8(0u, image[3]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    boot();
    start_filter(1u);
    filtered(GROUP_CODE, 1u);
    filter_end();
    expect_group(1u, 1u, 0x12u, 0x34u, 0x56u);
    TEST_ASSERT_EQUAL_UINT(3u, calls);
}

static void test_invalid_image(void)
{
    uint8 saved[sizeof(image)];
    const uint8 offsets[] = { FLAGS,      FLAGS + 1u,     FLAGS + 1u,
                              FLAGS + 2u, SERVICE_OFFSET, 4u,
                              3u };
    const uint8 masks[] = { 1u, 5u, 1u, 1u, 1u, 1u, 2u };
    fail_event(1u);
    Dem_Shutdown();
    (void)memcpy(saved, image, sizeof(saved));
    for (uint32 i = 0u; i < sizeof(offsets); ++i) {
        (void)memcpy(image, saved, sizeof(image));
        image[offsets[i]] ^= masks[i];
        status_crc(image);
        boot();
        resident(GROUP_CODE, FALSE);
        absent(1u, 1u, 0x123u, DEM_NO_SUCH_ELEMENT);
        Dem_Shutdown();
    }
    /* A zero sample and an absent sample have different meanings. */
    (void)memcpy(image, saved, sizeof(image));
    (void)memset(&image[PAYLOAD], 0, 6u);
    status_crc(image);
    boot();
    expect_group(1u, 1u, 0u, 0u, 0u);
    Dem_Shutdown();
    image[FLAGS + 1u] = 0u;
    status_crc(image);
    boot();
    resident(GROUP_CODE, TRUE);
    fail_event(1u);
    absent(2u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT(3u, calls);
}
#else
static void test_restore(void)
{
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
    /* Draining the report also attempted a first write before shutdown. */
    const unsigned attempts = 3u;
#else
    const unsigned attempts = 2u;
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */
    report(1u, DEM_EVENT_STATUS_FAILED);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(3u, calls);
    TEST_ASSERT_EQUAL_UINT8(0u, image[3]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(3u, calls);
    TEST_ASSERT_EQUAL_UINT(attempts, writes);
    TEST_ASSERT_EQUAL_UINT8(AOSAR_DEM_NVM_STATE_VERSION, image[3]);
    boot();
    resident(GROUP_CODE, TRUE);
    fail_event(1u);
    absent(1u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT(3u, calls);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(attempts, writes);
    boot();
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    expect_byte(2u, 0x123u, 0x78u);
    TEST_ASSERT_EQUAL_UINT(6u, calls);
}
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */

static void test_aging(void)
{
    fail_event(11u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_MainFunction();
    report(11u, DEM_EVENT_STATUS_PASSED);
    for (uint8 i = 0u; i < 2u; ++i) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
        Dem_MainFunction();
    }
    absent(11u, 1u, 0u, DEM_NO_SUCH_ELEMENT);
    Dem_Shutdown();
    boot();
    absent(11u, 1u, 0u, DEM_NO_SUCH_ELEMENT);
    fail_event(11u);
    expect_byte(11u, 0u, 0x7au);
    TEST_ASSERT_EQUAL_UINT(2u, calls);
}
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */

#ifdef AOSAR_DEM_FREEZE_MULTIPLE
static void test_multiple(void)
{
    advance = TRUE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    expect_group(1u, 0xffu, 0x13u, 0x34u, 0x56u);
    absent(1u, 3u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    uint8 state = 0u;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventFreezeFrameDataEx(2u, 2u, 0x123u, &state, &size));
    TEST_ASSERT_EQUAL_UINT8(0x78u, state);
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, image[FLAGS + 1u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[GROUP_OFFSET + 4u]);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    expect_group(2u, 3u, 0x14u, 0x34u, 0x56u);
    reject = TRUE;
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    expect_group(1u, 0xffu, 0x15u, 0xffu, 0xffu);
    absent(1u, 4u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    absent(1u, 3u, 0xf1a1u, DEM_BUFFER_TOO_SMALL);
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(1u, image[FLAGS + 1u]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(3u, image[FLAGS + 1u]);
    boot();
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    expect_group(1u, 2u, 0x13u, 0x34u, 0x56u);
    expect_group(2u, 3u, 0x15u, 0xffu, 0xffu);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 0xffu));
    start_filter(3u);
    filtered(GROUP_CODE, 1u);
    start_filter(3u);
    filtered(GROUP_CODE, 1u);
    filtered(GROUP_CODE, 2u);
    filtered(GROUP_CODE, 3u);
    filter_end();
    snapshot_size(30u);
    snapshot_group(1u, 0x12u, FALSE);
    snapshot_group(2u, 0x13u, FALSE);
    snapshot_group(3u, 0x15u, TRUE);
    snapshot_end();
    TEST_ASSERT_EQUAL_UINT(12u, calls);
    clear(PRIMARY, GROUP_CODE);
    reject = FALSE;
    fail_event(2u);
    expect_group(1u, 0xffu, 0x16u, 0x34u, 0x56u);
    absent(1u, 2u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    TEST_ASSERT_EQUAL_UINT8(1u, image[FLAGS + 1u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[GROUP_OFFSET + 8u]);
    /* Even a CRC-correct image must not carry stale record bytes. */
    Dem_Shutdown();
    image[GROUP_OFFSET + 4u] = 1u;
    status_crc(image);
    boot();
    resident(GROUP_CODE, FALSE);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
}

#ifndef AOSAR_NATIVE_DEM_NVM
/* Full network history followed by a second DTC. The user copy of
 * GROUP_CODE must not increase the 16-bit count. */
static void test_primary_limit(void)
{
    fail_event(1u);
    fail_event(65535u);
    for (uint32 i = 0u; i < 256u; ++i) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
        Dem_MainFunction();
        report(11u, DEM_EVENT_STATUS_PASSED);
        fail_event(11u);
    }
    start_filter(256u);
    for (uint32 i = 1u; i <= 255u; ++i) {
        filtered(0x100u, (uint8)i);
    }
    filter_count(256u);
    filtered(GROUP_CODE, 1u);
    filter_end();
}
#endif /* RAM profile */

static void test_last_number(void)
{
    for (uint32 i = 1u; i <= 255u; ++i) {
        service = (uint8)i;
        report(65535u, DEM_EVENT_STATUS_PASSED);
        fail_event(65535u);
    }
    service = 0u;
    report(65535u, DEM_EVENT_STATUS_PASSED);
    fail_event(65535u);
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(255u, image[FLAGS + 3u]);
    boot();
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
    expect_byte(65535u, 0xf1a1u, 1u);
    for (uint32 i = 254u; i <= 255u; ++i) {
        uint8 data = 1u;
        uint16 size = 1u;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Dem_GetEventFreezeFrameDataEx(65535u, (uint8)i, 0xf1a1u,
                                                &data, &size));
        TEST_ASSERT_EQUAL_UINT8((i == 254u) ? 254u : 0u, data);
    }
    selected(SERVICE, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 0xffu));
    snapshot_size(1275u);
    start_filter(0u);
    filter_end();
    for (uint32 i = 1u; i <= 255u; ++i) {
        const uint8 expected[] = { (uint8)i, 1u, 0xf1u, 0xa1u,
                                   (i == 255u) ? 0u : (uint8)i };
        uint8 data[5];
        uint16 size = sizeof(data);
        TEST_ASSERT_EQUAL_UINT8(E_OK,
                                Dem_GetNextFreezeFrameData(0u, data, &size));
        TEST_ASSERT_EQUAL_UINT16(sizeof(data), size);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(expected));
    }
    snapshot_end();
    snapshot_size(1275u);
    TEST_ASSERT_EQUAL_UINT(256u, calls);
}
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */

#endif /* Configured or calculated numbering */

#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
static void prestore(uint16 id)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_PrestoreFreezeFrame(id));
}

static void released(uint16 id)
{
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_ClearPrestoredFreezeFrame(id));
}

#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
/* Candidates follow the old payload, before block padding and CRC. */
#define CANDIDATES (AOSAR_DEM_NVM_RECORD - 4u - AOSAR_DEM_NVM_PRESTORE_BYTES)
#define LAST_CANDIDATE (AOSAR_DEM_NVM_RECORD - 6u)

/* SWS_Dem_01320 to 01322. Restoring an unconsumed candidate neither calls
 * the readers nor publishes an event memory entry. */
static void test_saved_candidates(void)
{
    prestore(1u);
    voltage = 0x42u;
    prestore(1u);
    service = 0u;
    prestore(65535u);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, image[CANDIDATES]);
    TEST_ASSERT_EQUAL_UINT8(0x42u, image[CANDIDATES + 1u]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[LAST_CANDIDATE]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[LAST_CANDIDATE + 1u]);
    boot();
    memory(PRIMARY, 0u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_PrestoreFreezeFrame(2u));
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    boot();
    voltage = 0x64u;
    service = 0x99u;
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(7u, calls);
#ifdef TEST_FRAME_POLICIES
    pair(0x10u, 0x42u, 0x42u);
#else
    expect_group(2u, 1u, 0x42u, 0x34u, 0x56u);
#endif /* defined(TEST_FRAME_POLICIES) */
    released(1u);
    TEST_ASSERT_EQUAL_UINT8(0u, image[CANDIDATES]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[LAST_CANDIDATE]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[LAST_CANDIDATE + 1u]);
    Dem_Shutdown();
    boot();
    released(1u);
#ifdef TEST_FRAME_THRESHOLD
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
#else
    fail_event(65535u);
#endif /* defined(TEST_FRAME_THRESHOLD) */
    expect_byte(65535u, 0xf1a1u, 0u);
    released(65535u);
}

/* A first write cannot publish a deferred replacement in another origin.
 * A failed shutdown keeps the image frozen for the next attempt. */
static void test_candidate_retry(void)
{
    prestore(65535u);
    Dem_Shutdown();
    boot();
    service = 0x63u;
    prestore(65535u);
    prestore(1u);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(0x9au, image[LAST_CANDIDATE + 1u]);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0x9au, image[LAST_CANDIDATE + 1u]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0x63u, image[LAST_CANDIDATE + 1u]);
    boot();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(65535u));
    Dem_Shutdown();
    boot();
    released(65535u);
    prestore(1u);
    Dem_Shutdown();
    boot();
    clear(PRIMARY, GROUP_CODE);
    Dem_Shutdown();
    boot();
    released(1u);
}

#if (AOSAR_DEM_NVM_COUNT) == 0u
/* A pass before Init must use the recovered TF. A prior failure in the
 * same batch still owns its capture, even when the final result passes. */
static void test_early_candidate(void)
{
    prestore(1u);
    Dem_Shutdown();
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_Init(NULL_PTR);
    voltage = 0x42u;
    Dem_MainFunction();
    pair(0x10u, 0x12u, 0x12u);
    released(1u);
    fail_event(1u);
    prestore(1u);
    Dem_Shutdown();
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    released(1u);
    voltage = 0x53u;
    Dem_MainFunction();
    pair(0x10u, 0x12u, 0x53u);
}

/* A threshold change before a pass can confirm the previous trip.
 * Only the earlier confirmation may still use the old candidate. */
static void test_candidate_confirmation(void)
{
    fail_event(1u);
    voltage = 0x42u;
    prestore(1u);
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 3u));
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    voltage = 0x53u;
    Dem_MainFunction();
    pair(0x40u, 0x42u, 0x42u);
    pair(0x10u, 0x12u, 0x53u);
    released(1u);
}

/* SWS_Dem_00465. The first report repeats a stored failure. Its EVERY
 * row can use the candidate. A confirmation after recovery cannot. */
static void test_candidate_late_limit(void)
{
    fail_event(1u);
    voltage = 0x42u;
    prestore(1u);
    Dem_Shutdown();
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    Dem_Init(NULL_PTR);
    voltage = 0x53u;
    Dem_MainFunction();
    pair(0x50u, 0x12u, 0x42u);
    pair(0x40u, 0x53u, 0x53u);
    released(1u);
}

/* SWS_Dem_00787. Suppress the provisional TF rise when either the
 * reporting event or its sibling was already failed at shutdown. */
static void test_candidate_late_rise(void)
{
    for (uint16 member = 1u; member <= 2u; ++member) {
        fail_event(member);
        if (member == 2u) {
            ignition(); /* Event 2 cannot recover in its failing cycle. */
        }
        voltage = 0x42u;
        prestore(1u);
        Dem_Shutdown();
        Dem_PreInit();
        report(1u, DEM_EVENT_STATUS_FAILED);
        report(1u, DEM_EVENT_STATUS_PASSED);
        if (member == 2u) {
            report(2u, DEM_EVENT_STATUS_PASSED);
        }
        report(1u, DEM_EVENT_STATUS_FAILED);
        Dem_Init(NULL_PTR);
        voltage = 0x53u;
        Dem_MainFunction();
        pair(0x10u, 0x12u, 0x53u);
        pair(0x50u, 0x12u, 0x53u);
        released(1u);
        clear(PRIMARY, GROUP_CODE);
        voltage = 0x12u;
    }
}
#endif /* (AOSAR_DEM_NVM_COUNT) == 0u */

static void test_candidate_members(void)
{
    prestore(1u);
    prestore(2u);
    Dem_Shutdown();
    boot();
#if (AOSAR_DEM_PRESTORE_NVM_COUNT) != 3u
    released(2u);
#endif /* Volatile sibling */
    rejectWrite = TRUE;
    fail_event(1u);
    released(1u);
    TEST_ASSERT_EQUAL_UINT8(1u, image[CANDIDATES]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    boot();
    released(1u);
    TEST_ASSERT_EQUAL_UINT8(0u, image[CANDIDATES]);
#if (AOSAR_DEM_PRESTORE_NVM_COUNT) == 3u
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(2u));
#endif /* Persistent sibling */
}

/* SWS_Dem_01323. No partial restore on a bad second flag, orphan
 * payload, mismatched layout or more occupied rows than RAM slots. */
static void test_bad_candidates(void)
{
    prestore(1u);
    Dem_Shutdown();
    uint8 saved[AOSAR_DEM_NVM_BYTES];
    (void)memcpy(saved, image, sizeof(saved));
    const uint32 offsets[] = { LAST_CANDIDATE, LAST_CANDIDATE + 1u, 4u, 3u };
    for (uint32 i = 0u; i < 4u; ++i) {
        (void)memcpy(image, saved, sizeof(saved));
        image[offsets[i]] ^= 2u;
        status_crc(image);
        boot();
        released(1u);
        Dem_Shutdown();
        TEST_ASSERT_EQUAL_UINT8(0u, image[CANDIDATES]);
    }
#if (AOSAR_DEM_PRESTORE_NVM_COUNT) == 3u
    (void)memcpy(image, saved, sizeof(saved));
    image[CANDIDATES + 5u] = 1u;
    image[LAST_CANDIDATE] = 1u;
    status_crc(image);
    boot();
    released(1u);
    released(2u);
    released(65535u);
#else
    boot();
#endif /* More persistent events than slots */
}
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */

#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
static boolean protectGroup;

Std_ReturnType App_DemClearEventAllowedHigh(boolean *allowed)
{
    *allowed = !protectGroup;
    return E_OK;
}

/* Only the second member has a callback. Its veto also protects the
 * first member's prestored sample, independently of the published frame. */
static void test_protected_frame(void)
{
    fail_event(1u);
    voltage = 0x42u;
    prestore(1u);
    protectGroup = TRUE;
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    protectGroup = FALSE;
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0x42u, image[CANDIDATES + 1u]);
    boot();
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(1u));
    prestore(1u);
    clear(PRIMARY, GROUP_CODE);
    released(1u);
    memory(PRIMARY, 0u, FALSE);
}
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */

static void test_prestore_pool(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_PrestoreFreezeFrame(11u));
    released(11u);
    prestore(1u);
    prestore(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetMonitorStatus(1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetMonitorStatus(2u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(2u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_PrestoreFreezeFrame(65535u));
    prestore(1u);
    TEST_ASSERT_EQUAL_UINT(9u, calls);
    memory(PRIMARY, 0u, FALSE);
#ifdef AOSAR_NATIVE_DEM_NVM
    TEST_ASSERT_EQUAL_UINT(0u, writes);
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(2u));
    prestore(65535u);
    clear(PRIMARY, GROUP_CODE);
    released(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(65535u));
    prestore(1u);
    Dem_Shutdown();
    boot();
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(1u));
#else
    released(1u);
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
}

/* SWS_Dem_00464. Capture runs in the task and can use a candidate
 * supplied after the report. A later pass must not cancel the capture. */
static void test_prestore_before_task(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    prestore(1u);
    voltage = 0x61u;
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    released(1u);
    TEST_ASSERT_EQUAL_UINT(3u, calls);
#ifdef TEST_FRAME_POLICIES
    pair(0x10u, 0x12u, 0x12u);
#else
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
#endif /* defined(TEST_FRAME_POLICIES) */
}

static void test_prestore_rejected(void)
{
    fail_event(13u);
    prestore(1u);
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    Dem_Shutdown();
    boot();
    TEST_ASSERT_EQUAL_UINT8(1u, image[CANDIDATES]);
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
    fail_event(1u);
    resident(GROUP_CODE, FALSE);
    released(1u);
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    Dem_Shutdown();
    boot();
    released(1u);
    TEST_ASSERT_EQUAL_UINT8(0u, image[CANDIDATES]);
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
    clear(PRIMARY, URGENT);
    clear(PRIMARY, GROUP_CODE);
    voltage = 0x91u;
    fail_event(1u);
#ifdef TEST_FRAME_POLICIES
    pair(0x10u, 0x91u, 0x91u);
#else
    expect_group(2u, 1u, 0x91u, 0x34u, 0x56u);
#endif /* defined(TEST_FRAME_POLICIES) */
}

static void test_prestore_pass(void)
{
    fail_event(1u);
    prestore(1u);
    prestore(2u);
    report(2u, DEM_EVENT_STATUS_PASSED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    released(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(2u));
}

#ifdef TEST_FRAME_POLICIES
#ifdef AOSAR_NATIVE_DEM_NVM
/* SWS_Dem_00464, 00969. The restored failure makes the early limit
 * effective. No new FAILED report is needed to capture confirmation. */
static void test_prestore_early_limit(void)
{
    fail_event(1u);
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 3u));
    Dem_Init(NULL_PTR);
    voltage = 0x42u;
    prestore(1u);
    const unsigned before = calls;
    voltage = 0x53u;
    Dem_MainFunction();
    pair(0x40u, 0x42u, 0x42u);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    released(1u);
    Dem_Shutdown();
    boot();
    pair(0x40u, 0x42u, 0x42u);
}

#if (AOSAR_DEM_NVM_COUNT) == 0u
/* SWS_Dem_00167. Restore the previous failed cycle before deciding
 * which member confirmed the code. Both members can confirm here. */
static void test_prestore_early_failure(void)
{
    fail_event(1u);
    ignition();
    Dem_Shutdown();
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    voltage = 0x42u;
    prestore(1u);
    voltage = 0x53u;
    prestore(2u);
    voltage = 0x64u;
    Dem_MainFunction();
    pair(0x40u, 0x42u, 0x42u);
    pair(0x50u, 0x12u, 0x53u);
    released(1u);
    released(2u);
}

/* The first apparent rise repeats a stored failure. Discard that
 * prefix even when the true rising member has a later report. */
static void test_prestore_early_rise(void)
{
    fail_event(1u);
    Dem_Shutdown();
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    voltage = 0x42u;
    prestore(1u);
    voltage = 0x53u;
    prestore(2u);
    voltage = 0x64u;
    Dem_MainFunction();
    pair(0x10u, 0x12u, 0x53u);
    pair(0x40u, 0x53u, 0x53u);
    pair(0x50u, 0x12u, 0x53u);
    released(1u);
    released(2u);
}
#endif /* (AOSAR_DEM_NVM_COUNT) == 0u */

static void test_prestore_members(void)
{
    prestore(2u);
    voltage = 0x22u;
    prestore(1u);
    voltage = 0x33u;
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(2u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    pair(0x10u, 0x22u, 0x22u);
    pair(0x40u, 0x12u, 0x12u);
    pair(0x50u, 0x22u, 0x12u);
    TEST_ASSERT_EQUAL_UINT(6u, calls);
    released(1u);
    released(2u);
    fail_event(2u);
    pair(0x50u, 0x22u, 0x33u);
    TEST_ASSERT_EQUAL_UINT(9u, calls);
    Dem_Shutdown();
    boot();
    pair(0x50u, 0x22u, 0x33u);
}

#ifdef TEST_FRAME_THRESHOLD
static void test_prestore_threshold(void)
{
    prestore(1u);
    voltage = 0x23u;
    prestore(2u);
    rejectWrite = TRUE;
    crossing(2u);
    released(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(1u));
    pair(0x60u, 0x23u, 0x23u);
    TEST_ASSERT_EQUAL_UINT(6u, calls);
    rejectWrite = FALSE;
    Dem_Shutdown();
    boot();
    pair(0x60u, 0x23u, 0x23u);
    service = 0x24u;
    prestore(65535u);
    service = 0x25u;
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    expect_byte(65535u, 0xf1a1u, 0x24u);
    released(65535u);
}
#endif /* defined(TEST_FRAME_THRESHOLD) */
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#else
static void test_prestore_record(void)
{
    prestore(1u);
    voltage = 0x24u;
    reject = TRUE;
    prestore(1u);
    reject = FALSE;
    voltage = 0x36u;
    absent(2u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    fail_event(1u);
    released(1u);
    TEST_ASSERT_EQUAL_UINT(6u, calls);
    expect_group(2u, 1u, 0x24u, 0xffu, 0xffu);
#ifdef AOSAR_NATIVE_DEM_NVM
    TEST_ASSERT_EQUAL_UINT(1u, writes);
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
    prestore(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(1u));
    Dem_Shutdown();
    boot();
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    expect_group(1u, 1u, 0x24u, 0xffu, 0xffu);
#else
    absent(1u, 1u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
}
#endif /* defined(TEST_FRAME_POLICIES) */
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */

static void test_locked_snapshot_retry(void)
{
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 255u));
    snapshot_size(0u);
    fail_event(1u);
    snapshot_end();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 255u));
    /* Replay the same bytes while reports arrive between short retries. */
    uint32 total = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetSizeOfFreezeFrameSelection(0u, &total));
    TEST_ASSERT_TRUE(total > 0u && total <= 120u && total % 10u == 0u);
    const uint16 records = (uint16)(total / 10u);
    start_filter(records);
    uint8 expected[120];
    uint8 out[10];
    for (unsigned i = 0; i < total; i += 10u) {
        uint16 cap = 10u;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Dem_GetNextFreezeFrameData(0u, &expected[i], &cap));
        TEST_ASSERT_EQUAL_UINT16(10u, cap);
    }
    snapshot_end();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 255u));
    for (unsigned i = 0; i < total; i += 10u) {
        uint16 cap = 0;
        TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                                Dem_GetNextFreezeFrameData(0u, out, &cap));
        TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
        TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
        voltage = (uint8)(0x80u + i);
        report(1u, DEM_EVENT_STATUS_PASSED);
        fail_event(2u);
        snapshot_size(total);
        filtered(GROUP_CODE, expected[i]);
        filter_count(records);
        cap = 10u;
        TEST_ASSERT_EQUAL_UINT8(E_OK,
                                Dem_GetNextFreezeFrameData(0u, out, &cap));
        TEST_ASSERT_EQUAL_UINT8_ARRAY(&expected[i], out, 10u);
    }
    snapshot_end();
    selected(SERVICE, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 255u));
    snapshot_size(0u);
    fail_event(65535u);
#ifdef TEST_FRAME_THRESHOLD
    snapshot_size(0u);
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
#endif
    snapshot_size(5u);
    filter_end();
    start_filter(records);
    uint16 len = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFreezeFrameData(0u, out, &len));
    const uint8 user[] = { 1u, 1u, 0xf1u, 0xa1u, 0x9au };
    TEST_ASSERT_EQUAL_UINT16(sizeof(user), len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(user, out, len);
    snapshot_end();
    clear(SERVICE, GROUP_CODE);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 255u));
    snapshot_size(total);
    filtered(GROUP_CODE, expected[0]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    clear(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 255u));
    snapshot_size(0u);
    snapshot_end();
    filter_count(0u);
    filter_end();
}

static void test_locked_frames(void)
{
    fail_event(1u);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    voltage = 0x65u;
    const unsigned before = calls;
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(before, calls);
#ifdef TEST_FRAME_POLICIES
    pair(0x10u, 0x12u, 0x12u);
    pair(0x50u, 0x12u, 0x12u);
#else
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    absent(1u, 2u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
#endif /* defined(TEST_FRAME_POLICIES) */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
#ifdef TEST_FRAME_POLICIES
    pair(0x10u, 0x12u, 0x65u);
    pair(0x50u, 0x12u, 0x65u);
#elif defined(AOSAR_DEM_FREEZE_RECORD_COUNT)
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    expect_group(2u, 0x37u, 0x65u, 0x34u, 0x56u);
#elif defined(AOSAR_DEM_FREEZE_MULTIPLE)
    expect_group(2u, 2u, 0x65u, 0x34u, 0x56u);
#else
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
#endif /* Numbering and update policy */
}

#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
static void test_locked_candidate(void)
{
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    prestore(1u);
    fail_event(1u);
    released(1u);
    TEST_ASSERT_EQUAL_UINT(3u, calls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    voltage = 0x65u;
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
#ifdef TEST_FRAME_POLICIES
    pair(0x10u, 0x65u, 0x65u);
#else
    expect_group(2u, 1u, 0x65u, 0x34u, 0x56u);
#endif /* defined(TEST_FRAME_POLICIES) */
}
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */

#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
#include "data_changes.h"
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
static void test_availability_candidates(void)
{
    dataCalls = 0u;
    prestore(1u);
    voltage = 0x45u;
    prestore(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(2u, FALSE));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_PrestoreFreezeFrame(2u));
    prestore(65535u);
    voltage = 0x12u;
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(1u, dataCalls);
    TEST_ASSERT_EQUAL_UINT(7u, calls);
    expect_group(1u, 1u, 0x12u, 0x34u, 0x56u);
    absent(2u, 1u, 0xf1a1u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(2u, TRUE));
    Dem_MainFunction();
    released(2u);
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    TEST_ASSERT_EQUAL_UINT(1u, dataCalls);
}
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */

#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
Std_ReturnType App_DemFrameByte(uint8 *Buffer, Dem_MonitorDataType word)
{
    ++calls;
    Buffer[0] = (uint8)(word & 0xffu);
    return E_OK;
}

Std_ReturnType App_DemFramePair(uint8 *Buffer, Dem_MonitorDataType word)
{
    ++calls;
    Buffer[0] = (uint8)(word >> 24u);
    if (reject) {
        return E_NOT_OK;
    }
    Buffer[1] = (uint8)((word >> 16u) & 0xffu);
    return E_OK;
}

static void tagged(uint16 id, uint8 status, uint32 word)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventStatusWithMonitorData(
        id, status, word, 0x99887766u));
}

static void frame_word(uint8 record, uint8 high, uint8 low, uint8 last)
{
#if (AOSAR_DEM_FREEZE_MONITOR_COUNT) == 5u
    const uint8 first = last;
    const uint8 state = last;
#else
    (void)last;
    const uint8 first = 0x12u;
    const uint8 state = 0x78u;
#endif /* Mixed or monitor-only */
    expect_group(1u, record, first, high, low);
    uint8 data = 0u;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventFreezeFrameDataEx(
        2u, record, 0x123u, &data, &size));
    TEST_ASSERT_EQUAL_UINT8(state, data);
}

static void test_frame_trigger_words(void)
{
    tagged(2u, DEM_EVENT_STATUS_PREFAILED, 0x11111111u);
    tagged(2u, DEM_EVENT_STATUS_PREFAILED, 0x12340022u);
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0xabcd0033u);
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0x76540044u);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    Dem_MainFunction();
    frame_word(0x60u, 0x12u, 0x34u, 0x22u);
    frame_word(0x61u, 0x12u, 0x34u, 0x22u);
    frame_word(0x20u, 0xabu, 0xcdu, 0x33u);
    frame_word(0x31u, 0xabu, 0xcdu, 0x33u);
    TEST_ASSERT_EQUAL_UINT(36u, calls);
#ifdef AOSAR_DEM_OCCURRENCE
    uint8 data[4];
    uint16 size = sizeof(data);
    const uint8 live[] = { 0x44u, 0u, 0x54u, 0x76u };
    TEST_ASSERT_EQUAL_UINT8(E_OK,
        Dem_GetEventExtendedDataRecordEx(1u, 2u, data, &size));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(live, data, sizeof(data));
#endif /* Live and captured elements */
    Dem_Shutdown();
    boot();
    frame_word(0x61u, 0x12u, 0x34u, 0x22u);
    frame_word(0x31u, 0xabu, 0xcdu, 0x33u);
    TEST_ASSERT_EQUAL_UINT(36u, calls);
}

static void test_frame_standard_member(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0xabcdef12u);
    Dem_MainFunction();
    frame_word(0x60u, 0u, 0u, 0u);
    frame_word(0x21u, 0u, 0u, 0u);
    frame_word(0x30u, 0u, 0u, 0u);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    ignition();
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0x23450088u);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    frame_word(0x21u, 0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT(36u, calls);
    ignition();
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0x56780099u);
    Dem_MainFunction();
    frame_word(0x20u, 0u, 0u, 0u);
    frame_word(0x21u, 0x56u, 0x78u, 0x99u);
}

static void test_frame_monitor_prestore(void)
{
    tagged(2u, DEM_EVENT_STATUS_PREFAILED, 0xabcd0055u);
    reject = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_PrestoreFreezeFrame(2u));
    expect_failure(0x06u);
    reject = FALSE;
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0x56780088u);
    Dem_MainFunction();
    frame_word(0x31u, 0xffu, 0xffu, 0u);
    frame_word(0x61u, 0xffu, 0xffu, 0u);
    TEST_ASSERT_EQUAL_UINT(3u, calls);
    clear(PRIMARY, GROUP_CODE);
    tagged(2u, DEM_EVENT_STATUS_PREFAILED, 0x12340077u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_PrestoreFreezeFrame(2u));
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0x56780099u);
    Dem_MainFunction();
    frame_word(0x30u, 0u, 0u, 0u);
}

static void test_frame_monitor_origins(void)
{
    tagged(11u, DEM_EVENT_STATUS_PREFAILED, 0x5au);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    tagged(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED, 0x6bu);
    tagged(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED, 0x7cu);
    Dem_MainFunction();
    expect_byte(11u, 0u, 0x5au);
    expect_byte(65535u, 0xf1a1u, 0x6bu);
#ifdef AOSAR_NATIVE_DEM_NVM
    rejectWrite = TRUE;
    Dem_Shutdown();
    rejectWrite = FALSE;
    Dem_Shutdown();
    boot();
    expect_byte(11u, 0u, 0x5au);
    expect_byte(65535u, 0xf1a1u, 0x6bu);
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
    TEST_ASSERT_EQUAL_UINT(2u, calls);
}
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */

#if defined(AOSAR_DEM_EVENT_AVAILABILITY) && \
    defined(AOSAR_DEM_PRESTORE_NVM_COUNT)
static void test_availability_restore(void)
{
    prestore(1u);
    prestore(65535u);
    Dem_Shutdown();
    Dem_PreInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(65535u, FALSE));
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    boolean available = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventAvailable(65535u, &available));
    TEST_ASSERT_FALSE(available);
    /* A different key's immediate write consumes only its own sample. */
    voltage = 0x37u;
    fail_event(1u);
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    TEST_ASSERT_EQUAL_UINT8(0u, image[CANDIDATES]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[LAST_CANDIDATE]);
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(1u, image[LAST_CANDIDATE]);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8(0u, image[LAST_CANDIDATE]);
    boot();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventAvailable(65535u, &available));
    TEST_ASSERT_TRUE(available);
    released(65535u);
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    TEST_ASSERT_EQUAL_UINT(4u, calls);
}
#endif /* Runtime availability and persistent prestorage */

#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
#ifdef TEST_FRAME_POLICIES
static void cycle_frame_absent(void)
{
    absent(1u, 0x20u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    absent(2u, 0x21u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
}

#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
static void test_storage_words(void)
{
    /* A blocked TFTOC must not borrow the next member's pending word. */
    report(1u, DEM_EVENT_STATUS_FAILED);
    tagged(2u, DEM_EVENT_STATUS_PREFAILED, 0x11110011u);
    tagged(2u, DEM_EVENT_STATUS_PREFAILED, 0x12340022u);
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0xabcd0033u);
    Dem_MainFunction();
    cycle_frame_absent();
    frame_word(0x60u, 0x12u, 0x34u, 0x22u);
    frame_word(0x31u, 0xabu, 0xcdu, 0x33u);
    TEST_ASSERT_EQUAL_UINT(12u, calls);
    ignition();
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0x45670044u);
    Dem_MainFunction();
    frame_word(0x21u, 0x45u, 0x67u, 0x44u);
}
#else
/* The blocked member raises TF and TFTOC. Only the eligible member
 * raises pending and confirmed and reaches the first usable FDC edge. */
static void test_storage_members(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    fail_event(2u);
    cycle_frame_absent();
    absent(1u, 0x10u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
    pair(0x30u, 0x12u, 0x12u);
    pair(0x40u, 0x12u, 0x12u);
    pair(0x50u, 0x12u, 0x12u);
    pair(0x60u, 0x12u, 0x12u);
    start_filter(8u);
    TEST_ASSERT_EQUAL_UINT(24u, calls);

    /* A blocked repeat cannot replace the EVERY record or consume
     * an ordinal. The next cycle has an independent TFTOC edge. */
    voltage = 0x45u;
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(24u, calls);
    ignition();
    report(2u, DEM_EVENT_STATUS_FAILED);
    fail_event(1u);
    pair(0x20u, 0x45u, 0x45u);
    pair(0x50u, 0x12u, 0x45u);
    absent(1u, 0x11u, 0xf1a1u, DEM_NO_SUCH_ELEMENT);
}

/* SWS_Dem_00455 and 01351. Reopening storage before the task cannot
 * transfer the cycle edge to a later failure of the same member. */
static void test_storage_repeated(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, TRUE));
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, FALSE));
    fail_event(1u);
    cycle_frame_absent();
    pair(0x30u, 0x12u, 0x12u);
    pair(0x50u, 0x12u, 0x12u);
    start_filter(4u);
    TEST_ASSERT_EQUAL_UINT(12u, calls);
    clear(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, TRUE));
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, FALSE));
    fail_event(1u);
    pair(0x10u, 0x12u, 0x12u);
    pair(0x20u, 0x12u, 0x12u);
}

static void test_storage_confirmation_only(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, TRUE));
    fail_event(1u);
    ignition();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, FALSE));
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, TRUE));
    /* The earlier eligible trip now confirms. The blocked failure in
     * this cycle still owns TFTOC and cannot refresh the EVERY row. */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_SetEventConfirmationThresholdCounter(1u, 1u));
    voltage = 0x45u;
    Dem_MainFunction();
    pair(0x40u, 0x45u, 0x45u);
    pair(0x20u, 0x12u, 0x12u);
    pair(0x50u, 0x12u, 0x12u);
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(1u, &bits));
    TEST_ASSERT_BITS_HIGH(DEM_UDS_STATUS_TFTOC | DEM_UDS_STATUS_CDTC, bits);
}

static void test_storage_thresholds(void)
{
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_MainFunction();
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 0u, FALSE);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, TRUE));
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    expect_byte(65535u, 0xf1a1u, 0x9au);
    /* Qualification at tick three cannot replay the blocked crossing. */
    absent(11u, 1u, 0u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventDebounceStatus(
                                      11u, DEM_DEBOUNCE_STATUS_RESET));
    report(11u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_MainFunction();
    expect_byte(11u, 0u, 0x7au);
    TEST_ASSERT_EQUAL_UINT(2u, calls);
}

#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
static void test_storage_candidates(void)
{
    prestore(1u);
    voltage = 0x45u;
    prestore(2u);
    const unsigned before = calls;
    voltage = 0x67u;
    report(1u, DEM_EVENT_STATUS_FAILED);
    fail_event(2u);
    cycle_frame_absent();
    pair(0x30u, 0x45u, 0x45u);
    pair(0x40u, 0x45u, 0x45u);
    pair(0x50u, 0x45u, 0x45u);
    pair(0x60u, 0x45u, 0x45u);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    released(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearPrestoredFreezeFrame(1u));
}
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#endif /* Monitor or ordinary readers */
#else
static void test_storage_capture(void)
{
    fail_event(1u);
    memory(PRIMARY, 0u, FALSE);
    start_filter(0u);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    report(1u, DEM_EVENT_STATUS_PASSED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, TRUE));
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetStorageCondition(0u, FALSE));
    Dem_MainFunction();
    const unsigned captured = calls;
    TEST_ASSERT_NOT_EQUAL(0u, captured);
    expect_group(2u, 1u, 0x12u, 0x34u, 0x56u);
    voltage = 0x45u;
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(captured, calls);
    expect_group(1u, 1u, 0x12u, 0x34u, 0x56u);
    start_filter(1u);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(2u);
    TEST_ASSERT_TRUE(calls > captured);
    start_filter(2u);
    expect_group(1u, 2u, 0x45u, 0x34u, 0x56u);
}
#endif /* Configured or calculated frames */
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */

int main(void)
{
    UNITY_BEGIN();
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
#ifdef TEST_FRAME_POLICIES
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
    RUN_TEST(test_storage_words);
#else
    RUN_TEST(test_storage_members);
    RUN_TEST(test_storage_repeated);
    RUN_TEST(test_storage_confirmation_only);
    RUN_TEST(test_storage_thresholds);
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    RUN_TEST(test_storage_candidates);
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#endif /* Monitor or ordinary readers */
#else
    RUN_TEST(test_storage_capture);
#endif /* Configured or calculated frames */
    return UNITY_END();
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    RUN_TEST(test_availability_restore);
#else
    RUN_TEST(test_availability_candidates);
#endif /* Ordered NvM or RAM */
    return UNITY_END();
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
    RUN_TEST(test_frame_trigger_words);
    RUN_TEST(test_frame_standard_member);
    RUN_TEST(test_frame_monitor_prestore);
    RUN_TEST(test_frame_monitor_origins);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
    RUN_TEST(test_data_changes);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
    RUN_TEST(test_snapshot_numbers);
    RUN_TEST(test_snapshot_read);
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    RUN_TEST(test_hidden_frames);
#endif
    RUN_TEST(test_filter_lifecycle);
    RUN_TEST(test_filter_sequence);
    RUN_TEST(test_locked_snapshot_retry);
    RUN_TEST(test_locked_frames);
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    RUN_TEST(test_saved_candidates);
    RUN_TEST(test_candidate_retry);
    RUN_TEST(test_candidate_members);
#if (AOSAR_DEM_NVM_COUNT) == 0u
    RUN_TEST(test_early_candidate);
    RUN_TEST(test_candidate_confirmation);
    RUN_TEST(test_candidate_late_limit);
    RUN_TEST(test_candidate_late_rise);
#endif /* (AOSAR_DEM_NVM_COUNT) == 0u */
    RUN_TEST(test_bad_candidates);
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
    RUN_TEST(test_locked_candidate);
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
    RUN_TEST(test_protected_frame);
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
    RUN_TEST(test_prestore_pool);
    RUN_TEST(test_prestore_before_task);
    RUN_TEST(test_prestore_pass);
    RUN_TEST(test_prestore_rejected);
#ifdef TEST_FRAME_POLICIES
#ifdef AOSAR_NATIVE_DEM_NVM
    RUN_TEST(test_prestore_members);
    RUN_TEST(test_prestore_early_limit);
#if (AOSAR_DEM_NVM_COUNT) == 0u
    RUN_TEST(test_prestore_early_failure);
    RUN_TEST(test_prestore_early_rise);
#endif /* (AOSAR_DEM_NVM_COUNT) == 0u */
#ifdef TEST_FRAME_THRESHOLD
    RUN_TEST(test_prestore_threshold);
#endif /* defined(TEST_FRAME_THRESHOLD) */
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#else
    RUN_TEST(test_prestore_record);
#endif /* defined(TEST_FRAME_POLICIES) */
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#ifdef TEST_FRAME_POLICIES
#ifdef AOSAR_NATIVE_DEM_NVM
    RUN_TEST(test_trigger_policies);
    RUN_TEST(test_every_failed);
    RUN_TEST(test_early_triggers);
#ifdef TEST_FRAME_THRESHOLD
    RUN_TEST(test_counter_threshold);
    RUN_TEST(test_threshold_retry);
    RUN_TEST(test_timer_and_monitor);
#endif /* defined(TEST_FRAME_THRESHOLD) */
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#elif defined(AOSAR_DEM_FREEZE_RECORD_COUNT)
    RUN_TEST(test_configured);
    RUN_TEST(test_configured_early);
    if (Aosar_DemMemories[0].Capacity == 1u) {
        RUN_TEST(test_configured_release);
        RUN_TEST(test_cycle_retry);
    }
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    RUN_TEST(test_sparse_image);
    RUN_TEST(test_bad_records);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#else
    RUN_TEST(test_first_record);
    RUN_TEST(test_reader_failure);
    RUN_TEST(test_shutdown_capture);
    RUN_TEST(test_rejection);
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
    RUN_TEST(test_multiple);
    RUN_TEST(test_last_number);
#ifndef AOSAR_NATIVE_DEM_NVM
    if (Aosar_DemMemories[0].Capacity == 2u) {
        RUN_TEST(test_primary_limit);
    }
#endif /* RAM profile */
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
    if (Aosar_DemMemories[0].Capacity == 1u) {
        RUN_TEST(test_displacement);
    }
#ifdef AOSAR_NATIVE_DEM_NVM
    RUN_TEST(test_early_report);
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    RUN_TEST(test_restore);
    RUN_TEST(test_aging);
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    RUN_TEST(test_retry);
    RUN_TEST(test_invalid_image);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#endif /* Configured or calculated numbering */
    return UNITY_END();
}
