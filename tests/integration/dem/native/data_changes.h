/* Copyright 2027 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file data_changes.h
 * @brief Read the records while their event data notification is running.
 */

#ifndef TEST_DATA_CHANGES_H
#define TEST_DATA_CHANGES_H

static unsigned dataCalls;

static void read_supply(Dem_EventIdType id)
{
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    /* The frame and the external record must be readable together. */
    expect(id, 2u, voltage);
    uint8 bytes[3];
    uint16 size = sizeof(bytes);
    const uint8 expected[] = { 0x7au, 0x12u, 0x34u };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_GetEventFreezeFrameDataEx(
                                      id, 0x61u, 0xf1a1u, bytes, &size));
    TEST_ASSERT_EQUAL_UINT16(sizeof(expected), size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, bytes, size);
#else
    expect(id, 4u, voltage);
    if (reject) {
        mixed(0xffu, 0xffu, 1u, voltage);
    }
#endif /* Shared threshold or external records alone */
#else
    expect_group(id, 1u, voltage, 0x34u, 0x56u);
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
}

#ifdef AOSAR_DEM_GENERAL_DATA_CHANGE
static Dem_EventIdType awaitingLocal;

Std_ReturnType App_GeneralEventDataChanged(Dem_EventIdType id)
{
    TEST_ASSERT_EQUAL_UINT16(0u, awaitingLocal);
    awaitingLocal = id;
    if ((id == 1u) || (id == 2u)) {
        read_supply(id);
    } else {
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
        expect(id, 1u, voltage);
#else
        expect_byte(id, 0xf1a1u, service);
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
    }
    /* Neither the matching event callback nor the next binding may be lost. */
    return E_NOT_OK;
}
#endif /* defined(AOSAR_DEM_GENERAL_DATA_CHANGE) */

static void local_data(Dem_EventIdType id)
{
#ifdef AOSAR_DEM_GENERAL_DATA_CHANGE
    TEST_ASSERT_EQUAL_UINT16(id, awaitingLocal);
    awaitingLocal = 0u;
#else
    (void)id;
#endif /* defined(AOSAR_DEM_GENERAL_DATA_CHANGE) */
    ++dataCalls;
}

Std_ReturnType Supply_DemTriggerOnEventData(Dem_EventIdType id)
{
#ifdef TEST_SPARSE_DATA
    TEST_ASSERT_EQUAL_UINT16(2u, id);
#else
    TEST_ASSERT_EQUAL_UINT16((dataCalls % 2u == 0u) ? 1u : 2u, id);
#endif /* defined(TEST_SPARSE_DATA) */
    local_data(id);
    read_supply(id);
    /* An unexpected result from the first member cannot skip the next. */
    return (id == 1u) ? E_NOT_OK : E_OK;
}

Std_ReturnType Bus_DemTriggerOnEventData(Dem_EventIdType id)
{
    TEST_ASSERT_EQUAL_UINT16(11u, id);
    local_data(id);
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    expect(id, 1u, voltage);
#else
    expect_byte(id, 0u, 0x7au);
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
    return E_OK;
}

Std_ReturnType Service_DemTriggerOnEventData(Dem_EventIdType id)
{
    TEST_ASSERT_EQUAL_UINT16(65535u, id);
    local_data(id);
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    expect(id, 1u, voltage);
#else
    expect_byte(id, 0xf1a1u, service);
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
    return E_OK;
}

static void test_data_changes(void)
{
#ifdef TEST_NULL_DATA_CHANGE
    TEST_ASSERT_EQUAL_UINT8(0xffu, Dem_GetTranslationType(0u));
    TEST_ASSERT_EQUAL_UINT(0u, dataCalls);
    return;
#endif /* defined(TEST_NULL_DATA_CHANGE) */
    TEST_ASSERT_EQUAL_UINT(0u, dataCalls);
#ifdef TEST_SPARSE_DATA
    /* A captured record without an event binding triggers neither call.
     * A shared record still belongs to the bound second member. */
    fail_event(11u);
    expect(11u, 1u, voltage);
    TEST_ASSERT_EQUAL_UINT(0u, dataCalls);
    TEST_ASSERT_EQUAL_UINT16(0u, awaitingLocal);
    clear(PRIMARY, SINGLE);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(1u, dataCalls);
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(2u, dataCalls);
#elif defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) && \
    defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT)
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_PrestoreFreezeFrame(1u));
    TEST_ASSERT_EQUAL_UINT(0u, dataCalls);
    threshold();
    TEST_ASSERT_EQUAL_UINT(2u, dataCalls);
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(3u, dataCalls);
    report(65535u, DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED);
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(3u, dataCalls);
    Dem_Shutdown();
    boot();
    expect(1u, 2u, voltage);
    clear(PRIMARY, GROUP_CODE);
    clear(SERVICE, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT(3u, dataCalls);
#elif defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
    nested = TRUE;
    reject = TRUE;
    rejectWrite = TRUE;
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(2u, dataCalls);
    reject = FALSE;
    nested = FALSE;
    Dem_Shutdown();
    rejectWrite = FALSE;
    Dem_Shutdown();
    boot();
    TEST_ASSERT_EQUAL_UINT(2u, dataCalls);
    clear(PRIMARY, GROUP_CODE);
    selected(PRIMARY, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_DisableDTCRecordUpdate(0u));
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_EnableDTCRecordUpdate(0u));
    TEST_ASSERT_EQUAL_UINT(2u, dataCalls);
    clear(PRIMARY, GROUP_CODE);
    voltage = 0x45u;
    /* Notify before a second request can displace the sampled entry. */
    report(1u, DEM_EVENT_STATUS_FAILED);
    report(13u, DEM_EVENT_STATUS_FAILED);
    Dem_MainFunction();
    resident(URGENT, TRUE);
    TEST_ASSERT_EQUAL_UINT(4u, dataCalls);
    pass_event(1u);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(4u, dataCalls);
    clear(PRIMARY, DEM_DTC_GROUP_ALL_DTCS);
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(6u, dataCalls);
    for (uint8 i = 0u; i < 3u; ++i) {
        report(1u, DEM_EVENT_STATUS_PASSED);
        report(1u, DEM_EVENT_STATUS_FAILED);
    }
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT(8u, dataCalls);
    clear(PRIMARY, GROUP_CODE);
    fail_event(11u);
    TEST_ASSERT_EQUAL_UINT(9u, dataCalls);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_RestartOperationCycle(7u));
    Dem_MainFunction();
    pass_event(11u);
    ignition();
    ignition();
    resident(SINGLE, FALSE);
    TEST_ASSERT_EQUAL_UINT(9u, dataCalls);
#else
    fail_event(1u);
    TEST_ASSERT_EQUAL_UINT(2u, dataCalls);
    report(1u, DEM_EVENT_STATUS_PASSED);
    Dem_MainFunction();
    voltage = 0x56u;
    fail_event(1u);
    /* A full single-frame entry keeps its first sample. */
    TEST_ASSERT_EQUAL_UINT(2u, dataCalls);
    fail_event(65535u);
    TEST_ASSERT_EQUAL_UINT(3u, dataCalls);
    clear(PRIMARY, GROUP_CODE);
    clear(SERVICE, GROUP_CODE);
    TEST_ASSERT_EQUAL_UINT(3u, dataCalls);
#endif /* Shared, external or calculated frame profile */
#ifdef AOSAR_DEM_GENERAL_DATA_CHANGE
    TEST_ASSERT_EQUAL_UINT16(0u, awaitingLocal);
#endif /* defined(AOSAR_DEM_GENERAL_DATA_CHANGE) */
}

#endif /* TEST_DATA_CHANGES_H */
