/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_tp_deadline.c
 * @brief Check unsigned tick boundaries through the TP layout validator.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_TxConfig.h"
#include "Std_Types.h"
#include "unity.h"

#include <stdint.h>

/* Adjacent references occupy different bytes. Each validation below
 * selects one pair without changing the immutable ECU tables. */
const Com_SignalIdType Com_TxSignalRefs[COM_TX_SIGNAL_COUNT] = { 1u, 2u, 3u,
                                                                 4u, 5u, 6u };
const Com_TxSignalConfigType Com_TxSignalConfigs[COM_TX_SIGNAL_COUNT] = {
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = UINT32_MAX },
    { .Layout = { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR } },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = 0x80000000u },
    { .Layout = { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = 0x7FFFFFFFu },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = UINT32_MAX },
    { .Layout = { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = 1u }
};

void setUp(void)
{
}

void tearDown(void)
{
}

/* SWS_Com_00445. UINT32_MAX is a period, never a disabled sentinel.
 * Conversion from ECUC seconds is outside this tick-level test. */
static void test_deadline_tick_width(void)
{
    static const uint32 expected[] = { UINT32_MAX, 0x80000000u, 0x7FFFFFFFu,
                                       0x7FFFFFFFu, 1u };
    for (uint32 i = 0u; i < (sizeof(expected) / sizeof(expected[0])); ++i) {
        const Com_TxIPduConfigType ipdu = { .Layout = { 8u, i, 2u, COM_TP },
                                            .TpSlot = 1u,
                                            .FirstTimeoutTicks = 6u,
                                            .CancelOnTimeout = TRUE };
        uint8 occupied[8];
        Com_LayoutCheckType check = { .Occupied = occupied,
                                      .MaskBytes = sizeof(occupied),
                                      .TpCapacity = sizeof(occupied) };
        boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };
        uint32 ticks = 0u;
        TEST_ASSERT_TRUE(Com_ValidateTxLayout(&ipdu, assigned, &check, &ticks));
        TEST_ASSERT_EQUAL_UINT32(expected[i], ticks);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_deadline_tick_width);
    return UNITY_END();
}
