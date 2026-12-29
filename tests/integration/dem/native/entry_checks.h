/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file entry_checks.h
 * @brief Shared public checks for volatile and restored DTC entries.
 */

#ifndef TEST_DEM_ENTRY_CHECKS_H
#define TEST_DEM_ENTRY_CHECKS_H

#include "Dem.h"
#include "Aosar_Dem.h"
#include "Rte_Dem_Type.h"
#include "SchM_Dem.h"
#include "Std_Types.h"
#include "unity.h"

/* The service origin reuses the primary group code. */
#define PRIMARY    DEM_DTC_ORIGIN_PRIMARY_MEMORY
#define SERVICE    0x107u
#define GROUP_CODE 0x123456u
#define SINGLE     0x100u
#define URGENT     0xfffffeu

static inline void report(uint16 id, uint8 result)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_SetEventStatus(id, result));
}

static inline void memory(uint16 origin, uint8 count, boolean overflow)
{
    uint8 actual = (uint8)(255u - count);
    boolean flag = !overflow;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_GetNumberOfEventMemoryEntries(0u, origin, &actual));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Dem_GetEventMemoryOverflow(0u, origin, &flag));
    TEST_ASSERT_EQUAL_UINT8(count, actual);
    TEST_ASSERT_EQUAL_UINT8(overflow, flag);
}

static inline void selected(uint16 origin, uint32 code)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Dem_SelectDTC(0u, code, DEM_DTC_FORMAT_UDS, origin));
}

static inline void resident(uint32 code, boolean expected)
{
    Aosar_DemAgingStatusType status;
    selected(PRIMARY, code);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Aosar_Dem_GetAging(&status));
    TEST_ASSERT_EQUAL_UINT8(expected, status.Stored);
}

static inline void clear(uint16 origin, uint32 code)
{
    selected(origin, code);
    TEST_ASSERT_EQUAL_UINT8(DEM_PENDING, Dem_ClearDTC(0u));
    Dem_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Dem_ClearDTC(0u));
}

#endif /* TEST_DEM_ENTRY_CHECKS_H */
