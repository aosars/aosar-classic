/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_external.c
 * @brief Exercise stored external and live internal extended elements.
 */

#include "Dem.h"
#include "Dem_Dcm.h"
#include <Aosar_DemDtc_Cfg.h>
#include <Dem_Cfg.h>
#include <Dem_Externals.h>
#include "Det.h"
#include "Rte_Dem_Type.h"
#include "SchM_Dem.h"
#include "Std_Types.h"
#include "entry_checks.h"
#include "status_crc.h"
#include "host_det.h"
#include "unity.h"

#include "Aosar_DemNvM.h"
#include "NvM.h"

#include <string.h>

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

static uint8 voltage;
static boolean varyVoltage;
static unsigned calls;
static boolean reject;
static boolean nested;

static void unavailable(uint16 id, uint8 number, Std_ReturnType result)
{
    uint8 data[5] = { 9u, 9u, 9u, 9u, 9u };
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        result, Dem_GetEventExtendedDataRecordEx(id, number, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(data), size);
    TEST_ASSERT_EACH_EQUAL_UINT8(9u, data, sizeof(data));
}

Std_ReturnType App_DemReadVoltage(uint8 *Buffer)
{
    ++calls;
    Buffer[0] = voltage;
    if (varyVoltage != FALSE) {
        ++voltage;
    }
    return E_OK;
}

Std_ReturnType App_DemReadQuality(uint8 *Buffer)
{
    if (nested) {
        unavailable(2u, 3u, E_NOT_OK);
    }
    Buffer[0] = 0x12u;
    if (reject) {
        return E_NOT_OK;
    }
    Buffer[1] = 0x34u;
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
    varyVoltage = FALSE;
    voltage = 0x12u;
    nested = FALSE;
    reject = FALSE;
    (void)memset(image, 0, sizeof(image));
    writes = 0u;
    rejectWrite = FALSE;
    NvM_Init(NULL_PTR);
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

static void expect(uint16 id, uint8 number, uint8 value)
{
    uint16 size = 2u;
    uint8 data[2] = { 0u, 0x5au };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(id, number, data, &size));
    TEST_ASSERT_EQUAL_UINT16(1u, size);
    TEST_ASSERT_EQUAL_UINT8(value, data[0]);
    TEST_ASSERT_EQUAL_UINT8(0x5au, data[1]);
}

static void mixed(uint8 high, uint8 low, uint8 occurrences, uint8 sample)
{
#ifdef AOSAR_DEM_OCCURRENCE
    const uint8 live = occurrences;
#else
    (void)occurrences;
    const uint8 live = 0u;
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
    const uint8 expected[] = { 255u, high, low, live, sample, 9u };
    uint8 data[6] = { 9u, 9u, 9u, 9u, 9u, 9u };
    uint16 size = 4u;
    TEST_ASSERT_EQUAL_UINT8(
        DEM_BUFFER_TOO_SMALL,
        Dem_GetEventExtendedDataRecordEx(1u, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EACH_EQUAL_UINT8(9u, data, sizeof(data));
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(5u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(data));
}

static void ignition(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(0u));
    Dem_MainFunction();
}

static void pass_event(uint16 id)
{
    report(id, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
}

static void threshold(void)
{
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
}

static void test_combined_edges(void)
{
    nested = TRUE;
    fail_event(1u);
    mixed(0x12u, 0x34u, 1u, 0x12u);
    expect(2u, 5u, 0x12u);
    expect(2u, 6u, 0x12u);
    unavailable(1u, 7u, DEM_NO_SUCH_ELEMENT);
    voltage = 0x21u;
    fail_event(2u);
    expect(1u, 4u, 0x12u);
    expect(1u, 7u, 0x21u);
    expect(1u, 8u, 0x21u);
    pass_event(1u);
    pass_event(2u);
    unavailable(1u, 9u, DEM_NO_SUCH_ELEMENT);
    ignition();
    pass_event(2u);
    expect(1u, 9u, 0x21u);
    expect(1u, 10u, 0x21u);
    voltage = 0x45u;
    fail_event(1u);
    pass_event(1u);
    voltage = 0x78u;
    pass_event(1u);
    mixed(0x12u, 0x34u, 2u, 0x12u);
    expect(2u, 4u, 0x45u);
    expect(2u, 9u, 0x21u);
    expect(2u, 10u, 0x45u);
    expect(2u, 11u, 255u);
}

/* Compare every stored row of a combined DTC with the headerless event
 * view. Missing rows must not truncate the range or inflate its size. */
static void check_selected(void)
{
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xffu));
    const unsigned before = calls;
    uint32 total = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    uint32 sum = 0u;
    uint8 data[7];
    uint16 size = sizeof(data);
    for (uint8 n = 1u; n <= 11u; ++n) {
        uint8 raw[5];
        uint16 length = sizeof(raw);
        const Std_ReturnType result =
            Dem_GetEventExtendedDataRecordEx(2u, n, raw, &length);
        if (result == DEM_NO_SUCH_ELEMENT) {
            continue;
        }
        TEST_ASSERT_EQUAL_UINT8(E_OK, result);
        (void)memset(data, 0x5a, sizeof(data));
        size = length;
        TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                                Dem_GetNextExtendedDataRecord(0u, data, &size));
        TEST_ASSERT_EQUAL_UINT16(length, size);
        TEST_ASSERT_EACH_EQUAL_UINT8(0x5au, data, sizeof(data));
        size = sizeof(data);
        TEST_ASSERT_EQUAL_UINT8(E_OK,
                                Dem_GetNextExtendedDataRecord(0u, data, &size));
        TEST_ASSERT_EQUAL_UINT16(length + 1u, size);
        TEST_ASSERT_EQUAL_UINT8(n, data[0]);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, &data[1], length);
        TEST_ASSERT_EQUAL_UINT8(0x5au, data[size]);
        sum += size;
    }
    TEST_ASSERT_GREATER_THAN_UINT32(0u, sum);
    TEST_ASSERT_EQUAL_UINT32(sum, total);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(sum, total);
    TEST_ASSERT_EQUAL_UINT(before, calls);
}

static void test_selected_records(void)
{
    threshold();
    check_selected();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 3u));
    uint32 total = 9u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(0u, total);
    uint8 data = 0x5au;
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, &data, &size));
    TEST_ASSERT_EQUAL_UINT16(0u, size);
    TEST_ASSERT_EQUAL_UINT8(0x5au, data);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextExtendedDataRecord(0u, &data, &size));
    fail_event(1u);
    check_selected();
    fail_event(2u);
    check_selected();
}

static void test_failed_reader_and_clear(void)
{
    reject = TRUE;
    fail_event(1u);
    mixed(0xffu, 0xffu, 1u, 0x12u);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    TEST_ASSERT_EQUAL(HOST_DET_RUNTIME, host_det_get(0u)->kind);
    TEST_ASSERT_EQUAL_UINT8(DEM_E_NODATAAVAILABLE, host_det_get(0u)->error_id);
    clear(PRIMARY, GROUP_CODE);
    reject = FALSE;
    voltage = 0x23u;
    fail_event(2u);
    mixed(0x12u, 0x34u, 1u, 0x23u);
    unavailable(2u, 1u, DEM_NO_SUCH_ELEMENT);
}

static void test_threshold_and_origins(void)
{
    threshold();
    expect(2u, 1u, 0x12u);
    expect(1u, 2u, 0x12u);
    unavailable(2u, 3u, DEM_NO_SUCH_ELEMENT);
    voltage = 0x45u;
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    expect(65535u, 1u, 0x45u);
    voltage = 0x67u;
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    expect(65535u, 1u, 0x45u);
    ignition();
    pass_event(1u);
    fail_event(1u);
    expect(1u, 1u, 0x12u);
    expect(1u, 2u, 0x67u);
    clear(PRIMARY, GROUP_CODE);
    threshold();
    unavailable(1u, 2u, DEM_NO_SUCH_ELEMENT);
    expect(65535u, 1u, 0x45u);
    clear(SERVICE, GROUP_CODE);
    fail_event(11u);
    expect(11u, 1u, 0x67u);
}

static void test_setting_capture(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(2u, DEM_EVENT_STATUS_FAILED));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, Dem_SetEventStatus(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED));
    Dem_MainFunction();
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 0u, FALSE);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCSetting(0u));
    voltage = 0x45u;
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    fail_event(1u);
    expect(65535u, 1u, 0x45u);
    expect(2u, 2u, 0x45u);
    const unsigned reads = calls;
    const unsigned saved = writes;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCSetting(0u));
    voltage = 0x67u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_SetEventStatus(1u, DEM_EVENT_STATUS_PASSED));
    Dem_MainFunction();
    expect(2u, 2u, 0x45u);
    unavailable(1u, 9u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT(reads, calls);
    TEST_ASSERT_EQUAL_UINT(saved, writes);
}

static void test_reset_capture(void)
{
    fail_event(1u);
    fail_event(2u);
    ignition();
    voltage = 0x45u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(1u));
    Dem_MainFunction();
    unavailable(1u, 9u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(2u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(2u));
    unavailable(1u, 9u, DEM_NO_SUCH_ELEMENT);
    Dem_MainFunction();
    /* SWS_Dem_01070 follows the combined falling edge without a pass. */
    expect(1u, 9u, 0x45u);
    expect(2u, 10u, 0x45u);
    voltage = 0x56u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ResetEventStatus(2u));
    Dem_MainFunction();
    expect(2u, 10u, 0x45u);
    fail_event(1u);
    expect(2u, 4u, 0x56u);
}

/* The timer fails before the counter crosses FDC. Earlier passes of
 * both combined members must not take the only slot from the timer. */
static void test_pass_order(void)
{
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(2u, DEM_EVENT_STATUS_PASSED);
    report(11u, DEM_EVENT_STATUS_FAILED);
    threshold();
    memory(PRIMARY, 1u, TRUE);
    resident(SINGLE, TRUE);
    expect(11u, 1u, 0x12u);
    unavailable(1u, 1u, DEM_NO_SUCH_ELEMENT);
}

static void test_rejected_pass_then_rise(void)
{
    fail_event(13u);
    fail_event(1u);
    clear(PRIMARY, URGENT);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    unavailable(1u, 9u, DEM_NO_SUCH_ELEMENT);
    expect(2u, 4u, 0x12u);
}

static void supported_record(uint8 number, uint16 expected)
{
    uint16 count = 0xffffu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCFilterByExtendedDataRecordNumber(
                                     0u, DEM_DTC_FORMAT_UDS, number));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNumberOfFilteredDTC(0u, &count));
    TEST_ASSERT_EQUAL_UINT16(expected, count);
}

static void test_record_filter(void)
{
    uint32 code = 0u;
    uint8 bits = 0u;
    /* The primary and user memories both reference record 1. Neither
     * needs a sample. Each primary DTC appears once, in table order. */
    for (uint16 n = 1u; n <= 0xfdu; ++n) {
        const uint16 count = (n == 1u) ? 2u : ((n <= 11u) ? 1u : 0u);
        supported_record((uint8)n, count);
        if (n == 1u) {
            TEST_ASSERT_EQUAL_UINT8(E_OK,
                                    Dem_GetNextFilteredDTC(0u, &code, &bits));
            TEST_ASSERT_EQUAL_UINT32(SINGLE, code);
        }
        if (count != 0u) {
            TEST_ASSERT_EQUAL_UINT8(E_OK,
                                    Dem_GetNextFilteredDTC(0u, &code, &bits));
            TEST_ASSERT_EQUAL_UINT32(GROUP_CODE, code);
        }
        TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                                Dem_GetNextFilteredDTC(0u, &code, &bits));
    }
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    supported_record(1u, 2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTC(0u, &code, &bits));
    TEST_ASSERT_EQUAL_UINT32(SINGLE, code);
    fail_event(2u);
    uint16 count = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNumberOfFilteredDTC(0u, &count));
    TEST_ASSERT_EQUAL_UINT16(2u, count);
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    sint8 fdc = -17;
    uint8 unit = 11u;
    Dem_DTCSeverityType severity = 42u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredDTCAndFDC(0u, &code, &fdc));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_GetNextFilteredDTCAndSeverity(
                                          0u, &code, &bits, &severity, &unit));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Dem_GetNextFilteredDTC(0u, &code, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT32(SINGLE, code);
    TEST_ASSERT_EQUAL_INT8(-17, fdc);
    TEST_ASSERT_EQUAL_UINT8(11u, unit);
    TEST_ASSERT_EQUAL_UINT8(42u, severity);
#endif
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTC(0u, &code, &bits));
    TEST_ASSERT_EQUAL_UINT32(GROUP_CODE, code);
    TEST_ASSERT_BITS(1u, 1u, bits);
    clear(PRIMARY, GROUP_CODE);
    supported_record(3u, 1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTC(0u, &code, &bits));
    TEST_ASSERT_EQUAL_UINT32(GROUP_CODE, code);
    TEST_ASSERT_BITS(1u, 0u, bits);
}

#if (AOSAR_DEM_DTC_COUNT == 65535u)
static void test_sparse_record_filter(void)
{
    fail_event(65535u);
    selected(SERVICE, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xfdu));
    supported_record(0xfdu, 0u);
    TEST_ASSERT_EQUAL_UINT8(DEM_DTC_TRANSLATION_ISO14229_1,
                            Dem_GetTranslationType(0u));
    uint8 data[2] = { 0x56u, 0x78u };
    uint16 size = sizeof(data);
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    uint32 total = 42u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC,
                            Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(42u, total);
    TEST_ASSERT_EQUAL_UINT8(DEM_WRONG_DTC,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(2u, size);
    TEST_ASSERT_EQUAL_UINT8(0x56u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(0x78u, data[1]);
    supported_record(3u, 1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(2u, size);
    TEST_ASSERT_EQUAL_UINT8(0xfdu, data[0]);

    fail_event(1u);
    fail_event(13u);
    resident(URGENT, TRUE);
    resident(GROUP_CODE, FALSE);
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, TRUE));
    supported_record(3u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetDTCSuppression(0u, FALSE));
#endif
    supported_record(3u, 1u);
    uint32 code = 0u;
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTC(0u, &code, &bits));
    TEST_ASSERT_EQUAL_UINT32(GROUP_CODE, code);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFilteredDTC(0u, &code, &bits));
}
#endif /* Sparse table */

static void test_locked_records(void)
{
    fail_event(1u);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 4u));
    uint32 total = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(2u, total);
    uint8 data[2] = { 0x55u, 0x55u };
    uint16 size = 1u;
    TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    const unsigned before = calls;
    supported_record(3u, 1u);
    TEST_ASSERT_EQUAL_UINT8(DEM_DTC_TRANSLATION_ISO14229_1,
                            Dem_GetTranslationType(0u));
    voltage = 0x45u;
    pass_event(1u);
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_BITS(1u, 0u, bits);
    fail_event(1u);
    fail_event(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetStatusOfDTC(0u, &bits));
    TEST_ASSERT_BITS(9u, 9u, bits);
    uint32 code = 0u;
    uint8 live = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFilteredDTC(0u, &code, &live));
    TEST_ASSERT_EQUAL_UINT32(GROUP_CODE, code);
    TEST_ASSERT_EQUAL_UINT8(bits, live);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUSY, Dem_ClearDTC(0u));
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(4u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(0x12u, data[1]);
    unavailable(1u, 7u, DEM_NO_SUCH_ELEMENT);
    unavailable(2u, 9u, DEM_NO_SUCH_ELEMENT);
    mixed(0x12u, 0x34u, 2u, 0x12u);
    fail_event(65535u);
    expect(65535u, 2u, 0x45u);
    fail_event(13u);
    memory(PRIMARY, 1u, TRUE);
    resident(URGENT, FALSE);
    expect(2u, 4u, 0x12u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    expect(1u, 4u, 0x12u);
    ignition();
    pass_event(1u);
    pass_event(2u);
    fail_event(1u);
    expect(2u, 4u, 0x45u);
    expect(2u, 9u, 0x45u);
}

static void test_lock_before_admission(void)
{
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 0xffu));
    threshold();
    memory(PRIMARY, 0u, FALSE);
    fail_event(1u);
    memory(PRIMARY, 1u, FALSE);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    uint32 total = 1u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(0u, total);
    Dem_Shutdown();
    boot();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_EnableDTCRecordUpdate(0u));
    memory(PRIMARY, 1u, FALSE);
    expect(2u, 11u, 255u);
    unavailable(1u, 4u, DEM_NO_SUCH_ELEMENT);
    pass_event(1u);
    fail_event(1u);
    expect(2u, 4u, 0x12u);
}

static void test_locked_aging(void)
{
    fail_event(11u);
    selected(PRIMARY, SINGLE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_MainFunction();
    pass_event(11u);
    ignition();
    ignition();
    resident(SINGLE, FALSE);
    expect(11u, 1u, 0x12u);
    voltage = 0x35u;
    fail_event(11u);
    resident(SINGLE, TRUE);
    expect(11u, 1u, 0x12u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    unavailable(11u, 1u, DEM_NO_SUCH_ELEMENT);
    Dem_Shutdown();
    boot();
    resident(SINGLE, TRUE);
    unavailable(11u, 1u, DEM_NO_SUCH_ELEMENT);
}

static void test_threshold_retry(void)
{
    fail_event(13u);
    threshold();
    resident(URGENT, TRUE);
    TEST_ASSERT_EQUAL_UINT(0u, calls);
    clear(PRIMARY, URGENT);
    pass_event(1u);
    memory(PRIMARY, 0u, TRUE);
    fail_event(1u);
    expect(2u, 1u, 0x12u);
    expect(2u, 2u, 0x12u);
}

static void test_eviction_and_rejection(void)
{
    fail_event(1u);
    fail_event(13u);
    unavailable(1u, 3u, DEM_NO_SUCH_ELEMENT);
    pass_event(1u);
    voltage = 0x45u;
    const unsigned before = calls;
    fail_event(1u);
    resident(URGENT, TRUE);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    clear(PRIMARY, URGENT);
    pass_event(1u);
    memory(PRIMARY, 0u, TRUE);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    fail_event(1u);
    expect(2u, 4u, 0x45u);
    unavailable(1u, 9u, DEM_NO_SUCH_ELEMENT);
}

static void test_repeated_edges(void)
{
    fail_event(1u);
    const unsigned before = calls;
    for (uint8 i = 0u; i < 3u; ++i) {
        report(1u, DEM_EVENT_STATUS_PASSED);
        report(1u, DEM_EVENT_STATUS_FAILED);
    }
    Dem_MainFunction();
    /* Three TF updates, three falls and one first-only fall. */
    TEST_ASSERT_EQUAL_UINT(before + 7u, calls);
    mixed(0x12u, 0x34u, 4u, 0x12u);
}

static void test_aging_and_pending(void)
{
    fail_event(11u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_MainFunction();
    pass_event(11u);
    ignition();
    ignition();
    resident(SINGLE, FALSE);
    unavailable(11u, 1u, DEM_NO_SUCH_ELEMENT);
    voltage = 0x35u;
    fail_event(11u);
    expect(11u, 1u, 0x35u);
    clear(PRIMARY, SINGLE);
    fail_event(1u);
    ignition();
    pass_event(1u);
    pass_event(2u);
    ignition();
    voltage = 0x61u;
    fail_event(1u);
    expect(1u, 5u, 0x35u);
    expect(1u, 6u, 0x61u);
}

#if (AOSAR_DEM_NVM_COUNT) == 0u
static void test_early_pass(void)
{
    fail_event(1u);
    Dem_Shutdown();
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_Init(NULL_PTR);
    voltage = 0x56u;
    Dem_MainFunction();
    expect(2u, 9u, 0x56u);
    expect(2u, 10u, 0x56u);
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    expect(1u, 4u, 0x12u);
#else
    unavailable(1u, 4u, DEM_NO_SUCH_ELEMENT);
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
}

static void test_early_reports(void)
{
    fail_event(1u);
    Dem_Shutdown();
    const unsigned before = calls;
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(before, calls);
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    expect(2u, 4u, 0x12u);
#else
    unavailable(2u, 4u, DEM_NO_SUCH_ELEMENT);
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
    unavailable(65535u, 1u, DEM_NO_SUCH_ELEMENT);
    Dem_Shutdown();
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_PASSED);
    report(1u, DEM_EVENT_STATUS_FAILED);
    Dem_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    voltage = 0x31u;
    Dem_MainFunction();
    expect(2u, 4u, 0x31u);
    expect(2u, 9u, 0x31u);
}
#endif /* Volatile counters */

#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
Std_ReturnType App_DemReadNetwork(uint8 *Buffer)
{
    Buffer[0] = 0x7au;
    return E_OK;
}

Std_ReturnType App_DemReadFrameQuality(uint8 *Buffer)
{
    Buffer[0] = 0x12u;
    Buffer[1] = 0x34u;
    return E_OK;
}

static void test_interleaved_records(void)
{
    threshold();
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 2u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectFreezeFrameData(0u, 0x61u));
    uint8 data[10];
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(2u, size);
    TEST_ASSERT_EQUAL_UINT8(2u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(0x12u, data[1]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 1u));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetFreezeFrameRecordFilter(0u, DEM_DTC_FORMAT_UDS));
    uint32 code = 0u;
    uint8 number = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextFilteredRecord(0u, &code, &number));
    TEST_ASSERT_EQUAL_UINT32(GROUP_CODE, code);
    TEST_ASSERT_EQUAL_UINT8(0x60u, number);
    const uint8 frame[] = { 0x61u, 2u,    0xf1u, 0xa1u, 0x7au,
                            0x12u, 0x34u, 1u,    0x23u, 0x7au };
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetNextFreezeFrameData(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(frame), size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(frame, data, sizeof(frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(1u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextFilteredRecord(0u, &code, &number));
    TEST_ASSERT_EQUAL_UINT8(0x61u, number);
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFilteredRecord(0u, &code, &number));
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFreezeFrameData(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
}

/* The stored frame gate survives clear and reboot. A RAM threshold
 * can then admit the DTC before the next TF edge. */
static void test_preliminary_restore(void)
{
    threshold();
    uint16 size = 1u;
    uint8 data = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventFreezeFrameDataEx(2u, 0x61u, 0x123u, &data, &size));
    clear(PRIMARY, GROUP_CODE);
    Dem_Shutdown();
    boot();
    voltage = 0x43u;
    pass_event(1u);
    threshold();
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    memory(PRIMARY, 0u, FALSE);
    unavailable(1u, 2u, DEM_NO_SUCH_ELEMENT);
    ignition();
    pass_event(1u);
    threshold();
    expect(2u, 2u, 0x43u);
    Dem_Shutdown();
    boot();
    expect(1u, 2u, 0x43u);
#else
    expect(2u, 2u, 0x43u);
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventFreezeFrameDataEx(2u, 0x61u, 0x123u, &data, &size));
    Dem_Shutdown();
    boot();
    memory(PRIMARY, 1u, FALSE);
    expect(2u, 11u, 255u);
    unavailable(1u, 2u, DEM_NO_SUCH_ELEMENT);
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
}
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */

#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
#ifdef AOSAR_DEM_NVM_FDC_BASE
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
#define COUNT_BYTES (AOSAR_DEM_NVM_ENTRY_COUNT * AOSAR_DEM_NVM_CYCLE_STRIDE)
#define COUNTS (AOSAR_DEM_NVM_RECORD - 4u - COUNT_BYTES)
#define PEAKS (COUNTS - (2u * AOSAR_DEM_NVM_EVENTS))
#else
#define PEAKS (AOSAR_DEM_NVM_RECORD - 4u - (2u * AOSAR_DEM_NVM_EVENTS))
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
#else
#define PEAKS (AOSAR_DEM_NVM_RECORD - 4u)
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */
#define FLAGS   (PEAKS - AOSAR_DEM_NVM_EXTERNAL_BYTES)
#define GATES   (FLAGS + AOSAR_DEM_EXTERNAL_RECORD_COUNT)
#define SAMPLES (GATES + AOSAR_DEM_DTC_COUNT)

static void test_saved_edges(void)
{
    test_combined_edges();
    const unsigned before = calls;
    Dem_Shutdown();
    boot();
    mixed(0x12u, 0x34u, 2u, 0x12u);
    check_selected();
    expect(1u, 4u, 0x45u);
    expect(2u, 5u, 0x12u);
    expect(2u, 6u, 0x12u);
    expect(1u, 7u, 0x21u);
    expect(1u, 8u, 0x21u);
    expect(1u, 9u, 0x21u);
    expect(1u, 10u, 0x45u);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    const unsigned saved = writes;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(saved, writes);
    boot();
    clear(PRIMARY, GROUP_CODE);
    Dem_Shutdown();
    boot();
    unavailable(2u, 3u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[FLAGS], 13u);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[SAMPLES], 15u);
}

static void user_threshold(void)
{
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
}

static void test_saved_user_gate(void)
{
    user_threshold();
    expect(65535u, 1u, 0x12u);
    Dem_Shutdown();
    boot();
    voltage = 0x33u;
    user_threshold();
    expect(65535u, 1u, 0x12u);
    clear(SERVICE, GROUP_CODE);
    Dem_Shutdown();
    boot();
    user_threshold();
    unavailable(65535u, 1u, DEM_NO_SUCH_ELEMENT);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetCycleQualified(255u));
    ignition();
    user_threshold();
    expect(65535u, 1u, 0x33u);
    Dem_Shutdown();
    boot();
    expect(65535u, 1u, 0x33u);
}

static void test_saved_threshold_updates(void)
{
    threshold();
    Dem_Shutdown();
    boot();
    expect(1u, 1u, 0x12u);
    expect(1u, 2u, 0x12u);
    ignition();
    pass_event(1u);
    voltage = 0xabu;
    threshold();
    Dem_Shutdown();
    boot();
    expect(1u, 1u, 0x12u);
    expect(1u, 2u, 0xabu);
    clear(PRIMARY, GROUP_CODE);
    Dem_Shutdown();
    boot();
    threshold();
    unavailable(1u, 2u, DEM_NO_SUCH_ELEMENT);
}

/* The reader can finish after aging and re-admission, but neither
 * first storage nor a shutdown retry may publish the retired bytes. */
static void test_locked_retirement_restart(void)
{
    fail_event(1u);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    ignition();
    pass_event(1u);
    pass_event(2u);
    ignition();
    pass_event(1u);
    pass_event(2u);
    ignition();
    resident(GROUP_CODE, FALSE);
    voltage = 0x35u;
    fail_event(1u);
    resident(GROUP_CODE, TRUE);
    expect(2u, 4u, 0x12u);
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    /* The locked reader retains the aged sample, the primary filter cannot list it. */
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SetFreezeFrameRecordFilter(0u, DEM_DTC_FORMAT_UDS));
    uint16 count = 23u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNumberOfFreezeFrameRecords(0u, &count));
    TEST_ASSERT_EQUAL_UINT16(0u, count);
    uint32 code = 0u;
    uint8 number = 0u;
    TEST_ASSERT_EQUAL_UINT8(DEM_NO_SUCH_ELEMENT,
                            Dem_GetNextFilteredRecord(0u, &code, &number));
    uint16 size = 1u;
    uint8 data = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventFreezeFrameDataEx(2u, 0x61u, 0x123u, &data, &size));
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
    TEST_ASSERT_EQUAL_UINT8(0u, image[FLAGS + 4u]);
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */
    pass_event(1u);
    const unsigned before = writes;
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(before + 1u, writes);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(before + 2u, writes);
    boot();
    resident(GROUP_CODE, TRUE);
    unavailable(2u, 4u, DEM_NO_SUCH_ELEMENT);
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    TEST_ASSERT_EQUAL_UINT8(
        DEM_NO_SUCH_ELEMENT,
        Dem_GetEventFreezeFrameDataEx(2u, 0x61u, 0x123u, &data, &size));
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
}

static void test_saved_retry(void)
{
    rejectWrite = TRUE;
    reject = TRUE;
    voltage = 0u;
    fail_event(1u);
    const unsigned before = calls;
    voltage = 0x67u;
    reject = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, image, sizeof(image));
    rejectWrite = FALSE;
    Dem_Shutdown();
    boot();
    mixed(0xffu, 0xffu, 1u, 0u);
    expect(2u, 4u, 0u);
    TEST_ASSERT_EQUAL_UINT(before, calls);
    fail_event(13u);
    Dem_Shutdown();
    boot();
    resident(URGENT, TRUE);
    unavailable(1u, 3u, DEM_NO_SUCH_ELEMENT);
}

static void test_invalid_saved_data(void)
{
    fail_event(1u);
    Dem_Shutdown();
    uint8 valid[sizeof(image)];
    (void)memcpy(valid, image, sizeof(image));
    const unsigned offset[] = { FLAGS + 3u, GATES + 1u, GATES + 2u, FLAGS + 12u,
                                SAMPLES + 14u };
    const uint8 value[] = { 2u, 2u, 1u, 1u, 1u };
    for (unsigned i = 0u; i < sizeof(value); ++i) {
        (void)memcpy(image, valid, sizeof(image));
        image[offset[i]] = value[i];
        status_crc(image);
        NvM_Init(NULL_PTR);
        boot();
        memory(PRIMARY, 0u, FALSE);
        unavailable(1u, 4u, DEM_NO_SUCH_ELEMENT);
        Dem_Shutdown();
    }
    boot();
}

#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
/* A deferred clear can leave the committed origin full. Replace its
 * old samples only when the new owner's first write succeeds. */
static void test_saved_replacement(void)
{
    fail_event(11u);
    Dem_Shutdown();
    boot();
    expect(11u, 1u, 0x12u);
    clear(PRIMARY, SINGLE);
    rejectWrite = TRUE;
    voltage = 0x34u;
    fail_event(1u);
    rejectWrite = FALSE;
    fail_event(65535u);
    TEST_ASSERT_EQUAL_UINT8(1u, image[FLAGS]);
    TEST_ASSERT_EQUAL_UINT8(0x12u, image[SAMPLES]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[FLAGS + 4u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[GATES + 1u]);
    clear(PRIMARY, GROUP_CODE);
    voltage = 0x56u;
    fail_event(2u);
    TEST_ASSERT_EQUAL_UINT8(0u, image[FLAGS]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[SAMPLES]);
    TEST_ASSERT_EQUAL_UINT8(0x56u, image[SAMPLES + 6u]);
    TEST_ASSERT_EQUAL_UINT8(0x34u, image[SAMPLES + 14u]);
    Dem_Shutdown();
    boot();
    unavailable(11u, 1u, DEM_NO_SUCH_ELEMENT);
    expect(1u, 4u, 0x56u);
    expect(65535u, 2u, 0x34u);
}

static void test_two_failures_in_one_batch(void)
{
    varyVoltage = TRUE;
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    const uint8 first = image[SAMPLES + 6u];
    const unsigned before = calls;
    TEST_ASSERT_EQUAL_UINT8(1u, image[FLAGS + 4u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[FLAGS + 9u]);
    Dem_Shutdown();
    TEST_ASSERT_GREATER_THAN_UINT8(first, image[SAMPLES + 6u]);
    TEST_ASSERT_EQUAL_UINT8(1u, image[FLAGS + 9u]);
    boot();
    TEST_ASSERT_EQUAL_UINT(before, calls);
    expect(2u, 4u, image[SAMPLES + 6u]);
    expect(1u, 9u, image[SAMPLES + 11u]);
}

static void test_first_isolation(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(1u, image[FLAGS + 4u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[FLAGS + 9u]);
    expect(1u, 9u, 0x12u);
    pass_event(1u);
    voltage = 0x34u;
    fail_event(1u);
    expect(2u, 4u, 0x34u);
    fail_event(65535u);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT8(0x12u, image[SAMPLES + 6u]);
    TEST_ASSERT_EQUAL_UINT8(0x34u, image[SAMPLES + 14u]);
    TEST_ASSERT_EQUAL_UINT8(0u, image[FLAGS + 9u]);
    Dem_Shutdown();
    boot();
    expect(1u, 4u, 0x34u);
    expect(65535u, 2u, 0x34u);
    expect(2u, 9u, 0x12u);
}
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */
#else
static void test_ram_and_write_retry(void)
{
    fail_event(1u);
    const unsigned before = calls;
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    rejectWrite = FALSE;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    boot();
    expect(1u, 11u, 255u);
    unavailable(1u, 3u, DEM_NO_SUCH_ELEMENT);
    fail_event(1u);
#if (AOSAR_DEM_NVM_COUNT) == 0u
    /* A reset counter crosses the threshold without another TF edge. */
    TEST_ASSERT_EQUAL_UINT(before + 2u, calls);
    expect(1u, 2u, 0x12u);
#else
    TEST_ASSERT_EQUAL_UINT(before, calls);
    unavailable(1u, 2u, DEM_NO_SUCH_ELEMENT);
#endif /* Volatile counters */
    unavailable(1u, 4u, DEM_NO_SUCH_ELEMENT);
    pass_event(1u);
    expect(2u, 10u, 0x12u);
    voltage = 0x87u;
    fail_event(1u);
    expect(1u, 4u, 0x87u);
}

#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */

#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
static unsigned triggerCalls;

Std_ReturnType App_DemReadTrigger(uint8 *Buffer, Dem_MonitorDataType word)
{
    ++triggerCalls;
    Buffer[0] = (uint8)(word & 0xffu);
    return E_OK;
}

Std_ReturnType App_DemReadTagged(uint8 *Buffer, Dem_MonitorDataType word)
{
    ++triggerCalls;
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
        id, status, word, 0x98765432u));
}

static void test_trigger_words(void)
{
    const unsigned before = triggerCalls;
    tagged(2u, DEM_EVENT_STATUS_PREFAILED, 0x11u);
    tagged(2u, DEM_EVENT_STATUS_PREFAILED, 0x12345622u);
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0xabcd0033u);
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0x44u);
    report(1u, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQUAL_UINT(before, triggerCalls);
    Dem_MainFunction();
    expect(1u, 1u, 0x22u);
    expect(2u, 2u, 0x22u);
    expect(1u, 5u, 0x33u);
    expect(1u, 6u, 0x33u);
#if (AOSAR_DEM_EXTERNAL_READER_COUNT) == 2u
    mixed(0xabu, 0xcdu, 1u, 0x33u);
#else
    mixed(0xabu, 0xcdu, 1u, 0x12u);
#endif /* All monitor or mixed signatures */
    uint8 data[4];
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 11u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(data), size);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, data, size);
}

static void test_standard_trigger(void)
{
    report(1u, DEM_EVENT_STATUS_FAILED);
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0x1234u);
    reject = TRUE;
    Dem_MainFunction();
    expect(2u, 5u, 0u);
#if (AOSAR_DEM_EXTERNAL_READER_COUNT) == 2u
    mixed(0xffu, 0xffu, 1u, 0u);
#else
    mixed(0xffu, 0xffu, 1u, 0x12u);
#endif /* All monitor or mixed signatures */
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT8(DEM_E_NODATAAVAILABLE, host_det_get(0u)->error_id);
    clear(PRIMARY, GROUP_CODE);
    reject = FALSE;
    tagged(2u, DEM_EVENT_STATUS_FAILED, 0x56u);
    Dem_MainFunction();
    expect(1u, 5u, 0x56u);
}

static void test_timer_trigger(void)
{
    tagged(11u, DEM_EVENT_STATUS_PREFAILED, 0x5au);
    Dem_MainFunction();
    tagged(13u, DEM_EVENT_STATUS_PREFAILED, 0x6bu);
    Dem_MainFunction();
    expect(11u, 1u, 0x5au);
    const unsigned captured = triggerCalls;
    rejectWrite = TRUE;
    Dem_Shutdown();
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, image, sizeof(image));
    rejectWrite = FALSE;
    Dem_Shutdown();
    boot();
    expect(11u, 1u, 0x5au);
    TEST_ASSERT_EQUAL_UINT(captured, triggerCalls);
}

static void test_monitor_trigger(void)
{
    tagged(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED, 0x77u);
    tagged(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED, 0x66u);
    tagged(65535u, DEM_EVENT_STATUS_FAILED, 0x44u);
    tagged(65535u, DEM_EVENT_STATUS_FAILED, 0x33u);
    Dem_MainFunction();
    expect(65535u, 1u, 0x77u);
    expect(65535u, 2u, 0x44u);
}

static void test_early_trigger(void)
{
    Dem_Shutdown();
    Dem_PreInit();
    tagged(65535u, DEM_EVENT_STATUS_FAILED, 0x88u);
    Dem_Init(NULL_PTR);
    tagged(65535u, DEM_EVENT_STATUS_FAILED, 0x99u);
    Dem_MainFunction();
    expect(65535u, 2u, 0x88u);
}
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */

#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
static void test_early_words(void)
{
    Dem_Shutdown();
    Dem_PreInit();
#if (DEM_DEV_ERROR_DETECT) == STD_OFF
    /* A stored debounce counter still needs Init before any report. */
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventStatusWithMonitorData(
        2u, DEM_EVENT_STATUS_FAILED, 1u, 2u));
#endif /* DET off */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventStatusWithMonitorData(
        65535u, DEM_EVENT_STATUS_FAILED, 0x12345678u, 0u));
    Dem_Init(NULL_PTR);
    Dem_MainFunction();
    memory(PRIMARY, 0u, FALSE);
    const uint8 expected[] = { 0x78u, 0x56u, 0x34u, 0x12u };
    uint8 data[4];
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(65535u, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, size);
}

static void test_mixed_words(void)
{
    uint8 data[9] = { 0u };
    uint16 size = sizeof(data);
    const uint8 normal[] = { 0x78u, 0x56u, 0x34u, 0x12u };
    const uint8 reversed[] = { 4u, 3u, 2u, 1u };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventStatusWithMonitorData(
        2u, DEM_EVENT_STATUS_FAILED, 0x12345678u, 0x01020304u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(1u, 11u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(reversed, data, size);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 3u));
    uint32 total = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(sizeof(data), total);
    size = 8u;
    TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(8u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(reversed, data, 4u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventStatusWithMonitorData(
        2u, DEM_EVENT_STATUS_FAILED, 0x01020304u, 0u));
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT8(3u, data[0]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(reversed, &data[1], 4u);
    TEST_ASSERT_EQUAL_UINT8(0x12u, data[5]);
    TEST_ASSERT_EQUAL_UINT8(0x34u, data[6]);
    TEST_ASSERT_EQUAL_UINT8(0x12u, data[8]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventStatusWithMonitorData(
        65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED, 0x12345678u, 0u));
    Dem_MainFunction();
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(65535u, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(4u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(normal, data, size);
    Dem_Shutdown();
    boot();
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(8u, size);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, data, 4u);
    TEST_ASSERT_EQUAL_UINT8(0x12u, data[4]);
    TEST_ASSERT_EQUAL_UINT8(0x34u, data[5]);
    TEST_ASSERT_EQUAL_UINT8(0x12u, data[7]);
}
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */

#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
static void test_mixed_id(void)
{
#ifdef AOSAR_DEM_OCCURRENCE
    const uint8 expected[] = { 3u, 0x78u, 0x56u, 0x12u, 0x34u, 1u, 0x12u };
#else
    const uint8 expected[] = { 3u, 0x56u, 0x78u, 0x12u, 0x34u, 0u, 0x12u };
#endif /* FD uses little endian and occurrence */
    uint8 data[7] = { 0u };
    uint16 size = 5u;
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(
        DEM_BUFFER_TOO_SMALL,
        Dem_GetEventExtendedDataRecordEx(2u, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(5u, size);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, data, sizeof(data));
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(6u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&expected[1], data, size);
    Dem_Shutdown();
    voltage = 0x56u;
    boot();
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 3u));
    uint32 total = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(sizeof(expected), total);
    TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(expected), size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, size);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
}
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */

#if defined(AOSAR_DEM_CURRENT_FDC) || defined(AOSAR_DEM_SIGNIFICANCE)
static void test_live_and_saved(void)
{
    uint8 data[6];
    uint16 size = sizeof(data);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(5u, size);
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
    TEST_ASSERT_EQUAL_UINT8(0u, data[0]);
    expect(2u, 11u, 1u);
#elif defined(AOSAR_DEM_SIGNIFICANCE)
    TEST_ASSERT_EQUAL_UINT8(1u, data[0]);
#else
    TEST_ASSERT_EQUAL_UINT8(127u, data[0]);
#endif /* First active aging, significance or current FDC */
    Dem_Shutdown();
    voltage = 0x56u;
    boot();
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SelectExtendedDataRecord(0u, 3u));
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
    ignition();
    pass_event(2u);
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */
    pass_event(1u);
    uint32 total = 0u;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetSizeOfExtendedDataRecordSelection(0u, &total));
    TEST_ASSERT_EQUAL_UINT32(6u, total);
    size = 5u;
    TEST_ASSERT_EQUAL_UINT8(DEM_BUFFER_TOO_SMALL,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(5u, size);
    size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetNextExtendedDataRecord(0u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(6u, size);
    TEST_ASSERT_EQUAL_UINT8(3u, data[0]);
#ifdef AOSAR_DEM_SIGNIFICANCE
    TEST_ASSERT_EQUAL_UINT8(1u, data[1]);
#else
    /* Event 2 is still at zero. Only the internal FDC changes. */
    TEST_ASSERT_EQUAL_UINT8(0u, data[1]);
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
    TEST_ASSERT_EQUAL_UINT8(0x12u, data[2]);
    TEST_ASSERT_EQUAL_UINT8(0x34u, data[3]);
#ifdef AOSAR_DEM_OCCURRENCE
    TEST_ASSERT_EQUAL_UINT8(1u, data[4]);
#else
    TEST_ASSERT_EQUAL_UINT8(0u, data[4]);
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
    TEST_ASSERT_EQUAL_UINT8(0x12u, data[5]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
}
#endif /* Current FDC or significance */

#ifdef AOSAR_DEM_FDC_MAXIMA
static void mixed_maxima(uint8 cycle, uint8 since)
{
    const uint8 expected[] = { cycle, 0x12u, 0x34u, since, 0x12u };
    uint8 data[5];
    uint16 size = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 3u, data, &size));
    TEST_ASSERT_EQUAL_UINT16(5u, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, 5u);
}

#ifdef AOSAR_DEM_CYCLE_COUNTERS
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
static void reject_count(const uint8 *saved, unsigned offset, uint8 value)
{
    (void)memcpy(image, saved, sizeof(image));
    image[COUNTS + offset] = value;
    status_crc(image);
    NvM_Init(NULL_PTR);
    boot();
    memory(PRIMARY, 0u, FALSE);
    memory(SERVICE, 0u, FALSE);
    unavailable(2u, 3u, DEM_NO_SUCH_ELEMENT);
    Dem_Shutdown();
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[FLAGS],
                                 AOSAR_DEM_NVM_EXTERNAL_BYTES);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[PEAKS], 2u * AOSAR_DEM_NVM_EVENTS);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[COUNTS], COUNT_BYTES);
}

static void test_invalid_saved_cycles(void)
{
    const unsigned stride = AOSAR_DEM_NVM_CYCLE_STRIDE;
    const uint8 row[] = { 0u, 2u, 1u, 0u, 1u };
    uint8 saved[sizeof(image)];
    fail_event(1u);
    ignition();
    ignition();
#ifdef AOSAR_DEM_TESTED_CYCLES
    /* The elapsed cycles allow two, but only one cycle was tested. */
    const uint8 idle[] = { 2u, 2u, 1u, 1u, 1u };
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(idle, &image[COUNTS], sizeof(idle));
    (void)memcpy(saved, image, sizeof(image));
    reject_count(saved, 3u, 2u);
    (void)memcpy(image, saved, sizeof(image));
    NvM_Init(NULL_PTR);
    boot();
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
    fail_event(2u);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(row, &image[COUNTS], stride);
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[COUNTS + stride],
                                 COUNT_BYTES - stride);
    (void)memcpy(saved, image, sizeof(image));

    /* Change one bound at a time, then each byte of every empty slot. */
    reject_count(saved, 0u, 3u);
    reject_count(saved, 1u, 0u);
    reject_count(saved, 2u, 3u);
#ifdef AOSAR_DEM_TESTED_CYCLES
    reject_count(saved, 3u, 1u);
    reject_count(saved, 4u, 3u);
    reject_count(saved, 4u, 0u);
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
    for (unsigned i = stride; i < COUNT_BYTES; ++i) {
        reject_count(saved, i, 1u);
    }

    (void)memcpy(image, saved, sizeof(image));
    NvM_Init(NULL_PTR);
    boot();
    memory(PRIMARY, 1u, FALSE);
    mixed_maxima(0u, 1u);
}
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */

static void test_mixed_cycles(void)
{
    uint8 data[3];
    uint16 size = sizeof(data);
    threshold();
    ignition();
    const uint8 early[] = { 1u, 0u, 84u };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetEventExtendedDataRecordEx(2u, 12u, data, &size));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(early, data, sizeof(data));
    fail_event(1u);
    mixed_maxima(0u, 0u);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    ignition();
    mixed_maxima(1u, 1u);
    pass_event(1u);
    pass_event(2u);
    ignition();
#ifdef AOSAR_DEM_TESTED_CYCLES
    mixed_maxima(2u, 2u);
#else
    mixed_maxima(2u, 1u);
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
    pass_event(1u);
    pass_event(2u);
    ignition();
    memory(PRIMARY, 0u, FALSE);
    mixed_maxima(0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    unavailable(2u, 3u, DEM_NO_SUCH_ELEMENT);
    fail_event(1u);
    ignition();
    mixed_maxima(1u, 1u);
    Dem_Shutdown();
    boot();
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
    mixed_maxima(1u, 1u);
    ignition();
#ifdef AOSAR_DEM_TESTED_CYCLES
    mixed_maxima(1u, 1u);
#else
    mixed_maxima(2u, 1u);
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
#else
    mixed_maxima(0u, 0u);
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
}
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */

static void test_saved_and_peaks(void)
{
    fail_event(1u);
    pass_event(1u);
    mixed_maxima(127u, 127u);
    ignition();
    mixed_maxima(0u, 127u);
    threshold();
    mixed_maxima(84u, 127u);
    rejectWrite = TRUE;
    Dem_Shutdown();
    rejectWrite = FALSE;
    Dem_Shutdown();
    voltage = 0x56u;
    boot();
    /* v21/v22 retain the samples, but only a saved counter can seed
     * the RAM peaks. Change it before the first extended read. */
    pass_event(1u);
#ifdef AOSAR_DEM_NVM_FDC_BASE
    mixed_maxima(84u, 127u);
#elif (AOSAR_DEM_NVM_COUNT) > 0u
    mixed_maxima(84u, 84u);
#else
    mixed_maxima(0u, 0u);
#endif /* Stored or volatile counters */
}
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */

#ifdef AOSAR_DEM_NVM_FDC_BASE
static void test_peak_history(void)
{
    fail_event(1u);
    pass_event(1u);
    ignition();
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    pass_event(2u);
    Dem_Shutdown();
    const uint8 saved[] = { 0u, 127u, 42u, 42u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, &image[PEAKS], 4u);
    boot();
    mixed_maxima(42u, 127u);
    fail_event(13u);
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, &image[PEAKS], 4u);
    boot();
    resident(URGENT, TRUE);
    clear(PRIMARY, GROUP_CODE);
    Dem_Shutdown();
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[PEAKS], 4u);
    TEST_ASSERT_EQUAL_UINT8(127u, image[PEAKS + 6u]);
    boot();
}

/* Valid CRC, invalid final pair. Reject the whole block before restoring
 * any earlier event, slot or external sample. */
static void test_invalid_peaks(void)
{
    fail_event(1u);
    Dem_Shutdown();
    uint8 valid[sizeof(image)];
    (void)memcpy(valid, image, sizeof(image));
    for (uint8 i = 0u; i < 2u; ++i) {
        (void)memcpy(image, valid, sizeof(image));
        image[PEAKS + 12u] = 127u;
        image[PEAKS + 13u] = (i == 0u) ? 126u : 128u;
        status_crc(image);
        NvM_Init(NULL_PTR);
        boot();
        memory(PRIMARY, 0u, FALSE);
        Dem_Shutdown();
        TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[PEAKS], 14u);
    }
    boot();
}

#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
static void test_first_peaks(void)
{
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    fail_event(1u);
    const uint8 first[] = { 127u, 127u, 42u, 42u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(first, &image[PEAKS], 4u);
    ignition();
    fail_event(65535u);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(first, &image[PEAKS], 4u);
    Dem_Shutdown();
    boot();
    mixed_maxima(0u, 127u);

    clear(PRIMARY, GROUP_CODE);
    clear(SERVICE, GROUP_CODE);
    rejectWrite = TRUE;
    fail_event(2u);
    rejectWrite = FALSE;
    fail_event(65535u);
    TEST_ASSERT_EQUAL_UINT8(127u, image[PEAKS + 1u]);
    TEST_ASSERT_EQUAL_UINT8(42u, image[PEAKS + 3u]);
    Dem_Shutdown();
    boot();
    TEST_ASSERT_EQUAL_UINT8(0u, image[PEAKS + 1u]);
    TEST_ASSERT_EQUAL_UINT8(127u, image[PEAKS + 3u]);
}
#else
static void test_early_peaks(void)
{
    fail_event(1u);
    ignition();
    Dem_Shutdown();
    Dem_PreInit();
    report(1u, DEM_EVENT_STATUS_PREFAILED);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_Init(NULL_PTR);
    mixed_maxima(42u, 127u);
}
#endif /* Immediate or volatile debounce fixture */
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */

#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
#include "data_changes.h"
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */

#ifdef AOSAR_DEM_EVENT_AVAILABILITY
static void test_availability_history(void)
{
    report(2u, DEM_EVENT_STATUS_PREFAILED);
    Dem_MainFunction();
    Dem_Shutdown();
#ifdef AOSAR_DEM_NVM_FDC_BASE
    TEST_ASSERT_EQUAL_UINT8(42u, image[PEAKS + 2u]);
#endif /* Saved peaks */
    boot();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventAvailable(2u, FALSE));
    Dem_MainFunction();
    fail_event(1u);
    const unsigned captured = calls;
    TEST_ASSERT_EQUAL_UINT8(1u, image[FLAGS + 1u]);
#ifdef AOSAR_DEM_NVM_FDC_BASE
    TEST_ASSERT_EACH_EQUAL_UINT8(0u, &image[PEAKS + 2u], 2u);
#endif /* Saved peaks */
    Dem_Shutdown();
    boot();
    uint8 bits = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventUdsStatus(2u, &bits));
    TEST_ASSERT_EQUAL_UINT8(0x50u, bits);
    expect(2u, 1u, 0x12u);
    TEST_ASSERT_EQUAL_UINT(captured, calls);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Dem_SetEventAvailable(2u, FALSE));
    const unsigned saved = writes;
    Dem_Shutdown();
    TEST_ASSERT_EQUAL_UINT(saved, writes);
    boot();
}
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */

int main(void)
{
    UNITY_BEGIN();
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    RUN_TEST(test_availability_history);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
    RUN_TEST(test_trigger_words);
    RUN_TEST(test_standard_trigger);
    RUN_TEST(test_timer_trigger);
    RUN_TEST(test_monitor_trigger);
    RUN_TEST(test_early_trigger);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
    RUN_TEST(test_early_words);
    RUN_TEST(test_mixed_words);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
    RUN_TEST(test_mixed_id);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
    RUN_TEST(test_data_changes);
    return UNITY_END();
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
#if (AOSAR_DEM_DTC_COUNT == 65535u)
    RUN_TEST(test_record_filter);
    RUN_TEST(test_sparse_record_filter);
    return UNITY_END();
#endif /* Sparse table */
#ifdef AOSAR_DEM_FDC_MAXIMA
#ifdef AOSAR_DEM_CYCLE_COUNTERS
    RUN_TEST(test_mixed_cycles);
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
    RUN_TEST(test_invalid_saved_cycles);
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
    return UNITY_END();
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
    RUN_TEST(test_saved_and_peaks);
#ifdef AOSAR_DEM_NVM_FDC_BASE
    RUN_TEST(test_peak_history);
    RUN_TEST(test_invalid_peaks);
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
    RUN_TEST(test_first_peaks);
#else
    RUN_TEST(test_early_peaks);
#endif /* Immediate or volatile debounce fixture */
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */
    return UNITY_END();
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
#if defined(AOSAR_DEM_CURRENT_FDC) || defined(AOSAR_DEM_SIGNIFICANCE)
    RUN_TEST(test_live_and_saved);
    return UNITY_END();
#endif /* Current FDC or significance */
#ifndef AOSAR_DEM_NVM_EXTERNAL_BYTES
    RUN_TEST(test_combined_edges);
#endif /* !defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
    RUN_TEST(test_record_filter);
    RUN_TEST(test_selected_records);
    RUN_TEST(test_failed_reader_and_clear);
    RUN_TEST(test_threshold_and_origins);
    RUN_TEST(test_setting_capture);
    RUN_TEST(test_reset_capture);
    RUN_TEST(test_pass_order);
    RUN_TEST(test_rejected_pass_then_rise);
    RUN_TEST(test_locked_records);
    RUN_TEST(test_lock_before_admission);
    RUN_TEST(test_locked_aging);
    RUN_TEST(test_threshold_retry);
    RUN_TEST(test_eviction_and_rejection);
    RUN_TEST(test_repeated_edges);
    RUN_TEST(test_aging_and_pending);
#if (AOSAR_DEM_NVM_COUNT) == 0u
    RUN_TEST(test_early_pass);
    RUN_TEST(test_early_reports);
#endif /* Volatile counters */
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    RUN_TEST(test_saved_edges);
    RUN_TEST(test_saved_user_gate);
    RUN_TEST(test_saved_threshold_updates);
    RUN_TEST(test_saved_retry);
    RUN_TEST(test_locked_retirement_restart);
    RUN_TEST(test_invalid_saved_data);
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
    RUN_TEST(test_saved_replacement);
    RUN_TEST(test_two_failures_in_one_batch);
    RUN_TEST(test_first_isolation);
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */
#else
    RUN_TEST(test_ram_and_write_retry);
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    RUN_TEST(test_interleaved_records);
    RUN_TEST(test_preliminary_restore);
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
    return UNITY_END();
}
