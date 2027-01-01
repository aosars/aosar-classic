/* Copyright 2027 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dtc_changes.h
 * @brief Check ordered callbacks without touching the selected DTC.
 */

#ifndef TEST_DTC_CHANGES_H
#define TEST_DTC_CHANGES_H

#include <Dem_Externals.h>

typedef struct
{
    uint32 Code; /**< UDS DTC from primary memory. */
    uint8 Before; /**< Combined status before the member changed. */
    uint8 After; /**< Combined status after the member changed. */
} DtcChange;

static DtcChange dtcCalls[12];
static unsigned firstDtcCalls;
static unsigned secondDtcCalls;
static unsigned checkedDtc;

Std_ReturnType App_DemTriggerOnDTCStatus(uint32 code,
                                        Dem_UdsStatusByteType before,
                                        Dem_UdsStatusByteType after)
{
    TEST_ASSERT_EQUAL_UINT(firstDtcCalls, secondDtcCalls);
    TEST_ASSERT_LESS_THAN_UINT(12u, firstDtcCalls);
    TEST_ASSERT_NOT_EQUAL(before, after);
    dtcCalls[firstDtcCalls] = (DtcChange){ code, before, after };
    ++firstDtcCalls;
    return E_OK;
}

Std_ReturnType Log_DemTriggerOnDTCStatus(uint32 code,
                                        Dem_UdsStatusByteType before,
                                        Dem_UdsStatusByteType after)
{
    TEST_ASSERT_EQUAL_UINT(secondDtcCalls + 1u, firstDtcCalls);
    const DtcChange *item = &dtcCalls[secondDtcCalls];
    TEST_ASSERT_EQUAL_UINT32(item->Code, code);
    TEST_ASSERT_EQUAL_UINT8(item->Before, before);
    TEST_ASSERT_EQUAL_UINT8(item->After, after);
    ++secondDtcCalls;
    return E_OK;
}

static void expect_change_dtc(uint32 code, uint8 before, uint8 after)
{
    TEST_ASSERT_LESS_THAN_UINT(secondDtcCalls, checkedDtc);
    const DtcChange *item = &dtcCalls[checkedDtc];
    TEST_ASSERT_EQUAL_UINT32(code, item->Code);
    TEST_ASSERT_EQUAL_UINT8(before, item->Before);
    TEST_ASSERT_EQUAL_UINT8(after, item->After);
    ++checkedDtc;
}

static void no_more_dtc(void)
{
    TEST_ASSERT_EQUAL_UINT(firstDtcCalls, secondDtcCalls);
    TEST_ASSERT_EQUAL_UINT(checkedDtc, firstDtcCalls);
    checkedDtc = 0u;
    firstDtcCalls = 0u;
    secondDtcCalls = 0u;
}
#endif /* TEST_DTC_CHANGES_H */
